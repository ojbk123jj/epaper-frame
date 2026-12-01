#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

/* Center-crop RGB888 to the selected panel's aspect ratio, then resize and quantize. */
esp_err_t image_rgb_to_frame(const uint8_t *rgb, size_t length, int width, int height,
                             bool dither, uint8_t *frame, size_t frame_length);
