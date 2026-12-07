#include <string.h>
#include <errno.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "esp_log.h"

#include "vision_track.h"
#include "bsp_servo.h"
#include "wifi_manager.h"

static const char *TAG = "VISION_TRACK";

// 与 Python 上位机 struct.pack("<hhB", dx, dy, detected) 严格对齐
#pragma pack(push, 1)
typedef struct {
    int16_t dx;
    int16_t dy;
    uint8_t detected;
} vision_pkt_t;
#pragma pack(pop)

_Static_assert(sizeof(vision_pkt_t) == 5, "vision_pkt_t must be 5 bytes");

static uint16_t s_udp_port = 8888;

static void vision_track_task(void *arg)
{
    uint16_t port = *(uint16_t *)arg;

    // 等待 Wi-Fi 连接成功并获取到 IP 后再创建 Socket
    wifi_manager_wait_connected(portMAX_DELAY);

    while (1) {
        int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
        if (sock < 0) {
            ESP_LOGE(TAG, "Failed to create UDP socket: errno %d", errno);
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }

        // 设置 1 秒接收超时，便于在丢失信号时重置 PD 微分状态
        struct timeval timeout = {
            .tv_sec = 1,
            .tv_usec = 0,
        };
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

        struct sockaddr_in listen_addr = {
            .sin_family = AF_INET,
            .sin_addr.s_addr = htonl(INADDR_ANY),
            .sin_port = htons(port),
        };

        if (bind(sock, (struct sockaddr *)&listen_addr, sizeof(listen_addr)) < 0) {
            ESP_LOGE(TAG, "UDP bind port %u failed: errno %d", port, errno);
            close(sock);
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }

        ESP_LOGI(TAG, "Listening for vision UDP packets on port %u", port);

        uint8_t rx_buf[16];
        struct sockaddr_in source_addr;
        socklen_t socklen = sizeof(source_addr);

        while (1) {
            int len = recvfrom(sock, rx_buf, sizeof(rx_buf), 0,
                               (struct sockaddr *)&source_addr, &socklen);
            if (len < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK) {
                    // 超时未收到新帧，重置微分误差避免目标重现时云台猛甩
                    bsp_servo_track_reset();
                    continue;
                }
                ESP_LOGW(TAG, "UDP recvfrom error: errno %d, recreating socket...", errno);
                break;
            }

            if (len == sizeof(vision_pkt_t)) {
                vision_pkt_t pkt;
                memcpy(&pkt, rx_buf, sizeof(pkt));
                if (pkt.detected) {
                    bsp_servo_track_update(pkt.dx, pkt.dy);
                } else {
                    bsp_servo_track_reset();
                }
            }
        }

        close(sock);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

esp_err_t vision_track_init(uint16_t udp_port)
{
    if (udp_port == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    s_udp_port = udp_port;

    // 固定在 Core 1 上运行，与 servo_ctrl_task / app_fsm_task 同核
    BaseType_t ret = xTaskCreatePinnedToCore(
        vision_track_task, "vision_track_task", 4096, &s_udp_port, 4, NULL, 1);
    if (ret != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}
