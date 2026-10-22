#include "sdkconfig.h"

#if CONFIG_CLOCK_FORECAST

#include "driver/i2c_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "dgx_di.h"
#include "dgx_di_esp_lcd_touch.h"

#include "touch.h"
#include "weather.h"
#include "weather_face.h"

static const char *TAG = "touch";

/* The panel is read so often. */
#define READ_MS 10
/* A tap is shorter than this; two of them so close one after another are a double tap. */
#define TAP_MS        300
#define DOUBLE_TAP_MS 400

/*
 * Guition JC1060P470: a GT911 at 0x5D on I2C, SDA 7, SCL 8; its reset and
 * interrupt are not needed. The display of 1024x600 measures 154x86 mm.
 */
enum { TOUCH_SDA = 7, TOUCH_SCL = 8, TOUCH_FINGERS = 5, DISPLAY_MM_W = 154, DISPLAY_MM_H = 86 };

/*
 * Its calibration, measured on a board of this kind by DGX-DI's
 * dgx_di_calibrate_measure on 2026-10-19 for DGX-GE (boards/jc1060p470.c):
 * the panel lies as the display does; touches were 10.1 pixels off on average
 * without it, 3.3 with it.
 */
static const dgx_di_calibration_t calibration = {.version = 1, .size = sizeof(dgx_di_calibration_t), .x_min = 0, .x_max = 1023, .y_min = 0, .y_max = 599, .width = 1024, .height = 600, .flags = 0, .knots_x = 3, .knots_y = 3, .rounds = 3, .affine = {66150, 221, -683737, 460, 66859, -1265431}, .x = {{48, 48}, {512, 512}, {975, 975}}, .y = {{49, 48}, {298, 300}, {552, 551}}, .down_ms = 0, .up_ms = 60, .blink_ms = 0, .gap_ms = 0, .off_tenths = 101, .worst_tenths = 210, .left_tenths = 33, .left_worst_tenths = 70};

static dgx_di_esp_lcd_touch_t panel;
static dgx_di_pointer_t       pointer;
static dgx_di_touch_t         touch;

static void touch_task(void *arg)
{
    (void)arg;
    TickType_t woken = xTaskGetTickCount();
    uint32_t   tap_ms = 0; /* when the last tap on the symbol went up; 0: none waits for a second one */
    for (;;) {
        vTaskDelayUntil(&woken, pdMS_TO_TICKS(READ_MS));
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
        int      x, y;
        dgx_di_pointer_read(&pointer, now_ms);
        bool down = dgx_di_pointer_first(&pointer, &x, &y);
        dgx_di_touch_take(&touch, x, y, down, now_ms);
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

bool touch_start(const dgx_screen_t *screen)
{
    i2c_master_bus_handle_t       bus;
    const i2c_master_bus_config_t bus_config = {.i2c_port = I2C_NUM_0, .sda_io_num = TOUCH_SDA, .scl_io_num = TOUCH_SCL, .clk_source = I2C_CLK_SRC_DEFAULT,
                                                .glitch_ignore_cnt = 7, .flags.enable_internal_pullup = true};
    if (i2c_new_master_bus(&bus_config, &bus) != ESP_OK) {
        ESP_LOGE(TAG, "No I2C bus for the touch panel");
        return false;
    }
    esp_lcd_panel_io_handle_t     io;
    esp_lcd_panel_io_i2c_config_t io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
    io_config.scl_speed_hz = 400000;
    const esp_lcd_touch_config_t config = {.x_max = 1024, .y_max = 600, .rst_gpio_num = GPIO_NUM_NC, .int_gpio_num = GPIO_NUM_NC};
    esp_lcd_touch_handle_t       handle = NULL;
    if (esp_lcd_new_panel_io_i2c(bus, &io_config, &io) != ESP_OK || esp_lcd_touch_new_i2c_gt911(io, &config, &handle) != ESP_OK) {
        ESP_LOGE(TAG, "No GT911 answers");
        return false;
    }
    dgx_di_esp_lcd_touch_init(&panel, handle, TOUCH_FINGERS, true);
    dgx_di_pointer_init(&pointer, &panel.device, 0, screen);
    if (!dgx_di_pointer_calibrate(&pointer, &calibration)) ESP_LOGW(TAG, "The calibration is not for this panel or this display");
    dgx_di_touch_display(&touch, screen, DISPLAY_MM_W, DISPLAY_MM_H);
    return xTaskCreate(touch_task, "touch", 4096, NULL, tskIDLE_PRIORITY + 2, NULL) == pdPASS;
}

#endif
