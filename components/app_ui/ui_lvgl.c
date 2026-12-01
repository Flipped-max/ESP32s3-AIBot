#include "lvgl.h"
#include "esp_lvgl_port.h"
#include "esp_log.h"

#include "ui_lvgl.h"
#include "bsp_lcd.h"
#include "ui_eyes.h"

static const char *TAG = "UI_LVGL";

bool ui_lvgl_lock(uint32_t timeout_ms)
{
    return lvgl_port_lock(timeout_ms);
}

void ui_lvgl_unlock(void)
{
    lvgl_port_unlock();
}


esp_err_t ui_lvgl_init(esp_lcd_panel_io_handle_t io_handle, esp_lcd_panel_handle_t panel_handle)
{
    if(!io_handle || !panel_handle)
    {
        return ESP_ERR_INVALID_ARG;
    }

    //1.初始化LVGL Port(自动创建独立渲染任务，绑定到Core1)
    lvgl_port_cfg_t lvgl_config = ESP_LVGL_PORT_INIT_CONFIG();
    lvgl_config.task_affinity = 1;
    lvgl_config.task_priority = 3;
    lvgl_config.task_stack = 6144;
    ESP_ERROR_CHECK(lvgl_port_init(&lvgl_config));

    //2.将下层传来的LCD句柄注册为LVGL显示设备(双缓冲+DMA)
    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = io_handle,
        .panel_handle = panel_handle,
        .buffer_size = BSP_LCD_H_RES * BSP_LCD_DRAW_BUFF_HEIGHT,
        .double_buffer = true,
        .hres = BSP_LCD_H_RES,
        .vres = BSP_LCD_V_RES,
        .monochrome = false,
        .rotation = {
            .swap_xy = false,
            .mirror_x = false,
            .mirror_y = false,
        },
        .flags = {
            .buff_dma = true,
            
        },
    };
    lv_disp_t *disp = lvgl_port_add_disp(&disp_cfg);
    if(!disp)
    {
        ESP_LOGE(TAG, "Failed to add LVGL display");
        return ESP_FAIL;
    }

    //3.加锁创建机器人动态眼睛界面
    if(lvgl_port_lock(1000))
    {
        ui_eyes_init();
        lvgl_port_unlock();
    }

    ESP_LOGI(TAG, "LVGL initialized successfullu");
    return ESP_OK;
}




