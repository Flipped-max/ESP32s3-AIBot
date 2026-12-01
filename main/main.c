#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "bsp_lcd.h"
#include "ui_lvgl.h"
#include "app_fsm.h"
#include "bsp_audio.h"
#include "audio_sr.h"
#include "wifi_manager.h"
#include "app_config.h"
#include "bsp_servo.h"

static const char *TAG = "APP_Main";

static void on_voice_wakeup(void)
{
    app_fsm_post_event(BOT_EVT_WAKEUP);
}

static void on_record_done(const int16_t *pcm_data, size_t samples)
{
    app_fsm_post_event(BOT_EVT_ASR_DONE);

    vTaskDelay(pdMS_TO_TICKS(500));
    app_fsm_post_event(BOT_EVT_TTS_START);
    size_t written = 0;
    bsp_audio_write(pcm_data, samples, &written, 10000);
    app_fsm_post_event(BOT_EVT_TTS_END);
}

static void on_wait_timeout(void)
{
    app_fsm_post_event(BOT_EVT_TIMEOUT);
}

static void on_wifi_status_change(bool connected)
{
    if(connected)
    {
        ESP_LOGI(TAG, "NetWork is REDY! Can start AI cloud service");
    }
    else
    {
        ESP_LOGW(TAG, "NetWork LOST! Waiting for auto-reconnect..");
    }
}

// void app_main(void)
// {
//     esp_lcd_panel_io_handle_t lcd_io = NULL;
//     esp_lcd_panel_handle_t lcd_panel = NULL;

//     ESP_ERROR_CHECK(bsp_lcd_init(&lcd_io, &lcd_panel));

//     ESP_ERROR_CHECK(ui_lvgl_init(lcd_io, lcd_panel));

//     ESP_ERROR_CHECK(bsp_servo_init());

//     ESP_ERROR_CHECK(app_fsm_init());

//     ESP_ERROR_CHECK(bsp_audio_init());

//     ESP_ERROR_CHECK(audio_sr_init(on_voice_wakeup, on_record_done, on_wait_timeout));

//     ESP_ERROR_CHECK(wifi_manager_init(WiFi_CONFIG_SSID, WiFi_CONFIG_PASSWORD, on_wifi_status_change));
// }

void app_main(void)
{
    bsp_servo_init();
    while (1) {
        bsp_servo_move_smooth(90.0f, 120.0f, 500);
        vTaskDelay(pdMS_TO_TICKS(1000));
        bsp_servo_move_smooth(90.0f, 60.0f, 500);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}