#include "boiler.h"
#include "ebus_transport.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#ifdef BOILER_HOST_TEST
unsigned long millis();
#else
#include <Arduino.h>
#endif

namespace Boiler {
namespace {
// WOLF SmartSet FGB template DTID 250000. Operator inputs PTID 250056–250058.
// Wire format and source references are documented in the repository README.
constexpr uint8_t Slave = 0x08, Master = 0x03;
constexpr uint16_t ProgramRegister = 10100;
enum FgbProgram : uint16_t { Standby = 1, Winter = 3, Summer = 5 };
enum class Kind { Signed, Unsigned, Enabled, Bit, Fault };
struct Register {
  Point point;
  uint16_t number;
  uint8_t scale;  // divider, or bit number for a Bit point
  Kind kind;
};
constexpr Kind S = Kind::Signed, U = Kind::Unsigned;
constexpr Register regs[] = {
  {{"flow_set","Előremenő beállítás (H54 = 0)", "°C",true},10816,10,S},
  {{"dhw_set","HMV-tároló beállítás", "°C",true},19,10,S},
  {{"program","Kazán üzemmódja (1 = készenlét, 3 = tél, 5 = nyár)", "",true},ProgramRegister,1,U},
  {{"enabled","Korábbi be/ki kapcsoló (0 = készenlét, 1 = bekapcsolás téli üzemre)", "",true},ProgramRegister,1,Kind::Enabled},
  {{"flow_target","Tényleges előremenő célhőmérséklet", "°C",false},2,10,S},
  {{"flow","Előremenő hőmérséklet", "°C",false},13,10,S},
  {{"return","Visszatérő hőmérséklet", "°C",false},22,10,S},
  {{"outdoor","Külső hőmérséklet", "°C",false},12,10,S},
  {{"dhw","HMV-hőmérséklet", "°C",false},14,10,S},
  {{"dhw_target","Tényleges HMV-célhőmérséklet", "°C",false},3,10,S},
  {{"pressure","Rendszernyomás", "bar",false},10010,100,S},
  {{"operating","Kazán üzemállapot", "",false},10067,1,U},
  {{"burner_status","Égőállapot", "",false},10068,1,U},
  {{"burner_fault","Égőhiba", "",false},10068,1,Kind::Fault},
  {{"flame","Égő aktív", "",false},370,3,Kind::Bit},
  {{"modulation","Moduláció", "%",false},367,1,U},
  {{"flue","Füstgázhőmérséklet", "°C",false},10013,10,S},
  {{"pump","Kazánköri szivattyú aktív", "",false},371,4,Kind::Bit},
  {{"pump_speed","Kazánköri szivattyú fordulatszáma", "%",false},10071,1,U},
  {{"valve_dhw","Váltószelep HMV állásban", "",false},371,5,Kind::Bit},
  {{"thermostat","Szobatermosztát állapota", "",false},10006,1,U},
  {{"limiter_ok","Biztonsági hőkorlátozó rendben", "",false},633,1,U},
  {{"burner_hours","Égő üzemórái", "h",false},554,1,U},
  {{"curve","Fűtési jelleggörbe", "",false},270,100,S},
  {{"curve_adjust","Fűtési jelleggörbe korrekciója", "",false},10165,10,S},
  {{"flow_min","Fűtési alsó határ", "°C",false},31,10,U},
  {{"flow_max","Fűtési felső határ", "°C",false},644,10,U},
  {{"dhw_max","HMV felső határ", "°C",false},385,10,S},
  {{"dhw_config","HMV-konfiguráció (3 = tároló)", "",false},10075,1,U},
  {{"firmware","Kazán firmware-verziója", "",false},410,100,S},
};
constexpr size_t N = sizeof(regs)/sizeof(regs[0]);
constexpr size_t Flow = 0, Dhw = 1, Program = 2, Enable = 3, NoPoint = N;
constexpr uint32_t PollAge = 15000, MaxAge = 75000, JobAge = 20000;
struct Sample {
  bool telemetry, commands, valid, queued;
  uint16_t requested;
  uint32_t since, measured, polled;
  float value;
};
Sample samples[N]{};
static_assert(N<=32, "Local subscription mask is too small");
uint32_t localMask, lastReply;
constexpr uint32_t ReplyAge=20000;
bool local(size_t i) { return (localMask & (uint32_t(1)<<i))!=0; }
enum class Stage { Idle, Identify, Variant, Poll, Guard, Before, Write, Verify,
                   ScanIdentify, ScanVariant, ScanRead };
Stage flight = Stage::Idle, next = Stage::Idle;
Stage nextScan = Stage::ScanIdentify;
ScanInfo scan{ScanState::Idle,0,"Még nem volt kézi kiolvasás",0};
ScanValue scanValues[N]{};
float scanNumbers[N]{};
size_t scanCursor;
bool pollBetweenScanReads;
bool scanning() { return scan.state==ScanState::Running; }
bool scanFlight(Stage op) { return op==Stage::ScanIdentify || op==Stage::ScanVariant || op==Stage::ScanRead; }
bool identityRequest(Stage op) { return op==Stage::Identify || op==Stage::ScanIdentify; }
bool variantRequest(Stage op) { return op==Stage::Variant || op==Stage::ScanVariant; }
bool ready, identified, hasLinks, hasTelemetry, conflictLatched;
uint32_t lastIdent, lastBus, started, jobSince;
uint16_t wireRegister, desired;
size_t active = NoPoint, pollCursor, localCursor, guardStep;
uint8_t pairedPolls;
const char* busText = "Nincs hozzárendelt eBUS adatpont";
const char* commandText = nullptr;
uint32_t commandAt;
char identityText[100];
constexpr uint16_t flowGuards[] = {270,31,644};
constexpr uint16_t dhwGuards[] = {10075,385};
bool elapsed(uint32_t now,uint32_t then,uint32_t interval) { return uint32_t(now-then)>=interval; }
uint8_t checksum(uint16_t number) {
  uint8_t c=number;
  for (int bit=0;bit<8;++bit) c=(c<<1) ^ ((c&0x80)?0x5c:0);
  return c ^ (number>>8);
}
void note(const char* msg) { commandText=msg; commandAt=millis(); }
uint16_t result;
void dropJob(const char* msg,bool confirmed=false) {
  if (active!=NoPoint && msg) result=confirmed ? 2 : 3;
  if (active!=NoPoint && msg) note(msg);
  active=NoPoint;
  next=Stage::Idle;
}
void invalidate() {
  identified=false;
  for (auto& s:samples) s.valid=false;
}
bool programme(double v) { return v==Standby || v==Winter || v==Summer; }
bool word(const EbusResult& r,uint16_t& v) {
  // ebusd SIN/UIN fields occupy the first two reply payload bytes.
  if (!r.ok || r.replyLength<2) return false;
  v=uint16_t(r.reply[0]) | (uint16_t(r.reply[1])<<8);
  return v!=0x8000; // WOLF's absent sensor sentinel
}
void store(uint16_t reg,uint16_t v,uint32_t now,bool valid=true,bool manual=false) {
  for (size_t i=0;i<N;++i) {
    auto& s=samples[i];
    const auto& d=regs[i];
    const bool paired=s.telemetry || s.commands || local(i);
    if (d.number!=reg || (!paired && !manual)) continue;
    const bool available=valid && (reg!=ProgramRegister || programme(v)) && (v!=0xffff || d.kind==Kind::Signed);
    float value=0;
    if (available) {
      switch (d.kind) {
        case Kind::Bit: value=(v>>d.scale)&1; break;
        case Kind::Enabled: value=v==Standby?0:1; break;
        case Kind::Fault: value=v==12?1:0; break;
        case Kind::Unsigned: value=float(v)/d.scale; break;
        case Kind::Signed: value=float(int16_t(v))/d.scale; break;
      }
    }
    if (paired) {
      s.valid=available;
      if (available || manual) s.polled=now;
      if (available) { s.value=value; s.measured=now; }
    }
    if (manual) {
      scanValues[i]=available?ScanValue::Available:ScanValue::Unavailable;
      scanNumbers[i]=value;
      ++scan.finished;
    }
  }
}
bool isFgb(const EbusResult& r) {
  // ebusd's "MF=65" is decimal. 0x65 belongs to EBV. Second ID byte = WRSDeviceId.
  return r.ok && r.replyLength==10 && r.reply[0]==0x41 && r.reply[2]==0x26;
}
uint16_t guardNumber() {
  if (active==Flow && guardStep<3) return flowGuards[guardStep];
  if (active==Dhw && guardStep<2) return dhwGuards[guardStep];
  return 0;
}
const char* guardError(uint16_t number,uint16_t value) {
  switch (number) {
    case 270: return value==0?nullptr:"Az abszolút előremenő beállításhoz H54 = 0 szükséges";
    case 31: return value>=200 && value<=900 && desired>=value?nullptr:"Az előremenő cél a kazán alsó határán kívül esik";
    case 644: return value>=400 && value<=900 && desired<=value?nullptr:"Az előremenő cél a kazán felső határán kívül esik";
    case 10075: return value==3?nullptr:"A kazánon nincs tárolós HMV üzem beállítva";
    case 385: return value>=600 && value<=800 && desired<=value?nullptr:"A HMV cél meghaladja a kazán felső határát";
  }
  return "Ismeretlen ellenőrző regiszter";
}
bool submit(Stage op,uint16_t reg,uint32_t now) {
  uint8_t data[9]={checksum(reg),uint8_t(reg),uint8_t(reg>>8)};
  bool accepted;
  if (identityRequest(op)) accepted=ebusRequest(Slave,7,4,nullptr,0);
  else if (op==Stage::Write) {
    data[0]=0;
    data[3]=uint8_t(desired); data[4]=uint8_t(desired>>8);
    data[5]=0x9d; data[6]=1;
    accepted=ebusRequest(Master,0x50,0x23,data,sizeof(data));
  } else accepted=ebusRequest(Slave,0x50,0x22,data,3);
  lastBus=now;
  if (!accepted) return false;
  wireRegister=reg; flight=op; started=now;
  return true;
}
bool matches(Stage op,const EbusResult& r) {
  if (identityRequest(op)) return r.destination==Slave && r.primary==7 && r.secondary==4 && !r.requestLength;
  const bool write=op==Stage::Write;
  return r.destination==(write?Master:Slave) && r.primary==0x50 && r.secondary==(write?0x23:0x22) &&
    r.requestLength==(write?9:3) && r.request[0]==(write?0:checksum(wireRegister)) &&
    r.request[1]==uint8_t(wireRegister) && r.request[2]==uint8_t(wireRegister>>8);
}
void complete(const EbusResult& r,uint32_t now) {
  const Stage op=flight;
  flight=Stage::Idle;
  lastBus=now;
  uint16_t v=0;
  const bool ok=r.ok && matches(op,r);
  if (identityRequest(op)) {
    if (!ok || !isFgb(r)) {
      invalidate(); lastIdent=now;
      if (ok && r.replyLength==10) {
        snprintf(identityText,sizeof(identityText),"Eltérő 0x08 azonosító: %02X / %02X %02X %02X %02X %02X",
          r.reply[0],r.reply[1],r.reply[2],r.reply[3],r.reply[4],r.reply[5]);
        busText=identityText;
      } else busText="Nincs érvényes 0x08 kazánazonosító";
      cancelScan("A WOLF FGB nem azonosítható");
      dropJob("Parancs elvetve: a Wolf FGB nem azonosítható"); return;
    }
    if (op==Stage::ScanIdentify) nextScan=Stage::ScanVariant;
    else next=Stage::Variant;
    return;
  }
  if (op==Stage::Write) {
    // An ACK can be lost after the boiler has acted. Read back once; never resend.
    next=Stage::Verify;
    note(ok?"A parancs visszaolvasásra vár":"Hiányzó nyugta: a beállítás visszaolvasásra vár");
    return;
  }
  if (ok && r.replyLength>=2) lastReply=now;
  const bool valid=ok && word(r,v);
  if (op==Stage::ScanRead) {
    store(wireRegister,v,now,valid,true);
    if (scan.finished==N) {
      scan.state=ScanState::Complete;
      scan.message="A kézi kiolvasás befejeződött";
      if (!hasTelemetry) ebusCancel();
    }
    return;
  }
  if (!valid) {
    if (variantRequest(op)) {
      invalidate(); lastIdent=now; busText="A 28 kW-os változat nem azonosítható";
      cancelScan(busText);
    }
    if (op==Stage::Poll) {
      for (size_t i=0;i<N;++i) if (regs[i].number==wireRegister) samples[i].valid=false;
    }
    dropJob(op==Stage::Verify?"A kiadott parancs eredménye nem ellenőrizhető":"Hiányzó vagy érvénytelen regiszterválasz"); return;
  }
  if (variantRequest(op)) {
    lastIdent=now;
    if (v!=1 && v!=2) {
      invalidate(); busText="Más kazántípus: az FGB-28 profil inaktív";
      cancelScan(busText);
      dropJob("Parancs elvetve: a kazán nem 28 kW-os FGB"); return;
    }
    identified=true; busText="Wolf FGB-28 azonosítva";
    if (op==Stage::ScanVariant) nextScan=Stage::ScanRead;
    else next=active==NoPoint?Stage::Idle:Stage::Guard;
    return;
  }
  store(wireRegister,v,now);
  switch (op) {
    case Stage::Guard: {
      if (const char* err=guardError(wireRegister,v)) { dropJob(err); return; }
      ++guardStep; next=Stage::Guard; break;
    }
    case Stage::Before:
      if ((wireRegister==ProgramRegister && !programme(v)) ||
          (active==Flow && (v<200 || v>900)) ||
          (active==Dhw && (v<300 || v>800))) {
        dropJob("A beállítás jelenlegi értéke érvénytelen"); break;
      }
      if (v==desired) dropJob("A kazán már a kért beállítást használja",true);
      else next=Stage::Write;
      break;
    case Stage::Verify:
      dropJob(v==desired?"Parancs visszaolvasással megerősítve":"Eltérés: a kazán nem a kért beállítást adta vissza",v==desired);
      break;
    default: break;
  }
}
}
size_t count() { return N; }
const Point& point(size_t i) { return regs[i].point; }
bool isProgramControl(size_t i) { return i==Program || i==Enable; }
void begin() {
  ready=ebusBegin();
  if (!ready) busText="Az eBUS illesztő nem indult el";
  lastIdent=millis()-30000;
  for (auto& s:samples) s.polled=millis()-PollAge;
}
namespace {
void updateSubscriptions() {
  bool anyTelemetry=localMask!=0, anyCommand=false;
  for (const auto& sample:samples) {
    anyTelemetry |= sample.telemetry;
    anyCommand |= sample.commands;
  }
  const bool any=anyTelemetry || anyCommand;
  if (hasLinks && !any) {
    cancelCommands();
    lastIdent=millis()-30000;
    busText="Nincs hozzárendelt eBUS adatpont";
  } else if (hasTelemetry && !anyTelemetry && active==NoPoint) {
    // The last feedback mapping went away during a possible background probe.
    // Keep queued commands; each one will perform its own identification.
    if (!scanFlight(flight)) { ebusCancel(); flight=Stage::Idle; }
    next=Stage::Idle;
  }
  hasLinks=any;
  hasTelemetry=anyTelemetry;
}
bool fresh(size_t i,float& value) {
  if (!identified || !samples[i].valid || elapsed(millis(),samples[i].measured,MaxAge)) return false;
  value=samples[i].value;
  return true;
}
}
void setLinked(size_t i,bool telemetry,bool commands) {
  if (i>=N) return;
  auto& s=samples[i];
  s.telemetry=telemetry;
  s.commands=commands && regs[i].point.writable;
  if (!s.commands) {
    s.queued=false;
    if (i==active) { ebusCancel(); flight=Stage::Idle; dropJob("A parancspárosítás megszűnt"); }
  }
  if (!s.commands && !telemetry && !local(i)) s.valid=false;
  updateSubscriptions();
}
void setLocalReadMask(uint32_t mask) {
  if (mask==localMask) return;
  const uint32_t previous=localMask;
  localMask=mask;
  for (size_t i=0;i<N;++i) {
    if ((previous & (uint32_t(1)<<i)) && !local(i) && !samples[i].telemetry && !samples[i].commands)
      samples[i].valid=false;
  }
  updateSubscriptions();
}
bool responding() {
  return ready && identified && !conflictLatched && !elapsed(millis(),lastReply,ReplyAge);
}
bool readLocal(size_t i,float& value) { return i<N && local(i) && fresh(i,value); }
bool read(size_t i,float& value) { return i<N && samples[i].telemetry && fresh(i,value); }
bool startScan() {
  if (scanning()) return true;
  for (auto& result:scanValues) result=ScanValue::Pending;
  scan={ScanState::Running,0,"Kézi kiolvasás folyamatban",static_cast<uint32_t>(millis())};
  scanCursor=0;
  nextScan=Stage::ScanIdentify;
  pollBetweenScanReads=false;
  if (!ready || conflictLatched || ebusAddressConflict()) {
    cancelScan(!ready?"Az eBUS illesztő nem indult el":"eBUS címütközés (0x31)");
    return false;
  }
  return true;
}
void cancelScan(const char* reason) {
  if (!scanning()) return;
  scan.state=ScanState::Failed;
  scan.message=reason;
  if (scanFlight(flight)) { ebusCancel(); flight=Stage::Idle; }
  else if (ready && !hasTelemetry && active==NoPoint && flight==Stage::Idle) ebusCancel();
  for (auto& result:scanValues) if (result==ScanValue::Pending) result=ScanValue::Unavailable;
}
ScanInfo scanInfo() { return scan; }
ScanValue scanValue(size_t i,float& value) {
  if (i>=N || scan.state==ScanState::Idle) return ScanValue::Unavailable;
  if (scanValues[i]==ScanValue::Available) value=scanNumbers[i];
  return scanValues[i];
}
uint16_t commandResult() { return result; }
unsigned wireScale(size_t i) { return regs[i].kind==Kind::Bit ? 1 : regs[i].scale; }
bool legalCommand(size_t i,double value) {
  const bool allowed=(i==Flow && value>=20 && value<=90) ||
                     (i==Dhw && value>=30 && value<=80) ||
                     (i==Enable && (value==0 || value==1)) ||
                     (i==Program && programme(value));
  return allowed && value==floor(value);
}
bool command(size_t i,double value) {
  if (i>=N || !samples[i].commands || !ready || conflictLatched || !isfinite(value)) return false;
  if (!legalCommand(i,value)) { note("A parancs értéke vagy lépésköze érvénytelen"); return false; }
  // Supersede an older, still unsent request for this point.
  if (active==i && flight!=Stage::Write && flight!=Stage::Verify && next!=Stage::Verify) {
    ebusCancel(); flight=Stage::Idle; dropJob(nullptr);
  }
  if (i==Enable) value=value==0 ? Standby : Winter;
  samples[i].requested=static_cast<uint16_t>(value*regs[i].scale);
  result=1;
  samples[i].queued=true; samples[i].since=millis();
  return true;
}
void cancelCommands() {
  if (result==1) result=3;
  for (auto& s:samples) s.queued=false;
  // A Miniserver disconnect must not cancel an independent, read-only LCD poll.
  if (localMask && active==NoPoint) return;
  // A read may be in flight, or idle SYN generation may still be active.
  if (!scanFlight(flight)) { ebusCancel(); flight=Stage::Idle; }
  dropJob("A kapcsolat megszűnt, a függő parancs törölve");
  if (!localMask) invalidate();
}
const char* status() {
  if (ready && ebusAddressConflict()) return "eBUS címütközés (0x31), a küldés letiltva";
  if (commandText && !elapsed(millis(),commandAt,90000)) return commandText;
  if (ready && hasLinks && !hasTelemetry && active==NoPoint) return "Modbus-parancsra vár";
  return busText;
}
void tick() {
  if (!ready || (!hasLinks && !scanning()) || conflictLatched) return;
  if (ebusAddressConflict()) {
    cancelScan("eBUS címütközés (0x31)");
    cancelCommands(); ebusCancel(); invalidate(); conflictLatched=true; return;
  }
  const uint32_t now=millis();
  if (scanning() && elapsed(now,scan.startedAt,180000)) cancelScan("A kézi kiolvasás időkorlátja lejárt");
  EbusResult r{};
  if (ebusTake(r) && flight!=Stage::Idle) complete(r,now);
  // Only process a bounded number of passive observations per loop.
  for (int n=0;n<4 && ebusPassive(r);++n) {
    if (!identified || r.destination!=Slave || r.primary!=0x50 || r.secondary!=0x22 || r.requestLength!=3) continue;
    uint16_t reg=uint16_t(r.request[1]) | (uint16_t(r.request[2])<<8), v;
    if (r.request[0]==checksum(reg) && word(r,v)) { lastReply=now; store(reg,v,now); }
  }
  if (localMask && identified && elapsed(now,lastReply,ReplyAge)) {
    invalidate();
    lastIdent=now-10000;
  }
  if (flight!=Stage::Idle) {
    if (elapsed(now,started,4000)) {
      ebusCancel();
      EbusResult timeout{};
      complete(timeout,now);
    }
    return;
  }
  if (active!=NoPoint && elapsed(now,jobSince,JobAge) && next!=Stage::Verify) dropJob("A parancs időkorlátja lejárt");
  if (!elapsed(now,lastBus,next==Stage::Verify?1000:350)) return;
  if (next==Stage::Variant) { submit(next,363,now); return; }
  if (active==NoPoint) {
    for (size_t i=0;i<N;++i) {
      auto& s=samples[i];
      if (!s.queued) continue;
      s.queued=false;
      if (elapsed(now,s.since,JobAge)) { result=3; note("Lejárt Modbus-parancs elvetve"); continue; }
      active=i; desired=s.requested; jobSince=s.since;
      guardStep=0; next=Stage::Identify;
      break;
    }
  }
  if (active!=NoPoint) {
    if (next==Stage::Guard && !guardNumber()) next=Stage::Before;
    if (next==Stage::Identify) submit(next,0,now);
    else submit(next,next==Stage::Guard?guardNumber():regs[active].number,now);
    return;
  }
  if (scanning() && nextScan!=Stage::ScanRead) {
    submit(nextScan,nextScan==Stage::ScanVariant?363:0,now);
    return;
  }
  if (hasTelemetry && (!identified || elapsed(now,lastIdent,60000))) {
    if (elapsed(now,lastIdent,10000)) submit(Stage::Identify,0,now);
    return;
  }
  if (!elapsed(now,lastBus,1000)) return;
  if (hasTelemetry && (!scanning() || pollBetweenScanReads)) {
    // Under sustained load give paired telemetry three turns for each local-only
    // read. Idle slots go to either consumer. Queued writes always run above.
    const bool localTurn=localMask && pairedPolls>=3;
    for (int pass=0;pass<(localMask?2:1);++pass) {
      const bool localOnly=pass==0?localTurn:!localTurn;
      size_t& cursor=localOnly?localCursor:pollCursor;
      for (size_t n=0;n<N;++n) {
        size_t i=cursor; cursor=(cursor+1)%N;
        auto& s=samples[i];
        const bool wanted=localOnly?(local(i) && !s.telemetry):s.telemetry;
        if (!wanted || !elapsed(now,s.polled,PollAge)) continue;
        // Service due live points even late in a slow scan. One wire reply
        // supplies both views if this register is still missing from the snapshot.
        const Stage op=scanning() && scanValues[i]==ScanValue::Pending?Stage::ScanRead:Stage::Poll;
        if (submit(op,regs[i].number,now)) {
          s.polled=now;
          if (localMask) {
            if (localOnly) pairedPolls=0;
            else if (pairedPolls<3) ++pairedPolls;
          }
        }
        pollBetweenScanReads=false;
        return;
      }
    }
  }
  if (scanning()) {
    while (scanCursor<N && scanValues[scanCursor]!=ScanValue::Pending) ++scanCursor;
    if (scanCursor<N && submit(Stage::ScanRead,regs[scanCursor].number,now)) pollBetweenScanReads=true;
  }
}
}
