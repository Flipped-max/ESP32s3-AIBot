#ifndef __CLOUD_AI_H
#define __CLOUD_AI_H

#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"

typedef void (*cloud_ai_cb_t)(void);

esp_err_t cloud_ai_init(const char *server_url,
                        cloud_ai_cb_t on_tts_start,
                        cloud_ai_cb_t on_tts_end);

esp_err_t cloud_ai_send_audio(const int16_t *pcm_data, size_t samples);

#endif

