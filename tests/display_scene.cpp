#include "../firmware/display_scene.h"
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <vector>

using namespace RoundPanel;
namespace {
struct Fixture { bool ebus,loxone; std::array<int,FieldCount> values; uint32_t hash; };
// Hashes of the six approved native PNGs in assets/display, converted to RGB565.
constexpr Fixture fixtures[]={
  {true, true, {3, 10, 486, 520, 402, 42, 478, 500, 146, 1, 42, 546, 1, 58, 1, 0}, 0x39c2c89au}, // 01-futes
  {true, true, {3, 7, 648, 700, 552, 42, 436, 550, 151, 1, 76, 682, 1, 82, 1, 0}, 0x09ea364fu}, // 02-hmv-keszites
  {true, false, {5, 13, 273, Missing, 254, 246, 501, 500, 138, 0, 0, 284, 0, 0, 0, 0}, 0x0b09e1a4u}, // 03-szunyokalo-kazan
  {true, true, {1, 13, 243, Missing, 239, 121, 426, 500, 134, 0, 0, 248, 0, 0, 0, 0}, 0x19f86352u}, // 04-kikapcsolva
  {true, true, {3, 13, 314, 520, 287, 42, 478, 500, 146, 0, 0, 324, 0, 0, 1, 0}, 0xa1260d0bu}, // 05-hoigeny-erkezett
  {false, true, {Missing, Missing, Missing, Missing, Missing, Missing, Missing, Missing, Missing, Missing, Missing, Missing, Missing, Missing, Missing, Missing}, 0xb14e70d7u}, // 06-ebus-megszakadt
};
using Image=std::vector<uint16_t>;
uint32_t hash(const Image& pixels) {
  uint32_t h=2166136261U;
  for (auto p:pixels) h=(h^p)*16777619U;
  return h;
}
Image whole(const Scene& scene) {
  Image pixels(Side*Side);
  render(scene,{0,0,Side,Side},pixels.data());
  return pixels;
}
void apply(const Scene& scene,const Changes& dirty,Image& image) {
  uint16_t pixels[Side*4];
  for (unsigned i=0;i<dirty.count;++i) {
    auto rect=dirty.areas[i];
    assert(rect.x>=0 && rect.y>=0 && rect.w>0 && rect.h>0 && rect.x+rect.w<=Side && rect.y+rect.h<=Side);
    for (int line=0;line<rect.h;line+=4) {
      Rect strip{rect.x,int16_t(rect.y+line),rect.w,int16_t(std::min(4,rect.h-line))};
      render(scene,strip,pixels);
      for (int row=0;row<strip.h;++row)
        std::copy_n(pixels+row*strip.w,strip.w,image.begin()+(strip.y+row)*Side+strip.x);
    }
  }
}
Snapshot sample(const Fixture& f) {
  Snapshot v; v.ebus=f.ebus;v.loxone=f.loxone;v.values=f.values;return v;
}
}
int main() {
  Scene previous{},next{};
  Snapshot v;
  Changes dirty;
  Image image(Side*Side,0xbeef);
  bool first=true;
  for (const auto& fixture:fixtures) {
    v=sample(fixture);
    compose(v,next);
    changes(first?nullptr:&previous,next,dirty);
    apply(next,dirty,image);
    assert(image==whole(next));
    assert(hash(image)==fixture.hash);
    previous=next;first=false;
    changes(&previous,next,dirty);assert(!dirty.count);
  }
  // With the boiler offline, stale cached readings cannot paint live data.
  v.values=fixtures[0].values;compose(v,next);changes(&previous,next,dirty);assert(!dirty.count);
  // Only the independent 5 x 5 Loxone status dot changes.
  v.loxone=!v.loxone;compose(v,next);changes(&previous,next,dirty);
  assert(dirty.count==1 && dirty.areas[0].w==5 && dirty.areas[0].h==5);
  apply(next,dirty,image);assert(image==whole(next));
  v=sample(fixtures[0]);compose(v,previous);image=whole(previous);
  // Missing, very wide, negative and recovered numbers, changes of focus, burner fault,
  // isolated segment changes and the alternate powered-off icon must erase old pixels.
  for (int field=0;field<FieldCount;++field) {
    for (int value:{Missing,-32767,32767,0,1,7,10,13,99,100}) {
      v.values[field]=value;compose(v,next);changes(&previous,next,dirty);
      apply(next,dirty,image);assert(image==whole(next));previous=next;
    }
  }
  v=sample(fixtures[3]);compose(v,previous);
  v.values[Thermostat]=1;compose(v,next);changes(&previous,next,dirty);
  assert(next.theme==Theme::Off && next.tile!=previous.tile && dirty.count==2);
  v=sample(fixtures[2]);v.values[Thermostat]=Missing;compose(v,next);assert(next.theme==Theme::Pending);
}
