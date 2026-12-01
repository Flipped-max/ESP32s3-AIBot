#ifndef __BSP_LCD_H
#define __BSP_LCD_H

#include "esp_err.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "driver/gpio.h"

/*=================LCD基本设置========================*/
#define BSP_LCD_SPI_HOST SPI2_HOST
#define BSP_LCD_SPI_CLK_PIN GPIO_NUM_12
#define BSP_LCD_SPI_MOSI_PIN GPIO_NUM_11
#define BSP_LCD_SPI_MISO_PIN -1
#define BSP_LCD_CS_PIN GPIO_NUM_10
#define BSP_LCD_DC_PIN GPIO_NUM_9
#define BSP_LCD_RST_PIN -1
#define BSP_LCD_BLK_PIN -1

#define BSP_LCD_PIXEL_CLK 40*1000*1000
#define BSP_LCD_V_RES (296)
#define BSP_LCD_H_RES (240)
#define BSP_LCD_DRAW_BUFF_HEIGHT (40) //LVGL分块刷新高度
#define BSP_LCD_MAX_TRANSFER_SZ ((size_t)BSP_LCD_H_RES * BSP_LCD_DRAW_BUFF_HEIGHT * sizeof(uint16_t))

esp_err_t bsp_lcd_init(esp_lcd_panel_io_handle_t *ret_io, esp_lcd_panel_handle_t *ret_panel);

#endif


