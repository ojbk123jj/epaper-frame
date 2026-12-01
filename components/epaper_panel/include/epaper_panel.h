#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#define GDEM042F86_WIDTH 400
#define GDEM042F86_HEIGHT 300
#define GDEH037E01_WIDTH 480
#define GDEH037E01_HEIGHT 720
#define GDEH037E01_FRAME_SIZE (GDEH037E01_WIDTH * GDEH037E01_HEIGHT / 2)

typedef enum {
    EPD_MODE_FULL = 0,
    EPD_MODE_FAST = 1,
} epd_mode_t;

typedef enum {
    EPAPER_GDEM042F86 = 0,
    EPAPER_GDEH037E01 = 1,
} epaper_model_t;

typedef struct {
    epaper_model_t model;
    const char *name;
    uint16_t width;
    uint16_t height;
    uint8_t bpp;
    uint8_t colors;
    uint8_t modes;
    size_t frame_size;
} epaper_panel_t;

/* Call once at startup, before initializing the display or its clients. */
esp_err_t epaper_panel_init(void);
const epaper_panel_t *epaper_panel_get(void);

/* A saved panel takes effect at the next boot. */
esp_err_t epaper_panel_saved(epaper_model_t *model);
esp_err_t epaper_panel_save(epaper_model_t model);

static inline bool epaper_mode_supported(const epaper_panel_t *panel, unsigned mode)
{
    return mode <= EPD_MODE_FAST && (panel->modes & (1U << mode));
}
