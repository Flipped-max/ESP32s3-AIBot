#include "esp_log.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"

#include "bsp_lcd.h"

static const char *TAG = "BSP_LCD";
bool lcd_spi_bus_has_initialized = false;

static esp_err_t bsp_lcd_spi_init(size_t max_transfer_sz)
{
    if(lcd_spi_bus_has_initialized == true)
    {
        ESP_LOGI(TAG, "LCD_SPI has initialized");
        return ESP_OK;
    }

    spi_bus_config_t spi_config = {
        .sclk_io_num = BSP_LCD_SPI_CLK_PIN,
        .mosi_io_num = BSP_LCD_SPI_MOSI_PIN,
        .miso_io_num = BSP_LCD_SPI_MISO_PIN,
        .quadhd_io_num = -1,
        .quadwp_io_num = -1,
        .max_transfer_sz = max_transfer_sz,
    };

    esp_err_t ret = spi_bus_initialize(BSP_LCD_SPI_HOST, &spi_config, SPI_DMA_CH_AUTO);

    if(ret != ESP_OK)
    {
        ESP_LOGE(TAG, "LCD_SPI initialized failed");
        return ret;
    }

    ESP_LOGI(TAG, "LCD_SPI initialized successfully");
    lcd_spi_bus_has_initialized = true;

    return ret;
}

esp_err_t bsp_lcd_init(esp_lcd_panel_io_handle_t * ret_io, esp_lcd_panel_handle_t * ret_panel)
{
    //初始化SPI总线
    ESP_ERROR_CHECK(bsp_lcd_spi_init(BSP_LCD_MAX_TRANSFER_SZ));

    ESP_LOGW(TAG, "初始化IO句柄");
    esp_lcd_panel_io_handle_t io_handle = NULL;
    esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = BSP_LCD_CS_PIN,
        .dc_gpio_num = BSP_LCD_DC_PIN,
        .pclk_hz = BSP_LCD_PIXEL_CLK,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .spi_mode = 0,
        .trans_queue_depth = 10,
    };
    //将LCD挂载到SPI总线上
    esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)BSP_LCD_SPI_HOST,
                             &io_config,
                             &io_handle);

    ESP_LOGW(TAG, "安装ST7789面板驱动");
    esp_lcd_panel_handle_t panel_handle = NULL;
    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = BSP_LCD_RST_PIN,
        .rgb_ele_order = COLOR_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };

    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(io_handle, &panel_config, &panel_handle));

    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_handle));

    vTaskDelay(pdMS_TO_TICKS(120));

    ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle));

    //设置偏移度
    //esp_lcd_panel_set_gap()
    //开启反色
    esp_lcd_panel_invert_color(panel_handle, true);
    //打开显示
    esp_lcd_panel_disp_on_off(panel_handle, true);

    //将句柄给到上层ui层
    if(ret_io) *ret_io = io_handle;
    if(ret_panel) *ret_panel = panel_handle;

    return ESP_OK;
}