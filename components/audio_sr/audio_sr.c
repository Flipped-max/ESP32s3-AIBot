#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_afe_sr_iface.h"
#include "esp_afe_sr_models.h"
#include "esp_wn_iface.h"
#include "esp_wn_models.h"
#include "model_path.h"

#include "audio_sr.h"
#include "bsp_audio.h"

static const char *TAG = "AUDIO_SR";

/*=====================VAD录音时间参数配置====================*/
#define SR_MAX_RECORD_SEC       8       //单次最大录音时长
#define SR_SILENCE_STOP_MS      1200    //说话后连续静音超过1.2秒判定说完
#define SR_WAIT_SPEECH_MS       4000    //唤醒后超过4秒没开口则超时退出
#define SR_MAX_RECORD_SAMPLES   (BSP_AUDIO_SAMPLE_RATE * SR_MAX_RECORD_SEC)

typedef enum{
    SR_STATE_WAIT_WAKEUP = 0,   //待机监听唤醒词
    SR_STATE_WAIT_SPEECH,       //已唤醒，等待用户开始说话
    SR_STATE_RECORDING          //正在录制人声到PSRAM
}sr_vad_state_t;


static const esp_afe_sr_iface_t *s_afe_handle = NULL;
static esp_afe_sr_data_t *s_afe_data = NULL;

static audio_sr_wakeup_cb_t      s_wakeup_cb      = NULL;
static audio_sr_record_done_cb_t s_record_done_cb = NULL;
static audio_sr_timeout_cb_t     s_timeout_cb     = NULL;

static int16_t *s_rec_buf = NULL;
//任务1从INMP441读取16kHz PCM并为给AFE
static void sr_feed_task(void *arg)
{
    int feed_chunksize = s_afe_handle->get_feed_chunksize(s_afe_data);
    int16_t *i2s_buff = heap_caps_malloc(feed_chunksize *sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if(!i2s_buff)
    {
        ESP_LOGE(TAG, "Failed to allocate feed buffer");
        vTaskDelete(NULL);
    }

    while(1)
    {
        size_t samples_read = 0;
        esp_err_t ret = bsp_audio_read(i2s_buff, feed_chunksize, &samples_read, 1000);
        if(ret == ESP_OK && samples_read == feed_chunksize)
        {
            s_afe_handle->feed(s_afe_data, i2s_buff);
        }
    }
}

//任务2：从AFE拉取识别结果，检测到唤醒词后触发回调
static void sr_detect_task(void *arg)
{
    int fetch_chunksize = s_afe_handle->get_fetch_chunksize(s_afe_data);
    uint32_t frame_ms = (fetch_chunksize * 1000) / BSP_AUDIO_SAMPLE_RATE; //通常为32ms/帧
    
    sr_vad_state_t state = SR_STATE_WAIT_WAKEUP;
    size_t rec_samples = 0;
    uint32_t silence_ms = 0;
    uint32_t wait_ms = 0;
    
    while(1){
        afe_fetch_result_t *res = s_afe_handle->fetch(s_afe_data);
        if(!res || res->ret_value == ESP_FAIL){
            continue;
        }

        switch (state){
            case SR_STATE_WAIT_WAKEUP:
                if(res->wakeup_state == WAKENET_DETECTED){
                    ESP_LOGI(TAG, "Wake word detected! Start waiting for speech...");
                    //临时关闭唤醒词检测，避免说话过程中重复触发
                    s_afe_handle->disable_wakenet(s_afe_data);

                    rec_samples = 0;
                    silence_ms = 0;
                    wait_ms = 0;
                    state = SR_STATE_WAIT_SPEECH;

                    if(s_wakeup_cb){
                        s_wakeup_cb();
                    }
                }
                break;
            case SR_STATE_WAIT_SPEECH:
                if(res->vad_state == AFE_VAD_SPEECH){
                    ESP_LOGI(TAG, "Speech detected, recording to PSRAM...");
                    state = SR_STATE_RECORDING;
                    silence_ms = 0;

                    //把当前帧人声也存进入，防止吞掉第一个字
                    size_t chunk_sampes = res->data_size / sizeof(int16_t);
                    if(rec_samples + chunk_sampes <= SR_MAX_RECORD_SAMPLES){
                        memcpy(&s_rec_buf[rec_samples], res->data, res->data_size);
                        rec_samples += chunk_sampes;
                    }
                }else{
                    wait_ms += frame_ms;
                    if(wait_ms >= SR_WAIT_SPEECH_MS){
                        ESP_LOGW(TAG, "Wait sppech timeout, back to IDLE");
                        s_afe_handle->enable_wakenet(s_afe_data);
                        state = SR_STATE_WAIT_WAKEUP;
                        if(s_timeout_cb){
                            s_timeout_cb();
                        }
                    }
                }
                break;
            case SR_STATE_RECORDING:{
                size_t chunk_samples = res->data_size / sizeof(int16_t);
                if(rec_samples + chunk_samples <= SR_MAX_RECORD_SAMPLES){
                    memcpy(&s_rec_buf[rec_samples], res->data, res->data_size);
                    rec_samples += chunk_samples;
                }

                if(res->vad_state == AFE_VAD_SPEECH){
                    silence_ms += frame_ms;
                }

                //满足连续静音超时或达到最大录音时长则结束录音
                if(silence_ms >= SR_SILENCE_STOP_MS || rec_samples >= SR_MAX_RECORD_SAMPLES){
                    ESP_LOGI(TAG,"Recording finished! Total samples :%u(%.2f s),", 
                             (unsigned)rec_samples, (float)rec_samples / BSP_AUDIO_SAMPLE_RATE);
                    s_afe_handle->enable_wakenet(s_afe_data);
                    state = SR_STATE_WAIT_WAKEUP;
                    
                    if(s_record_done_cb){
                        s_record_done_cb(s_rec_buf, rec_samples);
                    }
                }
                break;
            }
        }
    }
}

esp_err_t audio_sr_init(audio_sr_wakeup_cb_t wakeup_cb,
                        audio_sr_record_done_cb_t record_done_cb,
                        audio_sr_timeout_cb_t timeout_cb)
{
    s_wakeup_cb = wakeup_cb;
    s_record_done_cb = record_done_cb;
    s_timeout_cb = timeout_cb;

    //1.在PSRAM中一次性申请录音缓冲区，避免重复malloc/free产生碎片
    s_rec_buf = heap_caps_malloc(SR_MAX_RECORD_SAMPLES * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if(!s_rec_buf){
        ESP_LOGE(TAG, "Failed to allocate %d KB PSRAM for recording", (SR_MAX_RECORD_SAMPLES *2) / 1024);
        return ESP_ERR_NO_MEM;
    }

    //2.加载模型
    srmodel_list_t *models = esp_srmodel_init("model");
    if(!models){
        ESP_LOGE(TAG, "Failed to init SR model");
        return ESP_FAIL;
    }

    char *wn_name = esp_srmodel_filter(models, ESP_WN_PREFIX, NULL);
    if(!wn_name){
        ESP_LOGE(TAG, "No WakeNet model found");
        return ESP_FAIL;
    }

    //3.配置AFE(开启降噪 + VAD端点检测 + WakeNet)
    s_afe_handle = &ESP_AFE_SR_HANDLE;
    afe_config_t afe_config = AFE_CONFIG_DEFAULT();
    afe_config.pcm_config.total_ch_num = 1;
    afe_config.pcm_config.mic_num      = 1;
    afe_config.pcm_config.ref_num      = 0;
    afe_config.aec_init                = false;
    afe_config.se_init                 = true;
    afe_config.vad_init                = true;
    afe_config.vad_mode                = VAD_MODE_3;
    afe_config.wakenet_init            = true;
    afe_config.wakenet_model_name      = wn_name;
    afe_config.wakenet_mode            = DET_MODE_90;
    afe_config.memory_alloc_mode       = AFE_MEMORY_ALLOC_MORE_PSRAM;
    
    s_afe_data = s_afe_handle->create_from_config(&afe_config);
    if(!s_afe_data){
        ESP_LOGE(TAG, "Failed to create AFE instance");
        return ESP_FAIL;
    }

    xTaskCreatePinnedToCore(sr_feed_task, "sr_feed_task", 8192, NULL, 6, NULL, 0);
    xTaskCreatePinnedToCore(sr_detect_task, "sr_detect_task", 8192, NULL, 6, NULL, 0);

    ESP_LOGI(TAG, "ESP-SR with VAD recording initialized");
    return ESP_OK;
}



