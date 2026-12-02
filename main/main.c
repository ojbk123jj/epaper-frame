#include "esp_log.h"

#include "ai_console.h"
#include "ai_service.h"
#include "ble_image.h"
#include "epd_display.h"
#include "epd_panel.h"

static const char *TAG = "app";

void app_main(void)
{
    ESP_ERROR_CHECK(epd_panel_init());
    ESP_ERROR_CHECK(epd_display_init());
    ESP_ERROR_CHECK(ai_service_start());
    ESP_ERROR_CHECK(ble_image_start());
    ESP_ERROR_CHECK(ai_console_start());
    const epd_panel_t *panel = epd_panel_get();
    ESP_LOGI(TAG, "EPaperFrame ready: %s (%dx%d, %dbpp)",
             panel->name, panel->width, panel->height, panel->bpp);
}
