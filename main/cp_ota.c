#include <inttypes.h>
#include <string.h>

#include "esp_log.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "sdkconfig.h"

#include "cp_ota.h"

/*
 * The firmware of the radio beside the ESP32-P4 goes over the control path
 * of esp_hosted as begin, a chain of write, end and activate, all through
 * the SDIO the two chips already talk on. Only the ESP32-P4 has that radio:
 * on the ESP32 the calls of esp_hosted are not there to link against.
 */
#if CONFIG_ESP_HOSTED

#include "esp_app_format.h"
#include "esp_hosted.h"
#include "esp_hosted_api_types.h"

static const char *TAG = "cp_ota";

/* The partition the firmware for the C6 is flashed into, beside the app of the clock. */
#define CP_FW_PARTITION "slave_fw"
/* A chunk the control path takes in one write; the SDIO of the board is the smallest transport. */
#define CHUNK_SIZE 1400
/* How long the C6 is given to boot the new firmware and prove it before the clock restarts itself. */
#define SETTLE_MS 2000

/* A forced push goes once, not at every boot; the mark of it lives in NVS. */
#define CP_OTA_NS  "cp_ota"
#define CP_OTA_KEY "done"

#if CONFIG_CLOCK_CP_OTA_FORCE
static bool pushed_once(void)
{
    nvs_handle_t handle;
    uint8_t      done = 0;
    if (nvs_open(CP_OTA_NS, NVS_READONLY, &handle) != ESP_OK) return false;
    nvs_get_u8(handle, CP_OTA_KEY, &done);
    nvs_close(handle);
    return done == 1;
}

static void mark_pushed(void)
{
    nvs_handle_t handle;
    if (nvs_open(CP_OTA_NS, NVS_READWRITE, &handle) != ESP_OK) return;
    nvs_set_u8(handle, CP_OTA_KEY, 1);
    nvs_commit(handle);
    nvs_close(handle);
}
#endif

/* The image is the header, its segments, the byte of a checksum and, after the padding, its hash. */
static esp_err_t image_size(const esp_partition_t *partition, size_t *size)
{
    esp_image_header_t         header;
    esp_image_segment_header_t segment;
    esp_err_t                  ret = esp_partition_read(partition, 0, &header, sizeof(header));
    if (ret != ESP_OK) return ret;
    if (header.magic != ESP_IMAGE_HEADER_MAGIC) {
        ESP_LOGE(TAG, "No firmware in " CP_FW_PARTITION ": the magic of the image is 0x%" PRIx8, header.magic);
        return ESP_ERR_INVALID_ARG;
    }
    size_t total = sizeof(header);
    for (int i = 0; i < header.segment_count; ++i) {
        ret = esp_partition_read(partition, total, &segment, sizeof(segment));
        if (ret != ESP_OK) return ret;
        total += sizeof(segment) + segment.data_len;
    }
    total += (16 - total % 16) % 16; /* the image is padded to 16 bytes */
    total += 1;                      /* the byte of the checksum */
    if (header.hash_appended) {
        total += (16 - total % 16) % 16; /* padding again before the hash */
        total += 32;                      /* the SHA-256 of the image */
    }
    *size = total;
    return ESP_OK;
}

esp_err_t cp_ota_update(void)
{
    const esp_partition_t *partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, CP_FW_PARTITION);
    if (!partition) return ESP_ERR_NOT_FOUND;

    size_t bytes;
    esp_err_t ret = image_size(partition, &bytes);
    if (ret != ESP_OK) return ret;
    if (bytes > partition->size) {
        ESP_LOGE(TAG, "The firmware is %u bytes, the partition holds %" PRIu32, (unsigned)bytes, partition->size);
        return ESP_ERR_INVALID_SIZE;
    }

    /* The version is read to tell whether the new firmware is named for boot by the C6 itself. */
    esp_hosted_coprocessor_fwver_t running = {0};
    esp_err_t version_ret = esp_hosted_get_coprocessor_fwversion(&running);
    bool same = version_ret == ESP_OK &&
                running.major1 == ESP_HOSTED_VERSION_MAJOR_1 &&
                running.minor1 == ESP_HOSTED_VERSION_MINOR_1 &&
                running.patch1 == ESP_HOSTED_VERSION_PATCH_1;
    /* Nothing is sent when the C6 already runs the esp_hosted the clock does. */
#if CONFIG_CLOCK_CP_OTA_FORCE
    if (same && pushed_once()) {
        ESP_LOGI(TAG, "The forced firmware is already in the radio; nothing to update");
        return ESP_ERR_NOT_FOUND;
    }
#else
    if (same) {
        ESP_LOGI(TAG, "The radio runs esp_hosted %" PRIu32 ".%" PRIu32 ".%" PRIu32 " as the clock does; nothing to update",
                 running.major1, running.minor1, running.patch1);
        return ESP_ERR_NOT_FOUND;
    }
#endif

    ESP_LOGI(TAG, "Sending %u bytes to the radio (now %" PRIu32 ".%" PRIu32 ".%" PRIu32 ")", (unsigned)bytes,
             running.major1, running.minor1, running.patch1);

    ret = esp_hosted_slave_ota_begin();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "The radio does not take the firmware: %s", esp_err_to_name(ret));
        return ret;
    }

    uint8_t chunk[CHUNK_SIZE];
    size_t  offset = 0;
    while (offset < bytes) {
        size_t take = bytes - offset < sizeof(chunk) ? bytes - offset : sizeof(chunk);
        ret = esp_partition_read(partition, offset, chunk, take);
        if (ret != ESP_OK) break;
        ret = esp_hosted_slave_ota_write(chunk, take);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "The write of the firmware stopped at %u bytes: %s", (unsigned)offset, esp_err_to_name(ret));
            break;
        }
        offset += take;
    }
    if (ret != ESP_OK || offset != bytes) {
        esp_hosted_slave_ota_end();
        return ESP_FAIL;
    }

    ret = esp_hosted_slave_ota_end();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "The firmware does not end cleanly: %s", esp_err_to_name(ret));
        return ret;
    }

    /* A radio of esp_hosted 2.6 and above names its new firmware itself, and the older one boots it at the next reset. */
    if (running.major1 > 2 || (running.major1 == 2 && running.minor1 >= 6)) {
        ret = esp_hosted_slave_ota_activate();
        if (ret != ESP_OK) ESP_LOGW(TAG, "The new firmware is not named for boot: %s", esp_err_to_name(ret));
    }

#if CONFIG_CLOCK_CP_OTA_FORCE
    mark_pushed();
#endif

    /* The C6 boots the new firmware and proves it before the clock restarts, or the bootloader of the C6 rolls it back. */
    vTaskDelay(pdMS_TO_TICKS(SETTLE_MS));
    return ESP_OK;
}

#else

esp_err_t cp_ota_update(void)
{
    return ESP_ERR_NOT_SUPPORTED;
}

#endif
