#pragma once

#include <stddef.h>
#include <stdint.h>

#include "epaper_panel.h"
#include "esp_err.h"

/* 在启动阶段调用一次，随后业务任务可以提交图像。 */
esp_err_t epaper_display_init(void);

/* 输入为所选面板的 epaper_panel_get()->frame_size 字节，逐行排列，每字节高位像素在前。
 * 函数先复制图像，再阻塞到刷新及关电完成，返回真实结果。
 * 必须从任务上下文调用；并发提交返回ESP_ERR_INVALID_STATE。
 * 图像缩放、PNG/JPEG解码和颜色量化由调用方在提交前完成。 */
esp_err_t epaper_display_show(const uint8_t *frame, size_t length, epd_mode_t mode);
