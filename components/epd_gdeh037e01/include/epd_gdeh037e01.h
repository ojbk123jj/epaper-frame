#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

/* Refresh a portrait 480 x 720 frame with two 4-bit pixels per byte, then sleep. */
esp_err_t epd_gdeh037e01_show(const uint8_t *frame, size_t length);
