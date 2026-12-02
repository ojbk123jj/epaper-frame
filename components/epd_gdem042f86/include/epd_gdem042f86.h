#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#include "epd_panel.h"

/* 2bit 颜色编码，与 SSD2683 的 4 色数据一致 */
typedef enum {
    EPD_COLOR_BLACK  = 0x0,
    EPD_COLOR_WHITE  = 0x1,
    EPD_COLOR_YELLOW = 0x2,
    EPD_COLOR_RED    = 0x3,
} epd_color_t;

/* 本板固定恢复间隔；由驱动补足两次操作之间尚未经过的时间。 */
#define EPD_RECOVERY_INTERVAL_MS 8000U

typedef struct {
    int pin_sck;
    int pin_mosi;
    int pin_cs;
    int pin_dc;
    int pin_rst;
    int pin_busy;
    int spi_host;   /* 例如 SPI2_HOST */
    int clock_hz;
    bool fb_in_psram;
} epd_config_t;

typedef struct epd_dev *epd_handle_t;

/* 使用 Kconfig 默认引脚与频率 */
void epd_default_config(epd_config_t *cfg);

esp_err_t epd_new(const epd_config_t *cfg, epd_handle_t *out);
esp_err_t epd_del(epd_handle_t h);

uint8_t *epd_fb(epd_handle_t h);

/* 一次完整事务：复位 -> 初始化 -> 写帧 -> 刷新 -> 关电/休眠 -> 保持复位。
 * 下一次事务满足最小恢复间隔，并保持 RST 低电平至少 1000ms，再释放并初始化。 */
esp_err_t epd_refresh(epd_handle_t h, epd_mode_t mode, uint32_t *elapsed_ms);
/* 完成关电/休眠后保持 RST 低；重复调用成功返回，故障保持复位时返回 INVALID_STATE。 */
esp_err_t epd_sleep(epd_handle_t h);
