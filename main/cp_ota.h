#pragma once

#include "esp_err.h"

/*
 * Pushes the firmware kept for the ESP32-C6 beside the ESP32-P4, from the
 * "slave_fw" partition, over the SDIO that already talks to it. The C6 runs
 * the same esp_hosted as the clock itself, so the firmware there is one from
 * the same component; when the C6 already runs the version the clock does,
 * nothing is sent.
 *
 * Returns ESP_OK after the C6 has the new firmware and is booting it,
 * ESP_ERR_NOT_FOUND when the partition holds no firmware or the C6 already
 * runs this version, and another error when the update fails. Only the
 * ESP32-P4 has the radio beside it.
 */
esp_err_t cp_ota_update(void);
