#ifndef __AUDIO_SR_H
#define __AUDIO_SR_H

#include "esp_err.h"


//检测唤醒词回调
typedef void (*audio_sr_wakeup_cb_t)(void);

//VAD检测到说话结束回调，放回PSRAM中的16kHz 16bitPCM数据
typedef void (*audio_sr_record_done_cb_t)(const int16_t *pcm_data, size_t samples);

//唤醒后长时间未开口的超时回调(用于切回待机)
typedef void (*audio_sr_timeout_cb_t)(void);

esp_err_t audio_sr_init(audio_sr_wakeup_cb_t wakeup_cb, 
                        audio_sr_record_done_cb_t record_done_cb, 
                        audio_sr_timeout_cb_t timeout_cb);

#endif


