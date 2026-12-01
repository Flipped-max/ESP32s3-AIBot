#ifndef __UI_LVGL_H
#define __UI_LVGL_H

#include "esp_err.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"

//接收bsp_lcd传来的句柄，完成LVGL移植并加载界面
esp_err_t ui_lvgl_init(esp_lcd_panel_io_handle_t io_handle, esp_lcd_panel_handle_t panel_handle);
bool ui_lvgl_lock(uint32_t timeout_ms);
void ui_lvgl_unlock(void);

#endif


