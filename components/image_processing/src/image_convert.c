#include "image_convert.h"

#include <stdlib.h>
#include <string.h>
#include "epaper_panel.h"

static const struct {
    int rgb[3];
    uint8_t code;
} palette[] = {
    {{0, 0, 0}, 0}, {{255, 255, 255}, 1}, {{255, 255, 0}, 2}, {{255, 0, 0}, 3},
    {{0, 0, 255}, 5}, {{0, 255, 0}, 6},
};

esp_err_t image_rgb_to_frame(const uint8_t *rgb, size_t length, int width, int height,
                             bool dither, uint8_t *frame, size_t frame_length)
{
    const epaper_panel_t *panel = epaper_panel_get();
    const int out_width = panel->width, out_height = panel->height;
    if (!rgb || !frame || width <= 0 || height <= 0 || frame_length != panel->frame_size ||
        (size_t)width > SIZE_MAX / (size_t)height / 3 ||
        length < (size_t)width * (size_t)height * 3) return ESP_ERR_INVALID_ARG;

    int crop_w = width, crop_h = height;
    if ((int64_t)width * out_height > (int64_t)height * out_width) {
        crop_w = (int)((int64_t)height * out_width / out_height);
    } else {
        crop_h = (int)((int64_t)width * out_height / out_width);
    }
    if (crop_w < 1) crop_w = 1;
    if (crop_h < 1) crop_h = 1;
    int offset_x = (width - crop_w) / 2, offset_y = (height - crop_h) / 2;
    const size_t row_size = (out_width + 2) * 3;
    int32_t *errors = dither ? calloc(row_size * 2, sizeof(int32_t)) : NULL;
    if (dither && !errors) return ESP_ERR_NO_MEM;
    int32_t *current = errors, *next = errors ? errors + row_size : NULL;
    memset(frame, 0, frame_length);
    for (int y = 0; y < out_height; ++y) {
        int sy = offset_y + (int)(((int64_t)y * 2 + 1) * crop_h / (out_height * 2));
        for (int x = 0; x < out_width; ++x) {
            int sx = offset_x + (int)(((int64_t)x * 2 + 1) * crop_w / (out_width * 2));
            const uint8_t *pixel = rgb + ((size_t)sy * width + sx) * 3;
            int scaled[3], sample[3];
            for (int c = 0; c < 3; ++c) {
                int v = pixel[c] * 16 + (dither ? current[(x + 1) * 3 + c] : 0);
                scaled[c] = v < 0 ? 0 : v > 4080 ? 4080 : v;
                sample[c] = (scaled[c] + 8) / 16;
            }
            int best = 0, best_distance = INT32_MAX;
            for (int i = 0; i < panel->colors; ++i) {
                int r = sample[0] - palette[i].rgb[0], g = sample[1] - palette[i].rgb[1];
                int b = sample[2] - palette[i].rgb[2];
                int distance = 3 * r * r + 6 * g * g + b * b;
                if (distance < best_distance) { best = i; best_distance = distance; }
            }
            const size_t bit = ((size_t)y * out_width + x) * panel->bpp;
            frame[bit / 8] |= palette[best].code << (8 - panel->bpp - bit % 8);
            if (dither) for (int c = 0; c < 3; ++c) {
                int e = scaled[c] - palette[best].rgb[c] * 16;
                current[(x + 2) * 3 + c] += e * 7 / 16;
                next[x * 3 + c] += e * 3 / 16;
                next[(x + 1) * 3 + c] += e * 5 / 16;
                next[(x + 2) * 3 + c] += e / 16;
            }
        }
        if (dither) {
            int32_t *tmp = current; current = next; next = tmp;
            memset(next, 0, row_size * sizeof(int32_t));
        }
    }
    free(errors);
    return ESP_OK;
}
