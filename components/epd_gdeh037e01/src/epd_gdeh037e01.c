#include "epd_gdeh037e01.h"

#include <stdint.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "epaper_panel.h"
#include "sdkconfig.h"

#define EPD_SPI_CHUNK_BYTES 240
#define EPD_INIT_TIMEOUT_MS 15000
#define EPD_POWER_TIMEOUT_MS 60000
#define EPD_REFRESH_TIMEOUT_MS 120000
#define EPD_BUSY_ASSERT_TIMEOUT_MS 1500

#ifdef CONFIG_EPD_GDEH037E01_BUSY_ACTIVE_HIGH
#define EPD_BUSY_LEVEL 1
#else
#define EPD_BUSY_LEVEL 0
#endif
#define EPD_IDLE_LEVEL (1 - EPD_BUSY_LEVEL)

static const char *TAG = "gdeh037e01";

static esp_err_t init_io(spi_device_handle_t *spi)
{
    const int outputs[] = {
        CONFIG_EPD_PIN_SCK, CONFIG_EPD_PIN_MOSI, CONFIG_EPD_PIN_CS,
        CONFIG_EPD_PIN_DC, CONFIG_EPD_PIN_RST,
    };
    ESP_RETURN_ON_FALSE(GPIO_IS_VALID_GPIO(CONFIG_EPD_PIN_BUSY), ESP_ERR_INVALID_ARG,
                        TAG, "invalid BUSY GPIO");
    for (size_t i = 0; i < sizeof(outputs) / sizeof(outputs[0]); ++i) {
        ESP_RETURN_ON_FALSE(GPIO_IS_VALID_OUTPUT_GPIO(outputs[i]), ESP_ERR_INVALID_ARG,
                            TAG, "invalid output GPIO %d", outputs[i]);
        ESP_RETURN_ON_FALSE(outputs[i] != CONFIG_EPD_PIN_BUSY, ESP_ERR_INVALID_ARG,
                            TAG, "GPIO %d also used for BUSY", outputs[i]);
        for (size_t j = 0; j < i; ++j) {
            ESP_RETURN_ON_FALSE(outputs[i] != outputs[j], ESP_ERR_INVALID_ARG,
                                TAG, "duplicate GPIO %d", outputs[i]);
        }
    }

    const gpio_config_t control = {
        .pin_bit_mask = (1ULL << CONFIG_EPD_PIN_CS) | (1ULL << CONFIG_EPD_PIN_DC) |
                        (1ULL << CONFIG_EPD_PIN_RST),
        .mode = GPIO_MODE_OUTPUT,
    };
    const gpio_config_t busy = {
        .pin_bit_mask = 1ULL << CONFIG_EPD_PIN_BUSY,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = EPD_IDLE_LEVEL ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = EPD_IDLE_LEVEL ? GPIO_PULLDOWN_DISABLE : GPIO_PULLDOWN_ENABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&control), TAG, "control GPIO config");
    gpio_set_level(CONFIG_EPD_PIN_CS, 1);
    gpio_set_level(CONFIG_EPD_PIN_RST, 0);
    ESP_RETURN_ON_ERROR(gpio_config(&busy), TAG, "BUSY GPIO config");

    const spi_bus_config_t bus = {
        .mosi_io_num = CONFIG_EPD_PIN_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = CONFIG_EPD_PIN_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = EPD_SPI_CHUNK_BYTES,
    };
    const spi_device_interface_config_t device = {
        .clock_speed_hz = CONFIG_EPD_SPI_CLOCK_HZ,
        .mode = 0,
        .spics_io_num = -1,
        .queue_size = 1,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO), TAG,
                        "SPI bus init");
    esp_err_t err = spi_bus_add_device(SPI2_HOST, &device, spi);
    if (err != ESP_OK) {
        spi_bus_free(SPI2_HOST);
    }
    return err;
}

static esp_err_t write_spi(spi_device_handle_t spi, int dc, const uint8_t *data, size_t length)
{
    spi_transaction_t transfer = {
        .length = length * 8,
    };
    if (length <= sizeof(transfer.tx_data)) {
        transfer.flags = SPI_TRANS_USE_TXDATA;
        memcpy(transfer.tx_data, data, length);
    } else {
        transfer.tx_buffer = data;
    }
    gpio_set_level(CONFIG_EPD_PIN_DC, dc);
    gpio_set_level(CONFIG_EPD_PIN_CS, 0);
    esp_err_t err = spi_device_polling_transmit(spi, &transfer);
    gpio_set_level(CONFIG_EPD_PIN_CS, 1);
    return err;
}

static esp_err_t write_command(spi_device_handle_t spi, uint8_t command, const uint8_t *param)
{
    ESP_RETURN_ON_ERROR(write_spi(spi, 0, &command, 1), TAG, "command 0x%02x", command);
    return param == NULL ? ESP_OK : write_spi(spi, 1, param, 1);
}

static esp_err_t wait_busy_level(int level, uint32_t timeout_ms, const char *stage)
{
    int64_t deadline = esp_timer_get_time() + (int64_t)timeout_ms * 1000;
    while (gpio_get_level(CONFIG_EPD_PIN_BUSY) != level) {
        if (esp_timer_get_time() >= deadline) {
            ESP_LOGE(TAG, "%s: timeout waiting for BUSY=%d", stage, level);
            return ESP_ERR_TIMEOUT;
        }
        vTaskDelay(1);
    }
    return ESP_OK;
}

static esp_err_t run_panel_command(spi_device_handle_t spi, uint8_t command,
                                   const uint8_t *param, uint32_t timeout_ms, const char *stage)
{
    ESP_LOGI(TAG, "%s", stage);
    ESP_RETURN_ON_ERROR(write_command(spi, command, param), TAG, "%s SPI", stage);
    /* BUSY may assert after the last SPI byte. */
    ESP_RETURN_ON_ERROR(wait_busy_level(EPD_BUSY_LEVEL, EPD_BUSY_ASSERT_TIMEOUT_MS, stage), TAG,
                        "%s did not start", stage);
    return wait_busy_level(EPD_IDLE_LEVEL, timeout_ms, stage);
}

static uint8_t portrait_pixel(const uint8_t *frame, size_t native_index)
{
    /* JD7601 scans 720 x 480. Map each scan position to the portrait frame. */
    const size_t x = native_index / GDEH037E01_HEIGHT;
    const size_t y = GDEH037E01_HEIGHT - 1 - native_index % GDEH037E01_HEIGHT;
    const size_t pixel = y * GDEH037E01_WIDTH + x;
    const unsigned shift = (pixel & 1U) ? 0 : 4;
    return (frame[pixel / 2] >> shift) & 0x0f;
}

static esp_err_t write_frame(spi_device_handle_t spi, const uint8_t *frame)
{
    ESP_RETURN_ON_ERROR(write_command(spi, 0x10, NULL), TAG, "DTM1 command");
    ESP_RETURN_ON_ERROR(wait_busy_level(EPD_IDLE_LEVEL, EPD_INIT_TIMEOUT_MS, "DTM1"), TAG,
                        "DTM1 busy");

    /* Stage native scan data in DMA-capable RAM. */
    _Alignas(4) uint8_t chunk[EPD_SPI_CHUNK_BYTES];
    for (size_t offset = 0; offset < GDEH037E01_FRAME_SIZE; offset += sizeof(chunk)) {
        for (size_t i = 0; i < sizeof(chunk); ++i) {
            const size_t pixel = (offset + i) * 2;
            chunk[i] = (portrait_pixel(frame, pixel) << 4) | portrait_pixel(frame, pixel + 1);
        }
        ESP_RETURN_ON_ERROR(write_spi(spi, 1, chunk, sizeof(chunk)), TAG,
                            "frame offset %u", (unsigned)offset);
    }
    return ESP_OK;
}

static esp_err_t refresh_frame(spi_device_handle_t spi, const uint8_t *frame)
{
    /* Hold reset during the panel's power-on settling interval. */
    vTaskDelay(pdMS_TO_TICKS(300));
    gpio_set_level(CONFIG_EPD_PIN_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(20) + 1);
    ESP_RETURN_ON_ERROR(wait_busy_level(EPD_IDLE_LEVEL, EPD_INIT_TIMEOUT_MS, "reset"), TAG,
                        "reset busy");
    vTaskDelay(pdMS_TO_TICKS(10) + 1);

    const uint8_t init = 0x01;
    const uint8_t zero = 0x00;
    const uint8_t sleep_key = 0xA5;
    ESP_RETURN_ON_ERROR(write_command(spi, 0xE9, &init), TAG, "JD7601 init");
    ESP_RETURN_ON_ERROR(write_frame(spi, frame), TAG, "write frame");
    ESP_RETURN_ON_ERROR(run_panel_command(spi, 0x04, NULL, EPD_POWER_TIMEOUT_MS, "power on"),
                        TAG, "power on");
    vTaskDelay(pdMS_TO_TICKS(10) + 1);
    ESP_RETURN_ON_ERROR(run_panel_command(spi, 0x12, &zero, EPD_REFRESH_TIMEOUT_MS, "refresh"),
                        TAG, "refresh");
    ESP_RETURN_ON_ERROR(run_panel_command(spi, 0x02, &zero, EPD_POWER_TIMEOUT_MS, "power off"),
                        TAG, "power off");
    vTaskDelay(pdMS_TO_TICKS(20) + 1);
    return write_command(spi, 0x07, &sleep_key);
}

esp_err_t epd_gdeh037e01_show(const uint8_t *frame, size_t length)
{
    if (!frame || length != GDEH037E01_FRAME_SIZE) {
        return ESP_ERR_INVALID_ARG;
    }
    for (size_t i = 0; i < length; ++i) {
        const unsigned high = frame[i] >> 4;
        const unsigned low = frame[i] & 0x0f;
        if (high == 4 || high > 6 || low == 4 || low > 6) {
            return ESP_ERR_INVALID_ARG;
        }
    }

    spi_device_handle_t spi;
    ESP_RETURN_ON_ERROR(init_io(&spi), TAG, "initialize panel interface");
    esp_err_t err = refresh_frame(spi, frame);
    if (err != ESP_OK) {
        gpio_set_level(CONFIG_EPD_PIN_RST, 0);
        ESP_LOGE(TAG, "panel held in reset after refresh failure");
    }
    esp_err_t cleanup = spi_bus_remove_device(spi);
    if (cleanup == ESP_OK) {
        cleanup = spi_bus_free(SPI2_HOST);
    }
    ESP_RETURN_ON_ERROR(err, TAG, "panel refresh");
    return cleanup;
}
