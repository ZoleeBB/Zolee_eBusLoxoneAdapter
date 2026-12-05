#pragma once
#include <cstddef>
#include <cstdint>
#define IRAM_ATTR
constexpr int ESP_OK=0, SPI2_HOST=1, SPI_DMA_CH_AUTO=3, SPICOMMON_BUSFLAG_MASTER=1,
              SPICOMMON_BUSFLAG_QUAD=2, MALLOC_CAP_DMA=1, MALLOC_CAP_INTERNAL=2;
using esp_lcd_panel_io_handle_t=void*;
struct esp_lcd_panel_io_event_data_t {};
struct spi_bus_config_t {
  int data0_io_num,data1_io_num,data2_io_num,data3_io_num,data4_io_num,data5_io_num,data6_io_num,data7_io_num;
  int sclk_io_num,flags,max_transfer_sz;
};
struct esp_lcd_panel_io_spi_config_t {
  int cs_gpio_num,dc_gpio_num,spi_mode,pclk_hz,trans_queue_depth,lcd_cmd_bits,lcd_param_bits;
  struct { bool quad_mode; } flags;
  bool (*on_color_trans_done)(void*,esp_lcd_panel_io_event_data_t*,void*);
  void* user_ctx;
};
uint32_t millis();
struct Console { void printf(const char*,...) {} };
extern Console Serial;
class Preferences {
 public:
  bool begin(const char*,bool);
  bool getBool(const char*,bool);
  uint8_t getUChar(const char*,uint8_t);
  size_t putUChar(const char*,uint8_t);
};
bool ledcAttach(uint8_t,uint32_t,uint8_t);
bool ledcWrite(uint8_t,uint32_t);
bool ledcDetach(uint8_t);
void* heap_caps_malloc(size_t,int);
void heap_caps_free(void*);
int spi_bus_initialize(int,const spi_bus_config_t*,int);
int spi_bus_free(int);
int esp_lcd_new_panel_io_spi(int,const esp_lcd_panel_io_spi_config_t*,void**);
int esp_lcd_panel_io_del(void*);
int esp_lcd_panel_io_rx_param(void*,int,void*,size_t);
int esp_lcd_panel_io_tx_param(void*,int,const void*,size_t);
int esp_lcd_panel_io_tx_color(void*,int,const void*,size_t);
