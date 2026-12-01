#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"

#include "app_fsm.h"
#include "ui_eyes.h"
#include "bsp_servo.h"

static const char *TAG = "APP_FSM";

static QueueHandle_t s_evt_queue = NULL;
static bot_state_t s_cur_state = BOT_STATE_IDLE;

//状态切换同一入口：在这里联动表情、舵机和音频
static void fsm_enter_state(bot_state_t new_state)
{
    if(s_cur_state == new_state) return;
    ESP_LOGI(TAG, "State transition :%d -> %d", s_cur_state, new_state);
    s_cur_state = new_state;

    switch (new_state){
        case BOT_STATE_IDLE:
            ui_eyes_set_state(BOT_STATE_IDLE);
            bsp_servo_play_action(SERVO_ACT_IDLE);
            break;
        case BOT_STATE_LISTENING:
            ui_eyes_set_state(BOT_STATE_LISTENING);
            bsp_servo_play_action(SERVO_ACT_LISTEN);
            break;
        case BOT_STATE_THINKING:
            ui_eyes_set_state(BOT_STATE_THINKING);
            bsp_servo_play_action(SERVO_ACT_THINK);
            break;
        case BOT_STATE_SPEAKING:
            ui_eyes_set_state(BOT_STATE_SPEAKING);
            bsp_servo_play_action(SERVO_ACT_SPEAK);
            break;
        case BOT_STATE_HAPPY:
            ui_eyes_set_state(BOT_STATE_HAPPY);
            bsp_servo_play_action(SERVO_ACT_HAPPY);
            break;
    }
}

static void fsm_task(void *arg)
{
    bot_event_t evt;
    while(1)
    {
        if(xQueueReceive(s_evt_queue, &evt, portMAX_DELAY) == pdTRUE){
            switch (evt){
                case BOT_EVT_WAKEUP:
                    fsm_enter_state(BOT_STATE_LISTENING);
                    break;
                case BOT_EVT_ASR_DONE:
                    fsm_enter_state(BOT_STATE_THINKING);
                    break;
                case BOT_EVT_TTS_START:
                    fsm_enter_state(BOT_STATE_SPEAKING);
                    break;
                case BOT_EVT_TOUCH_HAPPY:
                    fsm_enter_state(BOT_STATE_HAPPY);
                    break;
                case BOT_EVT_TTS_END:
                case BOT_EVT_TIMEOUT:
                    fsm_enter_state(BOT_STATE_IDLE);
                    break;
            }
        }
    }
}

esp_err_t app_fsm_init(void)
{
    s_evt_queue = xQueueCreate(16, sizeof(bot_event_t));
    if(!s_evt_queue) return ESP_ERR_NO_MEM;

    xTaskCreatePinnedToCore(fsm_task, "app_fsm_task", 4096, NULL, 4, NULL, 1);
    return ESP_OK;
}

void app_fsm_post_event(bot_event_t evt)
{
    if(s_evt_queue)
    {
        xQueueSend(s_evt_queue, &evt, 0);
    }
}

bot_state_t app_fsm_get_state(void)
{
    return s_cur_state;
}
