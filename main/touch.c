#include "sdkconfig.h"

#if CONFIG_CLOCK_FORECAST

#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "boards.h"
#include "boards_dgx_di.h"
#include "dgx_di.h"

#include "settings.h"
#include "touch.h"
#include "weather.h"
#include "weather_face.h"

static const char *TAG = "touch";

/* The panel is read so often. */
#define READ_MS 10
/* A tap is shorter than this; two of them so close one after another are a double tap. */
#define TAP_MS        300
#define DOUBLE_TAP_MS 400
static dgx_di_pointer_t *pointer;
static dgx_di_touch_t   touch;

/* the panel is read for the page of settings, not for the clock; and a swipe there has asked to close it */
static bool          settings_page;
static volatile bool close_asked;

static void touch_task(void *arg)
{
    (void)arg;
    TickType_t woken = xTaskGetTickCount();
    uint32_t   tap_ms = 0; /* when the last tap on the symbol went up; 0: none waits for a second one */
    for (;;) {
        vTaskDelayUntil(&woken, pdMS_TO_TICKS(READ_MS));
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
        int      x, y;
        dgx_di_pointer_read(pointer, now_ms);
        bool down = dgx_di_pointer_first(pointer, &x, &y);
        dgx_di_touch_take(&touch, x, y, down, now_ms);
        if (settings_page) {
            /* a swipe up from the bottom edge closes the page, as the BOOT button does there */
            if ((touch.edge & DGX_DI_EDGE_BOTTOM) && !close_asked) {
                ESP_LOGI(TAG, "A swipe from the bottom edge: the page of settings is closed");
                close_asked = true;
            }
            continue;
        }
        /* a swipe down from the top edge: the page of settings, as the BOOT button that hides behind the back cover */
        if (touch.edge & DGX_DI_EDGE_TOP) {
            ESP_LOGI(TAG, "A swipe from the top edge: restart into the page of settings");
            settings_ask_boot(BOOT_WEB_SETTINGS);
            esp_restart();
        }
        /* what set out from the symbol */
        int left, top, width, height;
        weather_face_symbol_box(&left, &top, &width, &height);
        if (touch.from_x < left || touch.from_x >= left + width || touch.from_y < top || touch.from_y >= top + height) continue;
        if (touch.swipe & (DGX_DI_SWIPE_LEFT | DGX_DI_SWIPE_RIGHT)) {
            weather_face_step(touch.swipe & DGX_DI_SWIPE_LEFT ? 1 : -1);
            tap_ms = 0;
        } else if (touch.released && !touch.told && !touch.strayed && now_ms - touch.from_ms < TAP_MS) {
            /* a double tap: the weather of now, at once; as many steps back as the forecast has */
            if (tap_ms && now_ms - tap_ms < DOUBLE_TAP_MS) {
                weather_face_step(-WEATHER_FORECAST_POINTS);
                tap_ms = 0;
            } else {
                tap_ms = now_ms;
            }
        }
    }
}

/*
 * The touch panel over the display, as jef-sure/boards starts it from the data of the board: its bus, its chip and the
 * calibration measured on a board of this kind. The GSL3680 of the 10.1-inch board keeps no firmware of its own: the
 * build embeds main/jc8012p4a1c_touch.fw when it is there, see the README.
 */
#ifdef CLOCK_TOUCH_FW
extern const uint8_t touch_fw_start[] asm("_binary_jc8012p4a1c_touch_fw_start");
extern const uint8_t touch_fw_end[] asm("_binary_jc8012p4a1c_touch_fw_end");
#endif

bool touch_start(const dgx_screen_t *screen)
{
#ifdef CLOCK_TOUCH_FW
    board_touch_firmware_set(touch_fw_start, (size_t)(touch_fw_end - touch_fw_start));
#endif
    board_display_t display;
    board_touch_t   panel;
    if (!board_display_init(&display) || !board_touch_start(&display, &panel)) {
        ESP_LOGE(TAG, "board_touch_start failed");
        return false;
    }
    pointer = board_dgx_di_pointer(&panel);
    dgx_di_touch_display(&touch, screen, display.mm_w, display.mm_h);
    return xTaskCreate(touch_task, "touch", 4096, NULL, tskIDLE_PRIORITY + 2, NULL) == pdPASS;
}

bool touch_start_settings(const dgx_screen_t *screen)
{
    settings_page = true;
    return touch_start(screen);
}

bool touch_close_asked(void)
{
    return close_asked;
}

#endif
