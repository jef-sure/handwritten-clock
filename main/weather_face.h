#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "dgx_screen.h"

#include "weather.h"

/*
 * The weather: its symbol made of dots at the left, the temperature in
 * handwritten digits at the right, both in the color of the temperature. A
 * symbol flows into the next one; the number is written by a pen, which first
 * takes away the symbols that change. All sizes
 * are counted from the place given.
 */
typedef struct {
    dgx_screen_t *screen;
    int           x, y, width, height; /* the place of the weather on the screen */
    int           symbol_width;        /* of it, at the left, for the symbol; the temperature has the rest */
    uint32_t      time_ink, time_ink_night; /* of the time behind the symbol, as of the clock, 0xRRGGBB (CONFIG_CLOCK_FORECAST) */
} weather_face_config_t;

/* Starts the task that draws; the place stays empty until the first weather is shown. */
bool weather_face_start(const weather_face_config_t *config);

/*
 * The weather of now to show from now on, and the forecast after it, count
 * moments one after another. A symbol is a code point of the Weather Icons
 * font, 0 for none. While the forecast is leafed through, the weather of now
 * waits until it comes back.
 */
void weather_face_show(const weather_point_t *now, const weather_point_t *forecast, int count);

/*
 * The moment of the forecast so many steps later, or earlier when steps is
 * below 0, from the one shown; the weather of now is the first. The time it
 * is for stands behind the symbol. After a minute without a step the
 * weather of now comes back. Nothing without CONFIG_CLOCK_FORECAST.
 */
void weather_face_step(int steps);

/* Where the symbol is on the screen: a swipe there leafs through the forecast. */
void weather_face_symbol_box(int *x, int *y, int *width, int *height);

/*
 * How much of the night it is, 0: day .. 1: night. By night the weather is
 * less bright, as the time beside it is; its color stays the one of the
 * temperature.
 */
void weather_face_set_night(float night);
