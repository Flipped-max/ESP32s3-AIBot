#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "bsp_audio.h"

static const char *TAG = "BSP_AUDIO";

static i2s_chan_handle_t s_rx_handle = NULL;
static i2s_chan_handle_t s_tx_handle = NULL;

//内部单次转换块大小(防止占用过大栈空间)
#define READ_CHUNK_SAMPLES 256

esp_err_t bsp_audio_init(void)
{
    //1.初始化INMP441 (I2S0 Rx)
    i2s_chan_config_t rx_chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(BSP_MIC_I2S_NUM, I2S_ROLE_MASTER);
    rx_chan_cfg.dma_desc_num = 6;
    rx_chan_cfg.dma_frame_num = 240;
    ESP_ERROR_CHECK(i2s_new_channel(&rx_chan_cfg, NULL, &s_rx_handle));

    i2s_std_config_t rx_std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(BSP_AUDIO_SAMPLE_RATE),
        //INMP441输出24-bit有效数据，放在32-bit槽位中，L/R接左声道
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = BSP_MIC_PIN_BCLK,
            .ws = BSP_MIC_PIN_WS,
            .dout = I2S_GPIO_UNUSED,
            .din = BSP_MIC_PIN_DIN,
            .invert_flags = {false, false, false},
        },
    };
    rx_std_cfg.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(s_rx_handle, &rx_std_cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(s_rx_handle));

    //2.初始化MAX98357A
    i2s_chan_config_t tx_chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(BSP_SPK_I2S_NUM, I2S_ROLE_MASTER);
    tx_chan_cfg.dma_desc_num = 6;
    tx_chan_cfg.dma_frame_num = 240;
    ESP_ERROR_CHECK(i2s_new_channel(&tx_chan_cfg, &s_tx_handle, NULL));

    i2s_std_config_t tx_std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(BSP_AUDIO_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = BSP_SPK_PIN_BCLK,
            .ws = BSP_SPK_PIN_WS,
            .dout = BSP_SPK_PIN_DOUT,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = {false, false, false},
        },
    };
    tx_std_cfg.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(s_tx_handle, &tx_std_cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(s_tx_handle));

    ESP_LOGI(TAG, "Audio initialized (16kHz, RX:I2S0 TX:I2S1)");
    return ESP_OK;
}

esp_err_t bsp_audio_read(int16_t *dest, size_t samples, size_t *samples_read, uint32_t timeout_ms)
{
    if(!s_rx_handle || !dest) return ESP_ERR_INVALID_ARG;
    
    int32_t raw_buf[READ_CHUNK_SAMPLES];
    size_t total_read = 0;

    while(total_read < samples)
    {
        size_t chunk = (samples - total_read > READ_CHUNK_SAMPLES) ? READ_CHUNK_SAMPLES :(samples - total_read);
        size_t bytes_read = 0;

        esp_err_t ret = i2s_channel_read(s_rx_handle, raw_buf, chunk *sizeof(int32_t), &bytes_read, pdMS_TO_TICKS(timeout_ms));
        if(ret != ESP_OK)
        {
            if(samples_read) * samples_read = total_read;
            return ret;
        }

        size_t got_samples = bytes_read / sizeof(uint32_t);
        for(size_t i = 0; i < got_samples; i++)
        {
            //右移14位
            int32_t val = raw_buf[i] >> 14;
            if(val > 32767) val = 32767;
            else if (val < -36768) val= -36768;
            dest[total_read + i] = (int16_t)val;
        }
        total_read += got_samples;
        
        if(got_samples < chunk) break;
    }

    if(samples_read) * samples_read = total_read;
    return ESP_OK;
}

esp_err_t bsp_audio_write(const int16_t *src, size_t samples, size_t *samples_written, uint32_t timeout_ms)
{
    if(!s_tx_handle || !src) return ESP_ERR_INVALID_ARG;

    size_t bytes_written = 0;
    esp_err_t ret = i2s_channel_write(s_tx_handle, src, samples * sizeof(int16_t), &bytes_written, pdMS_TO_TICKS(timeout_ms));
    if(samples_written)
    {
        *samples_written = bytes_written / sizeof(int16_t);
    }
    return ret;
}



