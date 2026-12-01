#ifndef __APP_FSM_H
#define __APP_FSM_H

#include "esp_err.h"

//机器人核心状态
typedef enum{
    BOT_STATE_IDLE = 0,     //待机(正常眨眼)
    BOT_STATE_LISTENING,    //聆听(眼睛睁大/专注)
    BOT_STATE_THINKING,     //思考(眼睛眯起/左右看)
    BOT_STATE_SPEAKING,     //说话(开行/动态起伏)
    BOT_STATE_HAPPY         //开行(弯眼笑)
}bot_state_t;

//系统事件类型
typedef enum{
    BOT_EVT_WAKEUP = 0,     //语音唤醒或按键触发
    BOT_EVT_ASR_DONE,       //语音识别完成，开始请求大模型
    BOT_EVT_TTS_START,      //开始播报回复
    BOT_EVT_TTS_END,        //播报结束
    BOT_EVT_TOUCH_HAPPY,    //摸头/交互开心
    BOT_EVT_TIMEOUT         //超时回到待机
}bot_event_t;

esp_err_t app_fsm_init(void);

void app_fsm_post_event(bot_event_t evt);

bot_state_t app_fsm_get_state(void);

#endif


