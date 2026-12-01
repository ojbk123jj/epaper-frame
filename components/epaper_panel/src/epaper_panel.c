#include "epaper_panel.h"

#include "nvs.h"
#include "nvs_flash.h"

static const epaper_panel_t panels[] = {
    [EPAPER_GDEM042F86] = {
        .model = EPAPER_GDEM042F86, .name = "GDEM042F86",
        .width = GDEM042F86_WIDTH, .height = GDEM042F86_HEIGHT,
        .bpp = 2, .colors = 4, .modes = 0x03,
        .frame_size = GDEM042F86_WIDTH * GDEM042F86_HEIGHT / 4,
    },
    [EPAPER_GDEH037E01] = {
        .model = EPAPER_GDEH037E01, .name = "GDEH037E01",
        .width = GDEH037E01_WIDTH, .height = GDEH037E01_HEIGHT,
        .bpp = 4, .colors = 6, .modes = 0x01, .frame_size = GDEH037E01_FRAME_SIZE,
    },
};
static const epaper_panel_t *s_active = &panels[EPAPER_GDEM042F86];

const epaper_panel_t *epaper_panel_get(void)
{
    return s_active;
}

esp_err_t epaper_panel_saved(epaper_model_t *model)
{
    if (!model) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("epaper", NVS_READONLY, &nvs);
    uint8_t stored = EPAPER_GDEM042F86;
    if (err == ESP_OK) {
        err = nvs_get_u8(nvs, "panel", &stored);
        nvs_close(nvs);
    }
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        err = ESP_OK;
    }
    if (err == ESP_OK) {
        *model = stored == EPAPER_GDEH037E01 ? EPAPER_GDEH037E01 : EPAPER_GDEM042F86;
    }
    return err;
}

esp_err_t epaper_panel_init(void)
{
    esp_err_t err = nvs_flash_init();
    epaper_model_t model;
    if (err == ESP_OK) {
        err = epaper_panel_saved(&model);
    }
    if (err == ESP_OK) {
        s_active = &panels[model];
    }
    return err;
}

esp_err_t epaper_panel_save(epaper_model_t model)
{
    if (model != EPAPER_GDEM042F86 && model != EPAPER_GDEH037E01) {
        return ESP_ERR_INVALID_ARG;
    }
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("epaper", NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_u8(nvs, "panel", (uint8_t)model);
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);
    return err;
}
