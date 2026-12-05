#include "display.h"
#include "display_scene.h"
#include "boiler.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <new>
#ifdef ROUND_PANEL_HOST_TEST
#include "../tests/display_io_stub.h"
#else
#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_lcd_io_spi.h>
#include <esp_lcd_panel_io.h>
#endif

namespace AdapterDisplay {
namespace {
using namespace RoundPanel;
#include "display_init.inc"
constexpr int StripRows=4, StripBytes=Side*StripRows*2;
constexpr uint32_t Period=5000;
constexpr uint8_t BacklightPin=1, DefaultBrightness=100;
constexpr int command(uint8_t reg) { return 0x02000000 | (int(reg)<<8); }
constexpr int writePixels=0x32002c00, readId=0x0b000400;
constexpr const char* keys[FieldCount]={"program","operating","flow","flow_target","return","outdoor",
  "dhw","dhw_set","pressure","flame","modulation","flue","pump","pump_speed","thermostat","burner_fault"};
constexpr int scale[FieldCount]={1,1,10,10,10,10,10,10,100,1,1,10,1,1,1,1};
enum class Phase { Probe, Format, Init, Ready, Failed };
struct Context {
  Scene scenes[2];
  Changes dirty;
  esp_lcd_panel_io_handle_t io=nullptr;
  uint16_t* strip=nullptr;
  std::atomic<uint32_t> inFlight{0};
  uint32_t deadline=0, sampledAt=0, submittedAt=0, mask=0;
  bool ownsBus=false, sampled=false, subscribed=false, paused=false, sleepRequested=false;
  bool pwmAttached=false, active=true, panelOn=true, frameVisible=false;
  Phase phase=Phase::Probe;
  uint8_t front=0, area=0, indices[FieldCount]{};
  int row=0;
  const uint8_t* commands=nullptr;
  const uint8_t* end=nullptr;
};
static_assert(sizeof(Context)+StripBytes<=8192, "LCD working buffers exceed 8 KiB");
Context* ctx=nullptr;
bool readSetting=false,enabled=false;
uint8_t brightnessPercent=DefaultBrightness;
const char* message="Kikapcsolva";

void subscribe(bool on) {
  if (ctx->subscribed==on) return;
  Boiler::setLocalReadMask(on?ctx->mask:0);
  ctx->subscribed=on;
}
void detachBacklight() {
  if (!ctx->pwmAttached) return;
  ledcWrite(BacklightPin,0);
  ledcDetach(BacklightPin);
  ctx->pwmAttached=false;
}
void release() {
  detachBacklight();
  if (ctx->io) esp_lcd_panel_io_del(ctx->io);
  if (ctx->ownsBus) spi_bus_free(SPI2_HOST);
  heap_caps_free(ctx->strip);
  delete ctx;
  ctx=nullptr;
}
void fail(const char* reason) {
  message=reason;
  Serial.printf("LCD: %s\n",reason);
  subscribe(false);
  detachBacklight();
  ctx->phase=Phase::Failed;
  // Never free a DMA buffer still owned by the SPI peripheral.
  if (!ctx->inFlight.load()) release();
}
void backlight(uint8_t percent) {
  const uint32_t duty=(percent*255u+50)/100;
  if (!ledcWrite(BacklightPin,duty)) fail("A kijelző háttérvilágítása nem vezérelhető.");
}
bool IRAM_ATTR complete(esp_lcd_panel_io_handle_t,esp_lcd_panel_io_event_data_t*,void* user) {
  static_cast<Context*>(user)->inFlight.store(0,std::memory_order_release);
  return false;
}
bool write(uint8_t cmd,const void* bytes=nullptr,size_t length=0) {
  return esp_lcd_panel_io_tx_param(ctx->io,command(cmd),bytes,length)==ESP_OK;
}
void initialize(uint32_t now) {
  if (int32_t(now-ctx->deadline)<0) return;
  if (ctx->phase==Phase::Probe) {
    // At 3 MHz both documented GH panel versions return 00 xx 7f 7f.
    uint8_t id[4]{};
    if (esp_lcd_panel_io_rx_param(ctx->io,readId,id,sizeof(id))!=ESP_OK ||
        id[0]!=0 || (id[1]!=0x7f && id[1]!=0x02) || id[2]!=0x7f || id[3]!=0x7f) {
      Serial.printf("LCD ID: %02x %02x %02x %02x\n",id[0],id[1],id[2],id[3]);
      return fail("Nincs azonosított Waveshare 35079. Ellenőrizd a tápot és a bekötést.");
    }
    const bool alternate=id[1]==2;
    ctx->commands=alternate?alternateCommands:standardCommands;
    ctx->end=ctx->commands+(alternate?sizeof(alternateCommands):sizeof(standardCommands));
    if (!write(0x01)) return fail("A kijelző alaphelyzetbe állítása sikertelen.");
    ctx->phase=Phase::Format;ctx->deadline=now+120;
    return;
  }
  if (ctx->phase==Phase::Format) {
    const uint8_t rgb=0, rgb565=0x55;
    if (!write(0x36,&rgb,1) || !write(0x3a,&rgb565,1)) return fail("A kijelző színformátuma nem állítható be.");
    ctx->phase=Phase::Init;
  }
  // Bound controller setup work as well as pixel transfers in each Arduino loop.
  for (int n=0;n<4 && ctx->commands<ctx->end;++n) {
    const uint8_t* p=ctx->commands;
    if (!write(p[0],p+3,p[1])) return fail("A kijelző inicializálása sikertelen.");
    ctx->commands+=3+p[1];
    if (p[2]) { ctx->deadline=now+p[2]; return; }
  }
  if (ctx->commands==ctx->end) {
    ctx->phase=Phase::Ready;
    subscribe(ctx->active && !ctx->paused);
    message="Waveshare 35079 üzemkész";
  }
}
bool window(uint8_t reg,int start,int length) {
  const int end=start+length-1;
  const uint8_t bytes[]={uint8_t(start>>8),uint8_t(start),uint8_t(end>>8),uint8_t(end)};
  return write(reg,bytes,sizeof(bytes));
}
void snapshot(bool loxone,uint32_t now) {
  Snapshot values;
  values.ebus=Boiler::responding(); values.loxone=loxone;
  if (values.ebus) for (int i=0;i<FieldCount;++i) {
    float measured;
    if (Boiler::readLocal(ctx->indices[i],measured) && std::isfinite(measured))
      values.values[i]=std::lround(measured*scale[i]);
  }
  const int next=ctx->front^1;
  compose(values,ctx->scenes[next]);
  changes(ctx->sampled?&ctx->scenes[ctx->front]:nullptr,ctx->scenes[next],ctx->dirty);
  ctx->front=next;ctx->sampled=true;ctx->sampledAt=now;ctx->area=0;ctx->row=0;
}
} // namespace

bool configured() {
  if (!readSetting) {
    Preferences prefs;
    if (prefs.begin("round-lcd",true)) {
      // One byte commits the hardware setting and brightness together.
      const uint8_t stored=prefs.getUChar("config",0xff);
      if ((stored&0x7f)<=100) {
        enabled=(stored&0x80)!=0;
        brightnessPercent=stored&0x7f;
      } else {
        enabled=prefs.getBool("enabled",false); // previous firmware
      }
    }
    readSetting=true;
  }
  return enabled;
}
uint8_t brightness() { configured();return brightnessPercent; }
bool save(bool value,uint8_t percent) {
  if (percent>100) return false;
  if (configured()==value && percent==brightnessPercent) return true;
  Preferences prefs;
  const uint8_t packed=(value?0x80:0)|percent;
  if (!prefs.begin("round-lcd",false) || prefs.putUChar("config",packed)!=1) return false;
  enabled=value;brightnessPercent=percent;
  if (!ctx || ctx->phase==Phase::Failed) return true;
  if (!value) {
    subscribe(false);
    ctx->sleepRequested=true;
    backlight(0);
  } else if (ctx->active && ctx->frameVisible && !ctx->sleepRequested) {
    backlight(percent);
  }
  return true;
}
bool running() { return ctx!=nullptr; }
bool active() { return ctx && ctx->phase==Phase::Ready && ctx->active && !ctx->sleepRequested; }
const char* status() {
  if (ctx && ctx->phase==Phase::Ready && !ctx->active && !ctx->sleepRequested)
    return "Szünetel · a Loxone kijelzőjele inaktív";
  return message;
}
void begin() {
  if (!configured() || ctx) return;
  ctx=new(std::nothrow) Context;
  if (!ctx) { message="Nincs elég szabad memória a kijelzőhöz.";return; }
  if (!ledcAttach(BacklightPin,5000,8)) return fail("A kijelző háttérvilágításának PWM-je nem indítható.");
  ctx->pwmAttached=true;
  if (!ledcWrite(BacklightPin,0)) return fail("A kijelző háttérvilágítása nem állítható alaphelyzetbe.");
  for (int field=0;field<FieldCount;++field) {
    size_t i=0;
    while (i<Boiler::count() && strcmp(keys[field],Boiler::point(i).key)!=0) ++i;
    if (i>=Boiler::count() || i>=32) return fail("Hiányos kazánprofil a kijelzőhöz.");
    ctx->indices[field]=i;ctx->mask|=uint32_t(1)<<i;
  }
  ctx->strip=static_cast<uint16_t*>(heap_caps_malloc(StripBytes,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA));
  if (!ctx->strip) return fail("Nincs elegendő DMA-memória a kijelzőhöz.");
  spi_bus_config_t bus{};
  bus.data0_io_num=4;bus.data1_io_num=3;bus.data2_io_num=2;bus.data3_io_num=7;
  bus.sclk_io_num=5;
  bus.data4_io_num=bus.data5_io_num=bus.data6_io_num=bus.data7_io_num=-1;
  bus.flags=SPICOMMON_BUSFLAG_MASTER|SPICOMMON_BUSFLAG_QUAD;
  bus.max_transfer_sz=StripBytes;
  if (spi_bus_initialize(SPI2_HOST,&bus,SPI_DMA_CH_AUTO)!=ESP_OK) return fail("A kijelző QSPI-busza nem indítható.");
  ctx->ownsBus=true;
  esp_lcd_panel_io_spi_config_t io{};
  io.cs_gpio_num=6;io.dc_gpio_num=-1;io.spi_mode=0;io.pclk_hz=3000000;
  io.trans_queue_depth=1;io.lcd_cmd_bits=32;io.lcd_param_bits=8;io.flags.quad_mode=true;
  io.on_color_trans_done=complete;io.user_ctx=ctx;
  if (esp_lcd_new_panel_io_spi(SPI2_HOST,&io,&ctx->io)!=ESP_OK) return fail("A kijelző QSPI-csatolása sikertelen.");
  ctx->deadline=millis()+150;
  message="Kijelző azonosítása és indítása";
}
void setActive(bool on) {
  if (!ctx || ctx->phase==Phase::Failed || ctx->sleepRequested || ctx->active==on) return;
  ctx->active=on;
  // An outstanding stripe still owns its buffer. Discard the unfinished frame
  // and start a fresh snapshot after wake, even if off/on arrived during DMA.
  ctx->sampled=false;ctx->area=ctx->dirty.count;ctx->row=0;
  ctx->frameVisible=false;
  if (ctx->phase==Phase::Ready) subscribe(on && !ctx->paused);
  if (!on) backlight(0);
}
void pause(bool suspended) {
  if (ctx->paused==suspended) return;
  ctx->paused=suspended;
  if (ctx->phase==Phase::Ready) subscribe(!suspended && ctx->active && !ctx->sleepRequested);
}
void tick(bool loxoneLive) {
  const uint32_t now=millis();
  if (ctx->phase==Phase::Failed) {
    if (!ctx->inFlight.load(std::memory_order_acquire)) release();
    return;
  }
  if (ctx->inFlight.load(std::memory_order_acquire)) {
    if (now-ctx->submittedAt>1000) fail("A kijelző adatátvitele időtúllépés miatt leállt.");
    return;
  }
  if (ctx->sleepRequested) {
    // Clear the last live presentation before the scheduled settings reboot.
    if (ctx->phase==Phase::Ready) { write(0x28); write(0x10); }
    message="Kikapcsolva";
    release();
    return;
  }
  if (ctx->phase!=Phase::Ready) return initialize(now);
  if (ctx->active!=ctx->panelOn) {
    if (!write(ctx->active?0x29:0x28)) return fail("A kijelző üzemállapota nem állítható.");
    ctx->panelOn=ctx->active;
  }
  if (!ctx->active || ctx->paused) return;
  if (ctx->area==ctx->dirty.count) {
    if (ctx->sampled && !ctx->frameVisible) {
      // The final stripe of the fresh frame has completed.
      ctx->frameVisible=true;
      backlight(brightnessPercent);
      return;
    }
    if (ctx->sampled && now-ctx->sampledAt<Period) return;
    snapshot(loxoneLive,now);
    if (!ctx->dirty.count) return;
  }
  Rect clip=ctx->dirty.areas[ctx->area];
  const int remaining=clip.h-ctx->row;
  clip.y+=ctx->row;clip.h=std::min<int>(StripRows,remaining);
  render(ctx->scenes[ctx->front],clip,ctx->strip);
  const int pixels=clip.w*clip.h;
  for (int i=0;i<pixels;++i) ctx->strip[i]=__builtin_bswap16(ctx->strip[i]);
  if (!window(0x2a,clip.x,clip.w) || !window(0x2b,clip.y,clip.h)) return fail("A kijelző írási ablaka nem állítható.");
  ctx->inFlight.store(1,std::memory_order_release);ctx->submittedAt=now;
  if (esp_lcd_panel_io_tx_color(ctx->io,writePixels,ctx->strip,pixels*2)!=ESP_OK) {
    ctx->inFlight.store(0);return fail("A kijelző képadatátvitele sikertelen.");
  }
  ctx->row+=clip.h;
  if (clip.h==remaining) { ++ctx->area;ctx->row=0; }
}
} // namespace AdapterDisplay
