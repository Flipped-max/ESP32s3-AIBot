#include <stdlib.h>
#include <math.h>
#include "driver/ledc.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "bsp_servo.h"

static const char *TAG = "BSP_SERVO";

//LEDC硬件资源配置
#define SERVO_LEDC_MODE     LEDC_LOW_SPEED_MODE
#define SERVO_LEDC_TIMER    LEDC_TIMER_0
#define SERVO_LEDC_RES      LEDC_TIMER_14_BIT
#define SERVO_LEDC_FREQ_HZ  50
#define SERVO_YAW_CH        LEDC_CHANNEL_0
#define SERVO_PITCH_CH      LEDC_CHANNEL_1

//视觉追踪PD与死区参数
#define TRACK_DEADZONE_PX 12
#define KP_YAW            0.045f
#define KD_YAW            0.015f
#define KP_PITCH          0.040f
#define KD_PITCH          0.012f

typedef struct{
    bool active;
    float start_yaw;
    float start_pitch;
    float end_yaw;
    float end_pitch;
    uint32_t total_steps;
    uint32_t cur_step;
}smooth_move_t;

static portMUX_TYPE s_servo_mux = portMUX_INITIALIZER_UNLOCKED;

static float s_cur_yaw = 90.0f;
static float s_cur_pitch = 90.0f;
static float s_last_dx = 0.0f;
static float s_last_dy = 0.0f;

static smooth_move_t s_smooth = {0};
static volatile servo_action_t s_cur_action = SERVO_ACT_IDLE;
static uint8_t s_action_phase = 0;

static float clamp_f(float val, float min_v, float max_v)
{
    if(val < min_v) return min_v;
    if(val > max_v) return max_v;
    return val;
}

//角度(0-180)转14-bit LEDC 占空比 (0.5ms ~ 2.5ms)
static uint32_t angle_to_duty(float angle)
{
    float pulse_us = 500.0f + (angle / 180.0f) * 2000.0f;
    return (uint32_t)((pulse_us / 20000.0f) * (1 << SERVO_LEDC_RES));
}

void bsp_servo_set_angle(float yaw_deg, float pitch_deg)
{
    float clamped_yaw = clamp_f(yaw_deg, SERVO_YAW_MIN, SERVO_YAW_MAX);
    float clamped_pitch = clamp_f(pitch_deg, SERVO_PITCH_MIN, SERVO_PITCH_MAX);

    s_cur_yaw = clamped_yaw;
    s_cur_pitch = clamped_pitch;

    ledc_set_duty(SERVO_LEDC_MODE, SERVO_YAW_CH, angle_to_duty(clamped_yaw));
    ledc_update_duty(SERVO_LEDC_MODE, SERVO_YAW_CH);

    ledc_set_duty(SERVO_LEDC_MODE, SERVO_PITCH_CH, angle_to_duty(clamped_pitch));
    ledc_update_duty(SERVO_LEDC_MODE, SERVO_PITCH_CH);
}

void bsp_servo_move_smooth(float target_yaw, float target_pitch, uint32_t duration_ms)
{
    portENTER_CRITICAL(&s_servo_mux);
    s_smooth.start_yaw = s_cur_yaw;
    s_smooth.start_pitch = s_cur_pitch;
    s_smooth.end_yaw = clamp_f(target_yaw, SERVO_YAW_MIN, SERVO_YAW_MAX);
    s_smooth.end_pitch = clamp_f(target_pitch, SERVO_PITCH_MIN, SERVO_PITCH_MAX);
    s_smooth.total_steps = (duration_ms < 20) ? 1 : (duration_ms / 20); //50Hz = 20ms/步
    s_smooth.cur_step = 0;
    s_smooth.active = true;
    portEXIT_CRITICAL(&s_servo_mux);
}

void bsp_servo_track_update(int16_t dx, int16_t dy)
{
    //正在进行拟人预设动作时，暂不进行视觉追踪
    if(s_smooth.active || s_cur_action != SERVO_ACT_IDLE)
    {
        return;
    }
    float err_x = (abs(dx) < TRACK_DEADZONE_PX) ? 0.0f : (float)dx;
    float err_y = (abs(dy) < TRACK_DEADZONE_PX) ? 0.0f : (float)dy;
    
    float delta_yaw = KP_YAW * err_x + KD_YAW * (err_x - s_last_dx);
    float delta_pitch = KP_PITCH * err_y + KD_PITCH * (err_y - s_last_dy);
    
    s_last_dx = err_x;
    s_last_dy = err_y;

    //单次最大步进限幅，防止误检导致云台猛甩
    delta_yaw = clamp_f(delta_yaw, -5.0f, 5.0f);
    delta_pitch = clamp_f(delta_pitch, -4.0f, 4.0f);

    if(fabsf(delta_yaw) > 0.05f || fabsf(delta_pitch) > 0.05f)
    {
        bsp_servo_set_angle(s_cur_yaw - delta_yaw, s_cur_pitch + delta_pitch);
    }
}

void bsp_servo_track_reset(void)
{
    s_last_dx = 0.0f;
    s_last_dy = 0.0f;
}

void bsp_servo_play_action(servo_action_t action)
{
    s_cur_action = action;
    s_action_phase = 0;

    switch(action){
        case SERVO_ACT_IDLE:
            bsp_servo_move_smooth(90.0f, 90.0f, 500);
            break;
        case SERVO_ACT_LISTEN:
            bsp_servo_move_smooth(90.0f, 76.0f, 500);
            break;
        case SERVO_ACT_THINK:
            bsp_servo_move_smooth(72.0f, 82.0f, 500);
            break;
        case SERVO_ACT_SPEAK:
            bsp_servo_move_smooth(90.0f, 84.0f, 300);
            break;
        case SERVO_ACT_HAPPY:
            bsp_servo_move_smooth(90.0f, 78.0f, 220);
            break;
    }
}

//50Hz固定周期插补与动作编排任务(Core 1)
static void servo_ctrl_task(void *arg)
{
    TickType_t last_wake = xTaskGetTickCount();

    while(1)
    {
        bool is_active = false;
        float next_yaw = s_cur_yaw;
        float next_pitch = s_cur_pitch;

        portENTER_CRITICAL(&s_servo_mux);
        if(s_smooth.active)
        {
            is_active = true;
            s_smooth.cur_step++;
            float t = (float)s_smooth.cur_step / (float)s_smooth.total_steps;
            if(t >= 1.0f)
            {
                t = 1.0f;
                s_smooth.active = false;
            }
            //Smoothstep S型缓动公式： 3t^2 - 2t^3
            float  ease = t * t * (3.0f - 2.0f * t); 
            next_yaw = s_smooth.start_yaw + (s_smooth.end_yaw - s_smooth.start_yaw) * ease;
            next_pitch = s_smooth.start_pitch + (s_smooth.end_pitch - s_smooth.start_pitch) * ease;
        }
        portEXIT_CRITICAL(&s_servo_mux);

        if(is_active)
        {
            bsp_servo_set_angle(next_yaw, next_pitch);
        }
        else
        {
            //当前插补帧完成后，若是循环/多段动作，自动衔接下一段
            switch(s_cur_action){
                case SERVO_ACT_THINK:
                    s_action_phase ^= 1;
                    bsp_servo_move_smooth(s_action_phase ? 72.0f : 108.0f, 82.0f, 900);
                    break;
                case SERVO_ACT_SPEAK:
                    s_action_phase ^= 1;
                    bsp_servo_move_smooth(90.0f, s_action_phase ? 84.0f : 96.0f, 420);
                    break;
                case SERVO_ACT_HAPPY:
                    if(s_action_phase < 3)
                    {
                        s_action_phase ++;
                        float p = (s_action_phase % 2) ? 78.0f : 102.0f;
                        bsp_servo_move_smooth(90.0f, p, 260);
                    }
                    else
                    {
                        s_cur_action = SERVO_ACT_IDLE;
                        bsp_servo_move_smooth(90.0f, 90.0f, 400);
                    }
                    break;
                
                default:
                    break;
            }
        }
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(20));

    }
}

esp_err_t bsp_servo_init(void)
{
    ledc_timer_config_t timer_cfg = {
        .speed_mode      = SERVO_LEDC_MODE,
        .duty_resolution = SERVO_LEDC_RES,
        .timer_num       = SERVO_LEDC_TIMER,
        .freq_hz         = SERVO_LEDC_FREQ_HZ,
        .clk_cfg         = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_cfg));

    ledc_channel_config_t ch_yaw = {
        .gpio_num   = SERVO_YAW_PIN,
        .speed_mode = SERVO_LEDC_MODE,
        .channel    = SERVO_YAW_CH,
        .timer_sel  = SERVO_LEDC_TIMER,
        .duty       = angle_to_duty(90.0f),
        .hpoint     = 0,
    };

    ESP_ERROR_CHECK(ledc_channel_config(&ch_yaw));

    ledc_channel_config_t ch_pitch = {
        .gpio_num   = SERVO_PITCH_PIN,
        .speed_mode = SERVO_LEDC_MODE,
        .channel    = SERVO_PITCH_CH,
        .timer_sel  = SERVO_LEDC_TIMER,
        .duty       = angle_to_duty(90.0f),
        .hpoint     = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&ch_pitch));

    xTaskCreatePinnedToCore(servo_ctrl_task, "servo_ctrl_task", 3072, NULL, 5, NULL, 1);
    ESP_LOGI(TAG, "Servos initizlized (Yaw:GPIO%d, Pitch:GPIO%d)", SERVO_YAW_PIN, SERVO_PITCH_PIN);
    return ESP_OK;
}