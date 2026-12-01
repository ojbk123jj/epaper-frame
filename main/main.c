#include "esp_log.h"

#include "ai_console.h"
#include "ai_service.h"
#include "ble_image.h"
#include "epaper_display.h"

static const char *TAG = "app";

void app_main(void)
{
    ESP_ERROR_CHECK(epaper_panel_init());
    ESP_ERROR_CHECK(epaper_display_init());
    ESP_ERROR_CHECK(ai_service_start());
    ESP_ERROR_CHECK(ble_image_start());
    ESP_ERROR_CHECK(ai_console_start());
    const epaper_panel_t *panel = epaper_panel_get();
    ESP_LOGI(TAG, "EPaperFrame ready: %s (%dx%d, %dbpp)",
             panel->name, panel->width, panel->height, panel->bpp);
}
