#ifndef __VISION_TRACK_H
#define __VISION_TRACK_H

#include <stdint.h>
#include "esp_err.h"

/**
 * @brief 启动 UDP 视觉追踪接收任务，监听上位机发来的目标偏移量并驱动云台追踪
 *
 * @param udp_port 本地监听的 UDP 端口号（需与上位机 S3_UDP_PORT 一致，例如 8888）
 * @return esp_err_t ESP_OK 表示任务创建成功
 */
esp_err_t vision_track_init(uint16_t udp_port);

#endif
