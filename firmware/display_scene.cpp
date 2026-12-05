#include "display_scene.h"
#include <algorithm>
#include <cstdio>
#include <iterator>

namespace RoundPanel {
namespace {
#include "display_art.inc"
extern "C" {
extern const uint8_t lcdBackground[], lcdTileRle[], lcdMasks[];
extern const uint32_t lcdBgRows[];
extern const uint16_t lcdBgPal[], lcdTileRows[], lcdTilePal[];
}
constexpr Rect tileBox{36,86,108,102};
enum Group : uint8_t { Header, Title, FocusName, FocusValue, FocusGoal, ReturnCell, PairCell,
                       PressureCell, OutdoorCell, BurnerCell, PumpCell, FlueCell, E1Cell, Footer, Miniserver, Groups };
constexpr int widths[Groups]={166,244,165,168,166,92,98,87,89,94,98,122,98,156,72};
static_assert(50+Groups+1<=sizeof(Changes::areas)/sizeof(Rect));
int roundEven(int n,int d) {
  if (n<0) return -roundEven(-n,d);
  const int q=n/d, r=n%d;
  return q+(r>d-r || (r==d-r && (q&1)));
}

// Text masks have a baseline and an advance. A row is centered as a whole;
// extreme sensor values can contract horizontally to stay inside their cell.
class Row {
  struct Part { int x; int8_t y; uint8_t id; Shade ink; };
  Scene& scene;
  Part parts[28];
  int length=0, pen=0;
 public:
  explicit Row(Scene& s):scene(s){}
  void gap(int px) { pen+=px*1000; }
  void icon(uint8_t id,Shade ink,int top) {
    if (length==int(std::size(parts))) return;
    parts[length++]={pen,static_cast<int8_t>(top),id,ink};
    gap(metrics[id].width);
  }
  void text(uint8_t id,Shade ink) {
    const auto& m=metrics[id];
    if (length==int(std::size(parts))) return;
    parts[length++]={pen+1000*m.left,m.top,id,ink};
    pen+=m.advance;
  }
  void number(int raw,int decimals,uint8_t digits,Shade ink,bool plus=false) {
    if (raw==Missing) { text(digits+13,ink); return; }
    if (raw<0 || (plus && raw>0)) text(digits+(raw<0?12:11),ink);
    const int value=raw<0?-raw:raw;
    const int div=decimals==2?100:decimals==1?10:1;
    char chars[12];
    snprintf(chars,sizeof(chars),"%d",value/div);
    for (const char* c=chars;*c;++c) text(digits+(*c-'0'),ink);
    if (!decimals) return;
    text(digits+10,ink);
    if (decimals==2) text(digits+value/10%10,ink);
    text(digits+value%10,ink);
  }
  void finish(Group group,int cx,int baseline) {
    const int maxWidth=widths[group]*1000;
    const int scale=pen<=maxWidth?1000:maxWidth*1000/pen;
    const int start=roundEven(2*cx*1000-roundEven(pen*scale,1000),2000);
    for (int i=0;i<length && scene.count<std::size(scene.stamps);++i) {
      const auto& p=parts[i]; const auto& m=metrics[p.id];
      auto& op=scene.stamps[scene.count++];
      op.x=roundEven(start*1000+roundEven(p.x*scale,1000),1000);
      op.y=baseline+p.y;
      op.color=inks[static_cast<unsigned>(scene.theme)][p.ink];
      op.mask=p.id; op.width=std::max(1,roundEven(m.width*scale,1000)); op.group=group;
    }
    length=pen=0;
  }
};
Theme select(const Snapshot& data) {
  const auto& v=data.values;
  if (!data.ebus) return Theme::Offline;
  if (v[Operating]==7) return Theme::Water;
  if (v[Operating]==10) return Theme::Heating;
  if (v[Operating]==13) {
    if (v[Program]==1) return Theme::Off;
    if (v[Thermostat]==0) return Theme::Idle;
  }
  return Theme::Pending;
}
void temperature(Row& row,int value,uint8_t digits,bool plus=false) {
  row.number(value,1,digits,White,plus);
  if (value!=Missing) { row.gap(2); row.text(UnitC,Muted); }
}
void goal(Row& row,int raw,bool trim,Shade ink) {
  if (raw!=Missing && trim && raw%10==0) row.number(raw/10,0,TargetDigits,ink);
  else row.number(raw,1,TargetDigits,ink);
}
void machine(Row& row,bool burner,int state,int percent,bool fault,int cx,Group group) {
  if (fault) { row.icon(IconAlert15,Red,-12); row.gap(3); row.text(BurnerFault,Red); }
  else {
    row.icon(burner?IconFlame14:IconPump14,state==1?Accent:Dim,-12); row.gap(3);
    const uint8_t label=burner?(state==1?FlameOn:state==0?FlameOff:FlameUnknown)
                              :(state==1?PumpOn:state==0?PumpOff:PumpUnknown);
    row.text(label,state==1?Text:Muted);
  }
  row.finish(group,cx,253);
  row.number(percent,0,SecondaryDigits,burner && state==1?Soft:White);
  if (percent!=Missing) { row.gap(3); row.text(Percent,Muted); }
  row.finish(group,cx,276);
}
Rect bounds(const Stamp& s) { return {s.x,s.y,s.width,metrics[s.mask].height}; }
Rect unite(Rect a,Rect b) {
  if (!a.w) return b;
  if (!b.w) return a;
  const int x=std::min(a.x,b.x), y=std::min(a.y,b.y);
  return {int16_t(x),int16_t(y),int16_t(std::max(a.x+a.w,b.x+b.w)-x),int16_t(std::max(a.y+a.h,b.y+b.h)-y)};
}
bool same(const Stamp& a,const Stamp& b) {
  return a.x==b.x && a.y==b.y && a.mask==b.mask && a.width==b.width && a.color==b.color;
}
Stamp segment(unsigned i,unsigned live) {
  const auto& g=gauge[i]; uint8_t id=GaugeStart+i;
  return {g.x,g.y,i<live?g.on:g.track,id,metrics[id].width,0};
}
// Decode only the requested interval. Each row has an independent RLE offset.
void indexed(const uint8_t* src,const uint16_t* palette,int skip,int count,uint16_t* dest) {
  while (count>0) {
    const unsigned tag=*src++;
    const bool run=tag>=128;
    const int size=run?int(tag)-127:int(tag)+1;
    const int first=std::min(skip,size), copy=std::min(count,size-first);
    if (run) std::fill_n(dest,copy,palette[*src]);
    else for (int i=0;i<copy;++i) dest[i]=palette[src[first+i]];
    dest+=copy; count-=copy; skip-=first; src+=run?1:size;
  }
}
uint16_t blend(uint16_t bg,uint16_t fg,int alpha) {
  const int inv=15-alpha;
  const int r=((bg>>11)*inv+(fg>>11)*alpha+7)/15;
  const int g=(((bg>>5)&63)*inv+((fg>>5)&63)*alpha+7)/15;
  const int b=((bg&31)*inv+(fg&31)*alpha+7)/15;
  return uint16_t((r<<11)|(g<<5)|b);
}
void paint(const Stamp& s,Rect box,uint16_t* pixels) {
  const auto& m=metrics[s.mask];
  const int left=std::max<int>(s.x,box.x), right=std::min(s.x+s.width,box.x+box.w);
  if (left>=right) return;
  const int bottom=std::min(s.y+m.height,box.y+box.h);
  for (int y=std::max<int>(s.y,box.y);y<bottom;++y) {
    const uint8_t* row=lcdMasks+m.offset+(y-s.y)*((m.width+1)/2);
    auto* out=pixels+(y-box.y)*box.w+(left-box.x);
    for (int x=left;x<right;++x,++out) {
      int sx=x-s.x;
      if (s.width!=m.width) sx=sx*m.width/s.width;
      const uint8_t packed=row[sx/2], alpha=sx%2?packed&15:packed>>4;
      if (alpha==15) *out=s.color;
      else if (alpha) *out=blend(*out,s.color,alpha);
    }
  }
}
} // namespace

void compose(const Snapshot& data,Scene& scene) {
  scene.count=0; scene.theme=select(data);
  const auto theme=scene.theme;
  const auto get=[&](Field f){return data.ebus?data.values[f]:Missing;};
  constexpr uint8_t icons[]={IconHeating24,IconBath24,IconSleep24,IconStandby24,IconPending24,IconBroken24};
  constexpr uint8_t titles[]={HeatingTitle,WaterTitle,WaitTitle,OffTitle,WaitTitle,WaitTitle};
  const auto index=static_cast<uint8_t>(theme);
  scene.tile=theme==Theme::Off && get(Thermostat)!=0?6:index;
  const int modulation=get(Modulation);
  scene.segments=modulation>=0 && modulation<=100?(modulation+1)/2:0;
  Row row(scene);
  row.text(Wolf,Muted); row.gap(9); row.icon(Dot,data.ebus?Green:Red,-7); row.gap(4); row.text(Ebus,Text);
  row.finish(Header,180,44);
  row.icon(icons[index],Accent,-22); row.gap(8); row.text(titles[index],Ink);
  row.finish(Title,180,76);
  const bool water=theme==Theme::Water || ((theme==Theme::Idle || theme==Theme::Pending) && get(Program)==5);
  row.text(!data.ebus?BoilerData:water?TankLabel:FlowLabel,Soft); row.finish(FocusName,225,108);
  const int primary=get(water?Tank:Flow);
  row.number(primary,1,HeroDigits,White);
  if (primary!=Missing) { row.gap(5); row.text(HeroC,Soft); }
  row.finish(FocusValue,225,160);
  if (!data.ebus) row.text(AwaitData,Muted);
  else if (theme==Theme::Off) { row.icon(IconStandby15,Muted,-12); row.gap(4); row.text(StandbyMeasure,Muted); }
  else {
    const int target=get(water?TankSet:FlowTarget);
    row.icon(IconTarget14,Accent,-12); row.gap(4); row.text(TargetLabel,Muted); row.gap(5);
    goal(row,target,water,Soft);
    if (target!=Missing) { row.gap(2); row.text(UnitC,Soft); }
  }
  row.finish(FocusGoal,225,181);
  row.text(ReturnLabel,Muted); row.finish(ReturnCell,82,208);
  temperature(row,get(ReturnTemp),MetricDigits); row.finish(ReturnCell,82,232);
  row.text(water?FlowPair:TankPair,Muted); row.finish(PairCell,180,208);
  const int other=get(water?Flow:Tank), otherGoal=get(water?FlowTarget:TankSet);
  row.number(other,1,SecondaryDigits,White);
  if (other!=Missing) row.text(Degree,Muted);
  if (other!=Missing || otherGoal!=Missing) {
    row.gap(2); row.text(Slash,Dim); row.gap(2); goal(row,otherGoal,true,Muted);
    if (otherGoal!=Missing) row.text(Degree,Dim);
  }
  row.finish(PairCell,180,231);
  row.text(PressureLabel,Muted); row.finish(PressureCell,276,208);
  row.number(get(Pressure),2,MetricDigits,Aqua);
  if (get(Pressure)!=Missing) { row.gap(3); row.text(Bar,Muted); } row.finish(PressureCell,276,232);
  row.text(OutdoorLabel,Muted); row.finish(OutdoorCell,82,253);
  temperature(row,get(Outdoor),SecondaryDigits,true); row.finish(OutdoorCell,82,276);
  machine(row,true,get(Flame),modulation>=0 && modulation<=100?modulation:Missing,get(Fault)==1,180,BurnerCell);
  const int speed=get(PumpSpeed);
  machine(row,false,get(Pump),speed>=0 && speed<=100?speed:Missing,false,276,PumpCell);
  row.icon(IconFlue14,Dim,-12); row.gap(4); row.text(FlueLabel,Muted); row.gap(3);
  row.number(get(Flue),1,AuxDigits,Text); if (get(Flue)!=Missing) row.text(SmallDegree,Muted);
  row.finish(FlueCell,128,300);
  const int e1=get(Thermostat);
  row.icon(e1==0?IconE1Open18:e1==1?IconE1Closed18:IconUnknown18,e1==1?Live:Dim,-15); row.gap(5);
  row.text(e1==0?E1Inactive:e1==1?E1Active:E1Unknown,Text); row.finish(E1Cell,230,300);
  row.text(Project,Soft); row.finish(Footer,180,321);
  row.icon(Dot,data.loxone?Green:Red,-7); row.gap(4); row.text(Loxone,Text); row.finish(Miniserver,180,336);
}

void changes(const Scene* previous,const Scene& scene,Changes& out) {
  out.count=0;
  if (!previous || previous->theme!=scene.theme) {
    out.areas[out.count++]={0,0,Side,Side}; return;
  }
  if (previous->tile!=scene.tile) out.areas[out.count++]=tileBox;
  for (int i=std::min(previous->segments,scene.segments);i<std::max(previous->segments,scene.segments);++i)
    out.areas[out.count++]=bounds(segment(i,scene.segments));
  int p=0,q=0;
  for (int field=0;field<Groups;++field) {
    const int startP=p,startQ=q;
    while (p<previous->count && previous->stamps[p].group==field) ++p;
    while (q<scene.count && scene.stamps[q].group==field) ++q;
    Rect changed{};
    if (p-startP==q-startQ) {
      for (int i=0;i<p-startP;++i) {
        const auto& before=previous->stamps[startP+i]; const auto& after=scene.stamps[startQ+i];
        if (!same(before,after)) changed=unite(changed,unite(bounds(before),bounds(after)));
      }
    } else {
      for (int i=startP;i<p;++i) changed=unite(changed,bounds(previous->stamps[i]));
      for (int i=startQ;i<q;++i) changed=unite(changed,bounds(scene.stamps[i]));
    }
    if (changed.w) out.areas[out.count++]=changed;
  }
}
void render(const Scene& scene,Rect clip,uint16_t* pixels) {
  const auto* palette=lcdBgPal+256*unsigned(scene.theme);
  const auto& tile=tiles[scene.tile];
  for (int y=clip.y;y<clip.y+clip.h;++y) {
    auto* row=pixels+(y-clip.y)*clip.w;
    indexed(lcdBackground+lcdBgRows[y],palette,clip.x,clip.w,row);
    const int x=std::max<int>(clip.x,tileBox.x), end=std::min(clip.x+clip.w,tileBox.x+tileBox.w);
    if (y>=tileBox.y && y<tileBox.y+tileBox.h && x<end)
      indexed(lcdTileRle+tile.rle+lcdTileRows[tile.rows+y-tileBox.y],lcdTilePal+tile.palette,
              x-tileBox.x,end-x,row+x-clip.x);
  }
  for (unsigned i=0;i<50;++i) paint(segment(i,scene.segments),clip,pixels);
  for (unsigned i=0;i<scene.count;++i) paint(scene.stamps[i],clip,pixels);
}
} // namespace RoundPanel
