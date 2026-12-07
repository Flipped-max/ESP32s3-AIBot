#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "bsp_lcd.h"
#include "ui_lvgl.h"
#include "app_fsm.h"
#include "bsp_audio.h"
#include "bsp_servo.h"
#include "audio_sr.h"
#include "wifi_manager.h"
#include "cloud_ai.h"
#include "vision_track.h"
#include "app_config.h"

static const char *TAG = "APP_MAIN";

// 替换为你的 Python 语音网关局域网地址（注意路由为 /chat/audio）
#define CLOUD_AI_SERVER_URL "http://10.84.13.166:8000/chat/audio"
#define VISION_UDP_PORT     8888

static void on_voice_wakeup(void)
{
    app_fsm_post_event(BOT_EVT_WAKEUP);
}

static void on_record_done(const int16_t *pcm_data, size_t samples)
{
    app_fsm_post_event(BOT_EVT_ASR_DONE);

    if (cloud_ai_send_audio(pcm_data, samples) != ESP_OK) {
        ESP_LOGW(TAG, "Cloud AI busy or failed, return to idle");
        app_fsm_post_event(BOT_EVT_TIMEOUT);
    }
}

static void on_wait_timeout(void)
{
    app_fsm_post_event(BOT_EVT_TIMEOUT);
}

static void on_tts_start(void)
{
    app_fsm_post_event(BOT_EVT_TTS_START);
}

static void on_tts_end(void)
{
    app_fsm_post_event(BOT_EVT_TTS_END);
}

static void on_wifi_status_change(bool connected)
{
    if (connected) {
        ESP_LOGI(TAG, "Network ready, cloud AI available");
    } else {
        ESP_LOGW(TAG, "Network lost, waiting for reconnect...");
    }
}

void app_main(void)
{
    esp_lcd_panel_io_handle_t lcd_io = NULL;
    esp_lcd_panel_handle_t lcd_panel = NULL;

    // 1. 显示与 LVGL UI
    ESP_ERROR_CHECK(bsp_lcd_init(&lcd_io, &lcd_panel));
    ESP_ERROR_CHECK(ui_lvgl_init(lcd_io, lcd_panel));

    // 2. 舵机云台与有限状态机
    ESP_ERROR_CHECK(bsp_servo_init());
    ESP_ERROR_CHECK(app_fsm_init());

    // 3. 音频外设与网络/云端 AI 服务/视觉追踪
    ESP_ERROR_CHECK(bsp_audio_init());
    ESP_ERROR_CHECK(wifi_manager_init(WiFi_CONFIG_SSID, WiFi_CONFIG_PASSWORD, on_wifi_status_change));
    ESP_ERROR_CHECK(cloud_ai_init(CLOUD_AI_SERVER_URL, on_tts_start, on_tts_end));
    ESP_ERROR_CHECK(vision_track_init(VISION_UDP_PORT));

    // 4. 离线语音唤醒与 VAD 录音
    ESP_ERROR_CHECK(audio_sr_init(on_voice_wakeup, on_record_done, on_wait_timeout));
}
