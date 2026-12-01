#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_http_client.h"
#include "esp_log.h"

#include "cloud_ai.h"
#include "bsp_audio.h"
#include "wifi_manager.h"

static const char *TAG = "CLOUD_AI";

#define HTTP_TX_CHUNK_SIZE 4096
#define HTTP_RX_BUF_SIZE 2048

typedef struct 
{
    const int16_t *pcm_data;
    size_t samples;
}ai_audio_req_t;

static QueueHandle_t s_req_queue = NULL;
static char          s_server_url[128] = {0};
static cloud_ai_cb_t s_on_tts_start = NULL;
static cloud_ai_cb_t s_on_tts_end   = NULL;

//执行一次完整的HTTP POST上传+流式接收播放
static void process_audio_request(const ai_audio_req_t *req)
{
    if(!wifi_manager_is_connected())
    {
        ESP_LOGW(TAG, "Wi-Fi not connected, aborting upload");
        if(s_on_tts_end) s_on_tts_end();
        return;
    }

    esp_http_client_config_t config = {
        .url = s_server_url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 15000,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if(!client)
    {
        ESP_LOGE(TAG, "Failed to init HTTP client");
        if(s_on_tts_end) s_on_tts_end();
        return;
    }

    esp_http_client_set_header(client, "Content-Type", "application/octet-stream");

    size_t totla_bytes = req->samples * sizeof(int16_t);
    esp_err_t err = esp_http_client_open(client, totla_bytes);
    if(err != ESP_OK)
    {
        ESP_LOGE(TAG, "HTTP open failed :%s", esp_err_to_name(err));
        goto cleanup;
    }

    //1.分块上传PSRAM中的16kHz PCM
    const uint8_t *tx_ptr = (const uint8_t *)req->pcm_data;
    size_t send_bytes = 0;
    while(send_bytes < totla_bytes)
    {
        size_t chunk = (totla_bytes - send_bytes > HTTP_TX_CHUNK_SIZE)
            ? HTTP_TX_CHUNK_SIZE : (totla_bytes - send_bytes);
        int wlen = esp_http_client_write(client, (const char *)(tx_ptr + send_bytes), chunk);
        if(wlen <= 0)
        {
            ESP_LOGE(TAG, "HTTP wirte error");
            goto cleanup;
        }
        send_bytes += wlen;
    }
    ESP_LOGI(TAG, "Uploaded %u bytes, waiting for AI reply...", (unsigned)send_bytes);
    
    //2.等待服务器返回响应头
    int content_length = esp_http_client_fetch_headers(client);
    int status_code = esp_http_client_get_status_code(client);
    if(status_code != 200)
    {
        ESP_LOGE(TAG, "Server returned HTTP %d (const_len=%d)", status_code, content_length);
        goto cleanup;
    }

    //3.边收边播
    uint8_t rx_buf[HTTP_RX_BUF_SIZE];
    uint8_t leftover_byte = 0;
    bool has_leftover = false;
    bool tts_started = false;

    while(1)
    {
        size_t offset = has_leftover ? 1 : 0;
        if(has_leftover)
        {
            rx_buf[0] = leftover_byte;
        }

        int read_len = esp_http_client_read(client, (char *)(rx_buf + offset), HTTP_RX_BUF_SIZE - offset);
        if(read_len < 0)
        {
            ESP_LOGE(TAG, "HTTP read error");
            break;
        }
        else if(read_len == 0)
        {
            break;
        }

        size_t valid_bytes = read_len + offset;
        if(valid_bytes & 1)
        {
             //收到奇数个字节，把最后一个字节暂存，留到下一包拼成完整的int16_t
             leftover_byte = rx_buf[valid_bytes - 1];
             has_leftover = true;
             valid_bytes -= 1;
        }
        else 
        {
            has_leftover = false;
        }

        if(valid_bytes > 0)
        {
            if(!tts_started)
            {
                tts_started = true;
                ESP_LOGI(TAG, "First TTS chunk received, start speaking");
                if(s_on_tts_start) s_on_tts_start();
            }
            size_t writen = 0;
            bsp_audio_write((const int16_t *)rx_buf, valid_bytes / sizeof(int16_t), &writen, 2000);
        }
    }


cleanup:
    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    if(s_on_tts_end)
    {
        s_on_tts_end();
    }
}

static void cloud_ai_task(void *arg)
{
    ai_audio_req_t req;
    while(1)
    {
        if(xQueueReceive(s_req_queue, &req, portMAX_DELAY) == pdTRUE)
        {
            process_audio_request(&req);
        }
    }
}

esp_err_t cloud_ai_init(const char *server_url,
                        cloud_ai_cb_t on_tts_start,
                        cloud_ai_cb_t on_tts_end)
{
    if(!server_url) return ESP_ERR_INVALID_ARG;

    strncpy(s_server_url, server_url, sizeof(s_server_url) - 1);
    s_on_tts_start = on_tts_start;
    s_on_tts_end = on_tts_end;

    //队列长度为1，防止连续误触发导致请求堆积
    s_req_queue = xQueueCreate(1, sizeof(ai_audio_req_t));
    if(!s_req_queue)
    {
        return ESP_ERR_NO_MEM;
    }

    //绑定到Core 0 堆栈给8kB供HTTP Client使用
    xTaskCreatePinnedToCore(cloud_ai_task, "cloud_ai_task", 8192, NULL, 5, NULL, 0);
    ESP_LOGI(TAG, "Cloud AI initialized, server: %s", s_server_url);
    return ESP_OK;
}

esp_err_t cloud_ai_send_audio(const int16_t *pcm_data, size_t samples)
{
    if(!s_req_queue || !pcm_data || samples == 0) return ESP_ERR_INVALID_ARG;

    ai_audio_req_t req = {
        .pcm_data = pcm_data,
        .samples = samples,
    };

    if(xQueueSend(s_req_queue, &req, 0) != pdTRUE)
    {
        ESP_LOGW(TAG, "Cloud AI is busy, droping new audio request");
        return ESP_ERR_TIMEOUT;
    }
    return ESP_OK;

}


