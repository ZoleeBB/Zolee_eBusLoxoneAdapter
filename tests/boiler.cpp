// Build with g++ -std=c++17 -DBOILER_HOST_TEST tests/boiler.cpp firmware/boiler.cpp -o /tmp/wolf-test
#include "../firmware/boiler.h"
#include "../firmware/ebus_transport.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

static unsigned long clockMs;
unsigned long millis() { return clockMs; }

namespace {
EbusResult reply;
bool waiting, conflict, echo=true, acknowledge=true;
bool queueBusy;
uint16_t silentRegister;
unsigned measurementDelay;
unsigned long replyReadyAt;
uint8_t manufacturer=0x41, wrs=0x26;
std::map<uint16_t,uint16_t> registers={
  {363,1},{270,0},{31,200},{644,750},{10816,450},{10075,3},{385,650},{19,500},{10100,5},{12,0xfffd}
};
struct Write { uint16_t number, value; };
std::vector<Write> writes;
std::vector<uint16_t> reads;
unsigned identificationReads, submissions;
size_t indexOf(const char* key) {
  for (size_t i=0;i<Boiler::count();++i) if (!strcmp(Boiler::point(i).key,key)) return i;
  assert(false); return 0;
}
void cycle(unsigned ms=16000) {
  for (unsigned i=0;i<ms;i+=50) { clockMs+=50; Boiler::tick(); }
}
void change(size_t id,float value) {
  assert(Boiler::command(id,value)); assert(Boiler::commandResult()==1); cycle();
}

void testPairedTraffic() {
  const size_t flow=indexOf("flow_set"), outdoor=indexOf("outdoor"), pressure=indexOf("pressure");
  Boiler::setLinked(flow,false,true);
  cycle(125000);
  assert(submissions==0); // A command mapping alone needs no background probe.
  assert(strstr(Boiler::status(),"Modbus-parancsra vár"));

  Boiler::setLinked(outdoor,true,false);
  Boiler::setLinked(pressure,true,false);
  cycle();
  assert(std::count(reads.begin(),reads.end(),10010)>0);
  Boiler::setLinked(pressure,false,false);
  reads.clear();
  const unsigned initialIds=identificationReads;
  cycle(125000);
  assert(identificationReads>=initialIds+2);
  assert(std::count(reads.begin(),reads.end(),12)>=2);
  assert(std::all_of(reads.begin(),reads.end(),[](uint16_t reg){ return reg==12 || reg==363; }));

  // Remove the last feedback mapping between a periodic identity and its variant read.
  const unsigned previousId=identificationReads;
  for (unsigned ms=0; ms<61000 && identificationReads==previousId; ms+=50) cycle(50);
  assert(identificationReads==previousId+1);
  cycle(50);
  Boiler::setLinked(outdoor,false,false);
  const unsigned afterUnlink=submissions;
  cycle(125000);
  assert(submissions==afterUnlink);

  // On demand, check identity, variant, H54 and limits before comparing the setpoint.
  reads.clear();
  const unsigned beforeCommand=identificationReads;
  change(flow,45);
  assert(identificationReads==beforeCommand+1);
  assert(reads==std::vector<uint16_t>({363,270,31,644,10816}));
  assert(writes.empty()); // Already 45 °C, so no write or readback is needed.
  const unsigned afterCommand=submissions;
  cycle(125000);
  assert(submissions==afterCommand);
  Boiler::setLinked(flow,false,false);
}

void testReadOnlyDisplay() {
  const size_t outdoor=indexOf("outdoor"), flow=indexOf("flow"), target=indexOf("dhw_set");
  const auto writesBefore=writes.size();
  const uint32_t mask=(1u<<outdoor)|(1u<<flow)|(1u<<target);
  registers[12]=215; registers[13]=450; registers[19]=500;
  Boiler::setLocalReadMask(mask);
  reads.clear(); cycle(8000);
  float value;
  assert(Boiler::responding());
  assert(Boiler::readLocal(flow,value) && value==45 && !Boiler::read(flow,value));
  assert(!Boiler::command(target,55)); // Display sampling never opens the write path.
  assert(std::count(reads.begin(),reads.end(),13)==1);
  Boiler::setLinked(flow,true,false);
  assert(Boiler::read(flow,value) && value==45);
  reads.clear(); cycle(16000);
  assert(std::count(reads.begin(),reads.end(),13)==1); // shared register, one request
  Boiler::cancelCommands();
  Boiler::setLinked(flow,false,false);
  assert(Boiler::responding() && Boiler::readLocal(flow,value) && !Boiler::read(flow,value));
  // The actual bridge removed every Loxone mapping. Both a previously shared
  // point and a never-mapped display point must now follow NEW boiler readings.
  registers[13]=431;
  registers[12]=73;
  reads.clear();
  cycle(35000);
  assert(Boiler::responding());
  assert(std::count(reads.begin(),reads.end(),13)>=2 && std::count(reads.begin(),reads.end(),12)>=2);
  assert(Boiler::readLocal(flow,value) && std::abs(value-43.1f)<0.001f);
  assert(Boiler::readLocal(outdoor,value) && std::abs(value-7.3f)<0.001f);
  assert(!Boiler::read(flow,value) && !Boiler::read(outdoor,value));
  // No successful replies. Issuing retries must not keep the eBUS dot green.
  queueBusy=true; cycle(22000);
  assert(!Boiler::responding() && !Boiler::readLocal(flow,value));
  registers[13]=390; queueBusy=false; cycle(10000);
  assert(Boiler::responding() && Boiler::readLocal(flow,value) && value==39);
  // Many overdue Loxone points still leave a bounded share for local-only data.
  for (size_t i=0;i<Boiler::count();++i) if (i!=flow) Boiler::setLinked(i,true,false);
  reads.clear(); cycle(55000);
  assert(std::count(reads.begin(),reads.end(),13)>=2);
  assert(std::count(reads.begin(),reads.end(),10010)>=1);
  for (size_t i=0;i<Boiler::count();++i) Boiler::setLinked(i,false,false);
  // Closing the display gate preserves the remaining Miniserver subscription.
  Boiler::setLinked(outdoor,true,false);
  Boiler::setLocalReadMask(0);
  reads.clear();registers[12]=225;
  cycle(35000);
  assert(Boiler::read(outdoor,value) && value==22.5f && !Boiler::readLocal(flow,value));
  assert(std::all_of(reads.begin(),reads.end(),[](uint16_t reg){ return reg==12 || reg==363; }));
  Boiler::setLinked(outdoor,false,false);
  const auto after=submissions;
  cycle(65000); assert(submissions==after && writes.size()==writesBefore);
}
void finishScan() {
  for (unsigned ms=0; ms<185000 && Boiler::scanInfo().state==Boiler::ScanState::Running; ms+=50) {
    cycle(50);
  }
  assert(Boiler::scanInfo().state!=Boiler::ScanState::Running);
}

void checkScanValue(const char* key,float expected) {
  float actual;
  assert(Boiler::scanValue(indexOf(key),actual)==Boiler::ScanValue::Available);
  assert(std::abs(actual-expected)<0.001f);
}

void waitForScanSample(size_t index) {
  float value;
  for (unsigned ms=0; ms<20000 && Boiler::scanValue(index,value)==Boiler::ScanValue::Pending; ms+=50) cycle(50);
  assert(Boiler::scanValue(index,value)==Boiler::ScanValue::Available);
}

void testManualScan() {
  using Boiler::ScanState;
  using Boiler::ScanValue;
  const size_t outdoor=indexOf("outdoor");
  const auto writesBefore=writes.size();
  const unsigned idsBefore=identificationReads;
  registers[10100]=5;
  registers[10068]=12;  // Two views: burner status and fault flag.
  registers[371]=0x20; // Circulation pump off, diverter in DHW position.
  registers[10010]=153;
  registers[12]=0xfffd;
  registers[22]=0x8000;
  silentRegister=13; // The boiler never replies for this measurement.
  reads.clear();

  assert(Boiler::scanInfo().state==ScanState::Idle);
  assert(Boiler::startScan());
  float value;
  assert(Boiler::scanValue(outdoor,value)==ScanValue::Pending);
  cycle(5000);
  const auto progress=Boiler::scanInfo();
  assert(progress.state==ScanState::Running && progress.finished>0);
  assert(Boiler::startScan()); // A second browser joins the scan already in progress.
  assert(Boiler::scanInfo().startedAt==progress.startedAt && Boiler::scanInfo().finished==progress.finished);
  finishScan();
  silentRegister=0;
  assert(Boiler::scanInfo().state==ScanState::Complete && Boiler::scanInfo().finished==Boiler::count());
  assert(identificationReads==idsBefore+1 && writes.size()==writesBefore);
  // Variant check, then one physical read per distinct register, including aliases.
  assert(!reads.empty() && reads.front()==363);
  std::sort(reads.begin(),reads.end());
  const std::vector<uint16_t> expectedReads={2,3,12,13,14,19,22,31,270,363,367,370,371,385,410,554,633,644,
                                              10006,10010,10013,10067,10068,10071,10075,10100,10165,10816};
  assert(reads==expectedReads);
  checkScanValue("program",5); checkScanValue("enabled",1);
  checkScanValue("burner_status",12); checkScanValue("burner_fault",1);
  checkScanValue("pump",0); checkScanValue("valve_dhw",1);
  checkScanValue("pressure",1.53f); checkScanValue("outdoor",-0.3f);
  assert(Boiler::scanValue(indexOf("flow"),value)==ScanValue::Unavailable);
  assert(Boiler::scanValue(indexOf("return"),value)==ScanValue::Unavailable);
  assert(!Boiler::read(outdoor,value)); // A manual read is not a Loxone mapping.
  const unsigned afterManual=submissions;
  cycle(125000); assert(submissions==afterManual);

  // Paired telemetry updates independently of, and does not overwrite, the manual sample.
  reads.clear();
  registers[12]=70;
  Boiler::setLinked(outdoor,true,false);
  cycle(20000);
  assert(Boiler::read(outdoor,value) && value==7);
  checkScanValue("outdoor",-0.3f);
  assert(std::all_of(reads.begin(),reads.end(),[](uint16_t reg){ return reg==12 || reg==363; }));
  Boiler::setLinked(outdoor,false,false);

  // Every new scan re-identifies. No signal reads or stale results on a foreign boiler.
  manufacturer=0x65;
  reads.clear();
  assert(Boiler::startScan());
  assert(Boiler::scanValue(outdoor,value)==ScanValue::Pending);
  finishScan();
  assert(Boiler::scanInfo().state==ScanState::Failed && reads.empty());
  assert(Boiler::scanValue(outdoor,value)==ScanValue::Unavailable);
  manufacturer=0x41;
  registers[363]=3;
  assert(Boiler::startScan());
  finishScan();
  assert(Boiler::scanInfo().state==ScanState::Failed && reads==std::vector<uint16_t>{363});
  assert(writes.size()==writesBefore);
  registers[363]=1;

  // A busy transport cannot leave the button or the scheduler stuck indefinitely.
  queueBusy=true;
  assert(Boiler::startScan());
  finishScan();
  assert(Boiler::scanInfo().state==ScanState::Failed);
  queueBusy=false;

  assert(Boiler::startScan());
  const size_t first=indexOf("flow_set");
  waitForScanSample(first);
  const auto completed=Boiler::scanInfo().finished;
  assert(completed>0 && completed<Boiler::count());
  Boiler::cancelScan("OTA");
  assert(Boiler::scanInfo().state==ScanState::Failed && Boiler::scanInfo().finished==completed);
  assert(Boiler::scanValue(first,value)==ScanValue::Available);
  assert(Boiler::scanValue(indexOf("firmware"),value)==ScanValue::Unavailable);
  const unsigned afterCancel=submissions;
  cycle(125000); assert(submissions==afterCancel);
}

void testLiveDuringScan() {
  const size_t firmware=indexOf("firmware"); // Last row in the profile.
  registers[410]=430;
  Boiler::setLinked(firmware,true,false);
  cycle(20000);
  float liveValue;
  assert(Boiler::read(firmware,liveValue) && std::abs(liveValue-4.30f)<0.001f);
  measurementDelay=2800; // A full sweep takes longer than the 75 s live-data expiry.
  assert(Boiler::startScan());
  registers[410]=440;
  cycle(27000);
  assert(Boiler::scanInfo().state==Boiler::ScanState::Running);
  assert(Boiler::read(firmware,liveValue) && std::abs(liveValue-4.40f)<0.001f);
  checkScanValue("firmware",4.40f); // A normally due paired read serves both views.
  registers[410]=450;
  cycle(30000);
  assert(Boiler::scanInfo().state==Boiler::ScanState::Running);
  assert(Boiler::read(firmware,liveValue) && std::abs(liveValue-4.50f)<0.001f);
  checkScanValue("firmware",4.40f); // Later regular samples keep the snapshot intact.
  finishScan();
  assert(Boiler::scanInfo().state==Boiler::ScanState::Complete);
  measurementDelay=0;
  Boiler::setLinked(firmware,false,false);
}

void testCommandDuringScan() {
  using Boiler::ScanState;
  const size_t program=indexOf("program");
  Boiler::setLinked(program,false,true);
  assert(Boiler::startScan());
  cycle(5500);
  assert(Boiler::scanInfo().state==ScanState::Running);
  const auto before=writes.size();
  assert(Boiler::command(program,3));
  cycle(6500);
  assert(Boiler::scanInfo().state==ScanState::Running);
  assert(writes.size()==before+1 && writes.back().number==10100 && writes.back().value==3);
  for (unsigned ms=0; ms<2000 && !waiting; ms+=50) cycle(50);
  assert(waiting && reply.secondary==0x22 && (reply.request[1] | (uint16_t(reply.request[2])<<8))!=10100);
  assert(Boiler::command(program,5));
  // The actual bridge cancels commands before removing links when the Miniserver disconnects.
  Boiler::cancelCommands();
  Boiler::setLinked(program,false,false);
  assert(waiting); // Keep the independent, in-flight manual read.
  finishScan();
  assert(Boiler::scanInfo().state==ScanState::Complete && writes.size()==before+1);
  const unsigned after=submissions;
  cycle(125000); assert(submissions==after);
}
}
bool ebusBegin(uint8_t own) { return own==0x31; }
void ebusCancel() { waiting=false; }
bool ebusPassive(EbusResult&) { return false; }
bool ebusAddressConflict() { return conflict; }
bool ebusTake(EbusResult& out) {
  if (!waiting || clockMs<replyReadyAt) return false;
  if (silentRegister && reply.primary==0x50 && reply.secondary==0x22 &&
      silentRegister==(reply.request[1] | (uint16_t(reply.request[2])<<8))) return false;
  out=reply; waiting=false; return true;
}
bool ebusRequest(uint8_t dest,uint8_t primary,uint8_t secondary,const uint8_t* data,uint8_t size) {
  assert(!waiting);
  if (queueBusy) return false;
  waiting=true; reply={}; ++submissions;
  replyReadyAt=clockMs;
  reply.ok=true; reply.destination=dest; reply.primary=primary; reply.secondary=secondary;
  reply.requestLength=size;
  if (size) memcpy(reply.request,data,size);
  if (primary==7) {
    assert(dest==8 && secondary==4 && !size);
    reply.replyLength=10; reply.reply[0]=manufacturer; reply.reply[2]=wrs; ++identificationReads;
  } else {
    assert(primary==0x50);
    uint16_t reg=data[1] | (uint16_t(data[2])<<8);
    if (secondary==0x22) {
      assert(dest==8 && size==3); reads.push_back(reg);
      if (reg!=363) replyReadyAt+=measurementDelay;
      const std::map<uint16_t,uint8_t> known={{19,0x54},{10075,0x53},{270,0xcd},{10816,0x52},{10100,0xff}};
      if (known.count(reg)) assert(data[0]==known.at(reg));
      uint16_t value=registers.count(reg)?registers.at(reg):0x8000;
      reply.replyLength=2; reply.reply[0]=value; reply.reply[1]=value>>8;
    } else {
      assert(secondary==0x23 && dest==3 && size==9 && data[0]==0);
      assert(data[5]==0x9d && data[6]==1 && !data[7] && !data[8]);
      uint16_t value=data[3] | (uint16_t(data[4])<<8);
      writes.push_back({reg,value});
      if (echo) registers[reg]=value;
      reply.ok=acknowledge;
    }
  }
  return true;
}
int main() {
  Boiler::begin(); cycle();
  assert(submissions==0);
  testPairedTraffic();
  const size_t flow=indexOf("flow_set"),dhw=indexOf("dhw_set"),power=indexOf("enabled"),outdoor=indexOf("outdoor");
  assert(!Boiler::command(flow,50));
  Boiler::setLinked(flow,false,true); Boiler::setLinked(dhw,false,true); Boiler::setLinked(power,true,true);
  cycle();
  float value;
  assert(Boiler::read(power,value) && value==1); // summer, encoded separately as raw mode 5
  assert(!Boiler::command(flow,NAN) && !Boiler::command(dhw,50.5f) && !Boiler::command(power,3));
  change(flow,50); assert(writes.size()==1 && writes.back().number==10816 && writes.back().value==500);
  change(flow,50); assert(writes.size()==1);
  registers[270]=1200; change(flow,52); assert(writes.size()==1 && Boiler::commandResult()==3 && strstr(Boiler::status(),"H54"));
  registers[270]=0; change(flow,76); assert(writes.size()==1);
  change(dhw,51); assert(writes.size()==2 && writes.back().number==19 && writes.back().value==510);
  change(dhw,66); assert(writes.size()==2);
  registers[10075]=1; change(dhw,52); assert(writes.size()==2); registers[10075]=3;
  change(power,0); assert(writes.size()==3 && registers[10100]==1);
  change(power,1); assert(writes.size()==4 && registers[10100]==3);
  assert(Boiler::command(flow,49));
  cycle(1200);  // Identity succeeded; unlink while the live preflight is running.
  Boiler::cancelCommands();
  Boiler::setLinked(flow,false,false); Boiler::setLinked(dhw,false,false); Boiler::setLinked(power,false,false);
  cycle(); auto disconnected=submissions; cycle(); assert(submissions==disconnected && writes.size()==4);
  Boiler::setLinked(flow,false,true); Boiler::setLinked(dhw,false,true); Boiler::setLinked(power,true,true);
  cycle(); assert(writes.size()==4);  // reconnect must never replay the old request
  manufacturer=0x65; change(power,0); assert(writes.size()==4 && !Boiler::read(power,value)); manufacturer=0x41;
  wrs=0x21; change(power,0); assert(writes.size()==4); wrs=0x26;
  registers[363]=3; change(power,0); assert(writes.size()==4); registers[363]=1;
  registers[19]=0x8000; change(dhw,48); assert(writes.size()==4); registers[19]=510;
  echo=false; change(flow,51); assert(writes.size()==5 && strstr(Boiler::status(),"Eltérés")); echo=true;
  acknowledge=false; change(flow,51); assert(writes.size()==6 && Boiler::commandResult()==2 && strstr(Boiler::status(),"megerősítve")); acknowledge=true;
  Boiler::setLinked(outdoor,true,false); cycle(); assert(Boiler::read(outdoor,value) && std::abs(value+0.3)<0.001);
  registers[12]=0xffff; cycle(); assert(Boiler::read(outdoor,value) && std::abs(value+0.1)<0.001);
  registers[12]=0x8000; cycle(); assert(!Boiler::read(outdoor,value));
  const size_t program=indexOf("program");
  assert(Boiler::point(program).writable);
  assert(!Boiler::command(program,5));  // Switching formats requires its own mapping.
  Boiler::setLinked(power,true,false);
  Boiler::setLinked(program,true,true);
  for (double invalid : {0.0,2.0,4.0,6.0,-1.0,5.000000001,3.5,HUGE_VAL}) {
    assert(!Boiler::command(program,invalid));
  }
  for (uint16_t mode : {5,1,3}) {
    const auto before=writes.size();
    change(program,mode);
    assert(writes.size()==before+1 && writes.back().number==10100 && writes.back().value==mode);
    assert(Boiler::read(program,value) && value==mode);
    assert(Boiler::read(power,value) && value==(mode!=1));
    change(program,mode);  // Duplicate requests do not rewrite the persistent setting.
    assert(writes.size()==before+1);
  }
  registers[10100]=4;
  const auto beforeInvalid=writes.size();
  change(program,5);
  assert(writes.size()==beforeInvalid && !Boiler::read(program,value));
  registers[10100]=3;
  echo=false;
  change(program,5);
  assert(writes.size()==beforeInvalid+1 && strstr(Boiler::status(),"Eltérés"));
  assert(Boiler::read(program,value) && value==3);
  echo=true;
  Boiler::setLinked(dhw,false,false); assert(!Boiler::command(dhw,50));
  for (size_t i=0;i<Boiler::count();++i) Boiler::setLinked(i,false,false);
  cycle(); auto before=submissions; cycle(); assert(submissions==before);
  testReadOnlyDisplay();
  testManualScan();
  testLiveDuringScan();
  testCommandDuringScan();
  conflict=true; assert(strstr(Boiler::status(),"címütközés"));
  assert(!Boiler::startScan());
}
