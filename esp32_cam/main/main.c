#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "esp_camera.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "wifi_manager.h"

static const char *TAG = "CAM_STREAM";

#define WIFI_SSID       "oneplus1"
#define WIFI_PASS       "s1234567"

// AI-Thinker ESP32-CAM 硬件引脚
#define CAM_PIN_PWDN    32
#define CAM_PIN_RESET   -1
#define CAM_PIN_XCLK    0
#define CAM_PIN_SIOD    26
#define CAM_PIN_SIOC    27
#define CAM_PIN_D7      35
#define CAM_PIN_D6      34
#define CAM_PIN_D5      39
#define CAM_PIN_D4      36
#define CAM_PIN_D3      21
#define CAM_PIN_D2      19
#define CAM_PIN_D1      18
#define CAM_PIN_D0      5
#define CAM_PIN_VSYNC   25
#define CAM_PIN_HREF    23
#define CAM_PIN_PCLK    22

static const char *MJPEG_BOUNDARY = "mjpeg_frame_boundary";

static esp_err_t init_ov2640(void)
{
    camera_config_t cfg = {
        .pin_pwdn     = CAM_PIN_PWDN,
        .pin_reset    = CAM_PIN_RESET,
        .pin_xclk     = CAM_PIN_XCLK,
        .pin_sccb_sda = CAM_PIN_SIOD,
        .pin_sccb_scl = CAM_PIN_SIOC,
        .pin_d7       = CAM_PIN_D7,
        .pin_d6       = CAM_PIN_D6,
        .pin_d5       = CAM_PIN_D5,
        .pin_d4       = CAM_PIN_D4,
        .pin_d3       = CAM_PIN_D3,
        .pin_d2       = CAM_PIN_D2,
        .pin_d1       = CAM_PIN_D1,
        .pin_d0       = CAM_PIN_D0,
        .pin_vsync    = CAM_PIN_VSYNC,
        .pin_href     = CAM_PIN_HREF,
        .pin_pclk     = CAM_PIN_PCLK,
        .xclk_freq_hz = 20000000,
        .ledc_timer   = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,
        .pixel_format = PIXFORMAT_JPEG,
        .frame_size   = FRAMESIZE_QVGA,     // 320x240 兼顾帧率与低延迟
        .jpeg_quality = 14,                 // 数值越小画质越高，12~16 较均衡
        .fb_count     = 2,                  // PSRAM 双缓冲
        .fb_location  = CAMERA_FB_IN_PSRAM,
        .grab_mode    = CAMERA_GRAB_LATEST,
    };
    return esp_camera_init(&cfg);
}

static esp_err_t video_stream_handler(httpd_req_t *req)
{
    char content_type[64];
    snprintf(content_type, sizeof(content_type), "multipart/x-mixed-replace; boundary=%s", MJPEG_BOUNDARY);
    httpd_resp_set_type(req, content_type);

    char part_header[128];
    esp_err_t res = ESP_OK;

    while (1) {
        camera_fb_t *fb = esp_camera_fb_get();
        if (!fb) {
            ESP_LOGE(TAG, "Frame capture failed");
            res = ESP_FAIL;
            break;
        }

        int hlen = snprintf(part_header, sizeof(part_header),
                            "\r\n--%s\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n",
                            MJPEG_BOUNDARY, (unsigned)fb->len);

        res = httpd_resp_send_chunk(req, part_header, hlen);
        if (res == ESP_OK) {
            res = httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);
        }

        esp_camera_fb_return(fb);
        if (res != ESP_OK) {
            break; // 客户端断开连接
        }
    }
    return res;
}

static void start_stream_server(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = 80;
    httpd_handle_t server = NULL;

    if (httpd_start(&server, &cfg) == ESP_OK) {
        httpd_uri_t uri = {
            .uri      = "/video",
            .method   = HTTP_GET,
            .handler  = video_stream_handler,
            .user_ctx = NULL,
        };
        httpd_register_uri_handler(server, &uri);
        ESP_LOGI(TAG, "MJPEG server ready at /video");
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(init_ov2640());
    ESP_ERROR_CHECK(wifi_manager_init(WIFI_SSID, WIFI_PASS, NULL));
    wifi_manager_wait_connected(portMAX_DELAY);
    start_stream_server();
}