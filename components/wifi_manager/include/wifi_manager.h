#ifndef __WIFI_MANAGER_H
#define __WIFI_MANAGER_H

#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

//WiFi 状态变化回调(connected = true 表示已获取到IP,false 表示已断开)
typedef void (*wifi_status_cb_t)(bool connected);

//初始化并启动Wi-Fi STA连接(非阻塞)
esp_err_t wifi_manager_init(const char *ssid, const char *password, wifi_status_cb_t status_cb);

//查询当前是否已经联网
bool wifi_manager_is_connected(void);

//阻塞等待联网就绪
esp_err_t wifi_manager_wait_connected(uint32_t timeout_ms);

#endif


