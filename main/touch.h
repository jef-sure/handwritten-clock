#pragma once

#include <stdbool.h>

#include "dgx_screen.h"

/*
 * The touch panel of the board, a device of DGX-DI, read by a task of its
 * own: a swipe on the symbol of the weather leafs through the forecast, to
 * the left the next moment, to the right the one before; a double tap there
 * brings the weather of now back at once. The panel has its own bus, I2C:
 * the display task is not touched, the screen is only looked at for its size
 * and orientation. Only with CONFIG_CLOCK_FORECAST.
 */
bool touch_start(const dgx_screen_t *screen);
