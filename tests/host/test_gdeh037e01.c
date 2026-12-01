#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "epd_gdeh037e01.h"
#include "epaper_panel.h"
#include "mock.h"

#ifdef CONFIG_EPD_GDEH037E01_BUSY_ACTIVE_HIGH
#define BUSY_LEVEL 1
#else
#define BUSY_LEVEL 0
#endif

#define FRAME_BYTES 172800
#define NATIVE_ROW_BYTES (GDEH037E01_HEIGHT / 2)

static const uint8_t commands[] = {0xE9, 0x10, 0x04, 0x12, 0x02, 0x07};
static struct {
    int gpio[49];
    int64_t now_us;
    int64_t busy_from_us;
    int64_t busy_until_us;
    size_t commands_sent;
    size_t frame_bytes;
    bool spi_added;
    bool bus_initialized;
    bool fail_frame;
    bool skip_refresh_busy;
} panel;

int gpio_config(const gpio_config_t *config)
{
    if (config->mode == GPIO_MODE_INPUT) {
        assert(config->pin_bit_mask == (1ULL << CONFIG_EPD_PIN_BUSY));
        assert(config->pull_up_en == (1 - BUSY_LEVEL));
        assert(config->pull_down_en == BUSY_LEVEL);
    }
    return ESP_OK;
}

int gpio_set_level(int pin, int level)
{
    panel.gpio[pin] = level;
    return ESP_OK;
}

int gpio_get_level(int pin)
{
    assert(pin == CONFIG_EPD_PIN_BUSY);
    const bool busy = panel.now_us >= panel.busy_from_us && panel.now_us < panel.busy_until_us;
    return busy ? BUSY_LEVEL : 1 - BUSY_LEVEL;
}

int spi_bus_initialize(int host, const spi_bus_config_t *bus, int dma)
{
    assert(host == SPI2_HOST && dma == SPI_DMA_CH_AUTO);
    assert(bus->sclk_io_num == CONFIG_EPD_PIN_SCK && bus->mosi_io_num == CONFIG_EPD_PIN_MOSI);
    assert(!panel.bus_initialized);
    panel.bus_initialized = true;
    return ESP_OK;
}

int spi_bus_add_device(int host, const spi_device_interface_config_t *config, spi_device_handle_t *spi)
{
    assert(host == SPI2_HOST && config->mode == 0 && config->spics_io_num == -1);
    assert(panel.bus_initialized && !panel.spi_added);
    panel.spi_added = true;
    *spi = &panel;
    return ESP_OK;
}

int spi_bus_remove_device(spi_device_handle_t spi)
{
    assert(spi == &panel && panel.spi_added);
    panel.spi_added = false;
    return ESP_OK;
}

int spi_bus_free(int host)
{
    assert(host == SPI2_HOST && panel.bus_initialized && !panel.spi_added);
    panel.bus_initialized = false;
    return ESP_OK;
}

int spi_device_polling_transmit(spi_device_handle_t spi, spi_transaction_t *transaction)
{
    assert(spi == &panel && panel.gpio[CONFIG_EPD_PIN_RST] == 1);
    assert(panel.gpio[CONFIG_EPD_PIN_CS] == 0 && gpio_get_level(CONFIG_EPD_PIN_BUSY) != BUSY_LEVEL);
    const uint8_t *data = transaction->flags & SPI_TRANS_USE_TXDATA ?
                          transaction->tx_data : transaction->tx_buffer;
    const size_t length = transaction->length / 8;
    if (panel.gpio[CONFIG_EPD_PIN_DC] == 0) {
        assert(length == 1 && panel.commands_sent < sizeof(commands));
        assert(data[0] == commands[panel.commands_sent++]);
        if (data[0] == 0x04) {
            assert(panel.frame_bytes == FRAME_BYTES);
        }
        if (data[0] == 0x04 || data[0] == 0x02 || (data[0] == 0x12 && !panel.skip_refresh_busy)) {
            panel.busy_from_us = panel.now_us + 2000;
            panel.busy_until_us = panel.now_us + 5000;
        }
    } else if (commands[panel.commands_sent - 1] == 0x10) {
        if (panel.fail_frame) {
            return ESP_FAIL;
        }
        assert(panel.frame_bytes + length <= FRAME_BYTES);
        for (size_t i = 0; i < length; ++i) {
            const size_t offset = panel.frame_bytes + i;
            /* Native stream starts at the lower left and ends at the upper right. */
            const uint8_t expected = offset == 0 ? 0x31 :
                offset == NATIVE_ROW_BYTES - 1 ? 0x16 :
                offset == FRAME_BYTES - NATIVE_ROW_BYTES ? 0x21 :
                offset == FRAME_BYTES - 1 ? 0x15 : 0x11;
            assert(data[i] == expected);
        }
        panel.frame_bytes += length;
    } else {
        const uint8_t param = commands[panel.commands_sent - 1] == 0xE9 ? 0x01 :
                              commands[panel.commands_sent - 1] == 0x07 ? 0xA5 : 0x00;
        assert(length == 1 && data[0] == param);
    }
    return ESP_OK;
}

int64_t esp_timer_get_time(void)
{
    return panel.now_us;
}

void vTaskDelay(unsigned ticks)
{
    panel.now_us += (int64_t)ticks * 1000;
}

static void assert_cleanup(int reset_level)
{
    assert(!panel.bus_initialized && !panel.spi_added);
    assert(panel.gpio[CONFIG_EPD_PIN_CS] == 1);
    assert(panel.gpio[CONFIG_EPD_PIN_RST] == reset_level);
}

int main(void)
{
    static uint8_t image[GDEH037E01_FRAME_SIZE];
    memset(image, 0x11, sizeof(image));
    image[0] = 0x61;
    image[GDEH037E01_WIDTH / 2 - 1] = 0x15;
    image[sizeof(image) - GDEH037E01_WIDTH / 2] = 0x31;
    image[sizeof(image) - 1] = 0x12;
    assert(epd_gdeh037e01_show(image, sizeof(image) - 1) == ESP_ERR_INVALID_ARG);
    image[0] = 0x41;
    assert(epd_gdeh037e01_show(image, sizeof(image)) == ESP_ERR_INVALID_ARG);
    assert(panel.commands_sent == 0);
    image[0] = 0x61;

    assert(epd_gdeh037e01_show(image, sizeof(image)) == ESP_OK);
    assert(panel.commands_sent == sizeof(commands));
    assert_cleanup(1);

    memset(&panel, 0, sizeof(panel));
    panel.skip_refresh_busy = true;
    assert(epd_gdeh037e01_show(image, sizeof(image)) == ESP_ERR_TIMEOUT);
    assert(panel.commands_sent == 4);
    assert_cleanup(0);

    memset(&panel, 0, sizeof(panel));
    panel.fail_frame = true;
    assert(epd_gdeh037e01_show(image, sizeof(image)) == ESP_FAIL);
    assert(panel.commands_sent == 2);
    assert_cleanup(0);

    puts("GDEH037E01 portrait scan order, BUSY and SPI failures passed");
    return 0;
}
