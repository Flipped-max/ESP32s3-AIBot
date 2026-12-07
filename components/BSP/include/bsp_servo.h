#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

//舵机信号引脚
#define SERVO_YAW_PIN   1
#define SERVO_PITCH_PIN 2

//机械限位信号引脚
#define SERVO_YAW_MIN   15.0f
#define SERVO_YAW_MAX   165.0f
#define SERVO_PITCH_MIN 45.0f
#define SERVO_PITCH_MAX 135.0f

//机器人模拟动作类型
typedef enum{
    SERVO_ACT_IDLE = 0, //回中待机
    SERVO_ACT_LISTEN,   //聆听：微微抬头专注
    SERVO_ACT_THINK,    //思考：左右慢速偏头
    SERVO_ACT_SPEAK,    //说话：柔和循环点头
    SERVO_ACT_HAPPY     //开心：轻快双点头后回中
}servo_action_t;

esp_err_t bsp_servo_init(void);

void bsp_servo_set_angle(float yaw_deg, float pitch_deg);

void bsp_servo_move_smooth(float target_yaw, float target_pitch, uint32_t duration_ms);

void bsp_servo_track_update(int16_t dx, int16_t dy);

void bsp_servo_track_reset(void);

void bsp_servo_play_action(servo_action_t action);

