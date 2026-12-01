#ifndef __BSP_AUDIO_H
#define __BSP_AUDIO_H

#include "esp_err.h"
#include "driver/gpio.h"
#include <stdio.h>
#include <stddef.h>
#include "driver/i2s_std.h"

//音频同一标准 16kHz
#define BSP_AUDIO_SAMPLE_RATE 16000

/*==================INMP441引脚配置================*/
#define BSP_MIC_I2S_NUM     I2S_NUM_0
#define BSP_MIC_PIN_BCLK    GPIO_NUM_4
#define BSP_MIC_PIN_WS      GPIO_NUM_5
#define BSP_MIC_PIN_DIN     GPIO_NUM_6

/*==================MAX98357A引脚配置===============*/
#define BSP_SPK_I2S_NUM     I2S_NUM_1
#define BSP_SPK_PIN_BCLK    GPIO_NUM_15
#define BSP_SPK_PIN_WS      GPIO_NUM_16
#define BSP_SPK_PIN_DOUT    GPIO_NUM_7

esp_err_t bsp_audio_init(void);

esp_err_t bsp_audio_read(int16_t *dest, size_t samples, size_t *samples_read, uint32_t timeout_ms);

esp_err_t bsp_audio_write(const int16_t *src, size_t samples, size_t *samples_written, uint32_t timeout_ms);

#endif


