#include "display_io_stub.h"
#include "../firmware/display.h"
#include "../firmware/display_scene.h"
#include "../firmware/boiler.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
uint32_t clockMs, mask;
bool stored, failDma, failSave, noId, hasBus, hasIo, hasDma, alternate;
unsigned probes, transfers, formats;
bool boilerUp=false;
int flowTenths=400;
esp_lcd_panel_io_spi_config_t io;
std::vector<uint8_t> pendingCopy, init;
const uint8_t* pending=nullptr;
int x0,x1,y0,y1;
std::array<uint16_t,360*360> screen{};
void complete() {
  assert(pending && std::equal(pendingCopy.begin(),pendingCopy.end(),pending));
  size_t i=0;
  for (int y=y0;y<=y1;++y) for (int x=x0;x<=x1;++x) {
    screen[y*360+x]=(pending[i]<<8)|pending[i+1];i+=2;
  }
  assert(i==pendingCopy.size());pending=nullptr;
  io.on_color_trans_done(&io,nullptr,io.user_ctx);
}
void step(int ms,bool live,bool finishDma=true) {
  for (int n=0;n<ms;n+=2) {
    clockMs+=2;
    if (AdapterDisplay::running()) AdapterDisplay::tick(live);
    if (pending && finishDma) complete();
  }
}
void released() { assert(!hasBus && !hasIo && !hasDma && !AdapterDisplay::running() && !mask); }
}
Console Serial;
uint32_t millis() { return clockMs; }
bool Preferences::begin(const char*,bool) { return true; }
bool Preferences::getBool(const char*,bool) { return stored; }
size_t Preferences::putBool(const char*,bool value) { if (failSave) return 0; stored=value;return 1; }
void* heap_caps_malloc(size_t n,int flags) {
  assert(!hasDma && n==2880 && flags==(MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL));
  if (failDma) return nullptr;
  hasDma=true;return std::malloc(n);
}
void heap_caps_free(void* p) { assert(!pending); std::free(p);hasDma=false; }
int spi_bus_initialize(int host,const spi_bus_config_t* c,int dma) {
  assert(host==SPI2_HOST && dma==SPI_DMA_CH_AUTO && !hasBus && c->max_transfer_sz==2880);
  assert(c->data0_io_num==4 && c->data1_io_num==3 && c->data2_io_num==2 && c->data3_io_num==7 && c->sclk_io_num==5);
  hasBus=true;return 0;
}
int spi_bus_free(int) { assert(hasBus && !hasIo);hasBus=false;return 0; }
int esp_lcd_new_panel_io_spi(int,const esp_lcd_panel_io_spi_config_t* c,void** handle) {
  assert(hasBus && !hasIo && c->cs_gpio_num==6 && c->dc_gpio_num==-1 && c->flags.quad_mode);
  assert(c->lcd_cmd_bits==32 && c->lcd_param_bits==8 && c->trans_queue_depth==1);
  io=*c;*handle=&io;hasIo=true;return 0;
}
int esp_lcd_panel_io_del(void*) { assert(hasIo && !pending);hasIo=false;return 0; }
int esp_lcd_panel_io_rx_param(void*,int cmd,void* out,size_t n) {
  assert(cmd==0x0b000400 && n==4);++probes;
  const uint8_t answer[]={0,uint8_t(alternate?2:0x7f),0x7f,0x7f};
  if (noId) memset(out,0xff,n);else memcpy(out,answer,n);
  return 0;
}
int esp_lcd_panel_io_tx_param(void*,int cmd,const void* bytes,size_t length) {
  assert(!pending && (cmd&0xffff00ff)==0x02000000);
  const uint8_t reg=cmd>>8;const auto* p=static_cast<const uint8_t*>(bytes);
  if ((reg==0x2a || reg==0x2b) && length==4) {
    const int first=(p[0]<<8)|p[1],last=(p[2]<<8)|p[3];
    assert(first<=last && last<360);
    if (reg==0x2a) {x0=first;x1=last;} else {y0=first;y1=last;}
  } else {
    init.push_back(reg);
    if (reg==0x3a && length==1 && *p==0x55) ++formats;
  }
  return 0;
}
int esp_lcd_panel_io_tx_color(void*,int cmd,const void* bytes,size_t n) {
  assert(!pending && cmd==0x32002c00 && n==2u*(x1-x0+1)*(y1-y0+1) && y1-y0<4);
  pending=static_cast<const uint8_t*>(bytes);pendingCopy.assign(pending,pending+n);
  ++transfers;return 0;
}
namespace Boiler {
constexpr const char* names[]={"other","program","operating","flow","flow_target","return","outdoor",
  "dhw","dhw_set","pressure","flame","modulation","flue","pump","pump_speed","thermostat","burner_fault"};
size_t count() { return std::size(names); }
const Point& point(size_t index) { static Point p{};p.key=names[index];return p; }
bool responding() { return boilerUp; }
bool readLocal(size_t i,float& value) {
  assert(boilerUp && i<count() && (mask & (1u<<i)));
  if (i==1) value=3;
  else if (i==2) value=10;
  else if (i==3) value=float(flowTenths)/10;
  else return false;
  return true;
}
void setLocalReadMask(uint32_t wanted) { mask=wanted; }
}
int main() {
  using namespace AdapterDisplay;
  assert(!configured());begin();released();assert(probes==0);
  failSave=true;assert(!save(true) && !configured());failSave=false;
  assert(save(true) && configured());
  failDma=true;begin();released();assert(probes==0);failDma=false;
  noId=true;begin();step(300,true);released();assert(probes==1 && !transfers);noId=false;
  for (bool variant:{false,true}) {
    alternate=variant;init.clear();formats=0;transfers=0;
    assert(save(true));begin();step(200,true);assert(!mask && !transfers);
    step(1000,true);
    assert(mask==0x1fffe && formats==1 && init.size()==(alternate?187u:184u));
    assert(transfers==90 && !pending);
    std::array<uint16_t,360*360> reference;
    RoundPanel::Snapshot sample;sample.loxone=true;RoundPanel::Scene scene;
    RoundPanel::compose(sample,scene);RoundPanel::render(scene,{0,0,360,360},reference.data());
    assert(screen==reference);
    step(6500,true);assert(transfers==90);
    pause(true);assert(!mask);pause(false);assert(mask);
    step(5100,false);assert(transfers==92); // just 5 x 5 px in two strips
    // With no Miniserver, a new eBUS value must reach the physical transfer buffer.
    boilerUp=true;
    for (int measurement:{423,431}) {
      flowTenths=measurement;
      step(5400,false);
      sample.ebus=true;sample.loxone=false;sample.values[RoundPanel::Program]=3;
      sample.values[RoundPanel::Operating]=10;sample.values[RoundPanel::Flow]=measurement;
      RoundPanel::compose(sample,scene);
      RoundPanel::render(scene,{0,0,360,360},reference.data());
      assert(screen==reference);
    }
    boilerUp=false;
    assert(save(false));step(10,false);released();
    assert(init[init.size()-2]==0x28 && init.back()==0x10);
  }
  // Withheld DMA completion: the main loop keeps returning. A timed-out driver
  // stops polling, preserves its transfer buffer, then releases it on completion.
  assert(save(true));begin();step(800,false,false);assert(pending && mask);
  step(1200,false,false);assert(pending && !mask && running());
  complete();step(2,false);released();
}
