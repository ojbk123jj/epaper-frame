#include "epaper_display.h"

#include <inttypes.h>
#include <string.h>

#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#include "epd_gdeh037e01.h"
#include "epd_gdem042f86.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"

static uint8_t *s_frame;
static epd_handle_t s_epd;

static const char *TAG = "display";
static SemaphoreHandle_t s_lock;

esp_err_t epaper_display_init(void)
{
    ESP_RETURN_ON_FALSE(s_lock == NULL, ESP_ERR_INVALID_STATE,
                        TAG, "display already initialized");
    s_lock = xSemaphoreCreateMutex();
    ESP_RETURN_ON_FALSE(s_lock != NULL, ESP_ERR_NO_MEM, TAG, "display lock allocation failed");

    esp_err_t err;
    if (epaper_panel_get()->model == EPAPER_GDEH037E01) {
        s_frame = heap_caps_malloc(GDEH037E01_FRAME_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        err = s_frame ? ESP_OK : ESP_ERR_NO_MEM;
    } else {
        epd_config_t cfg;
        epd_default_config(&cfg);
        err = epd_new(&cfg, &s_epd);
    }
    if (err != ESP_OK) {
        vSemaphoreDelete(s_lock);
        s_lock = NULL;
        return err;
    }
    return ESP_OK;
}

esp_err_t epaper_display_show(const uint8_t *frame, size_t length, epd_mode_t mode)
{
    const epaper_panel_t *panel = epaper_panel_get();
    ESP_RETURN_ON_FALSE(frame != NULL && length == panel->frame_size &&
                        epaper_mode_supported(panel, mode),
                        ESP_ERR_INVALID_ARG, TAG, "invalid image frame");
    ESP_RETURN_ON_FALSE(s_lock != NULL, ESP_ERR_INVALID_STATE,
                        TAG, "display not initialized");
    ESP_RETURN_ON_FALSE(xSemaphoreTake(s_lock, 0) == pdTRUE, ESP_ERR_INVALID_STATE,
                        TAG, "display already in progress");

    esp_err_t err;
    uint32_t elapsed_ms = 0;
    if (panel->model == EPAPER_GDEH037E01) {
        memcpy(s_frame, frame, length);
        const int64_t started = esp_timer_get_time();
        err = epd_gdeh037e01_show(s_frame, length);
        elapsed_ms = (uint32_t)((esp_timer_get_time() - started) / 1000);
    } else {
        memcpy(epd_fb(s_epd), frame, length);
        err = epd_refresh(s_epd, mode, &elapsed_ms);
    }
    xSemaphoreGive(s_lock);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "image displayed: %s, %" PRIu32 " ms",
                 mode == EPD_MODE_FAST ? "fast" : "full", elapsed_ms);
    } else {
        ESP_LOGE(TAG, "image display failed: %s", esp_err_to_name(err));
    }
    return err;
}
