// Build with g++ -std=c++17 -DBOILER_HOST_TEST tests/boiler.cpp firmware/boiler.cpp -o /tmp/wolf-test
#include "../firmware/boiler.h"
#include "../firmware/ebus_transport.h"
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
  assert(Boiler::command(id,value)); cycle();
}
}
bool ebusBegin(uint8_t own) { return own==0x31; }
void ebusCancel() { waiting=false; }
bool ebusPassive(EbusResult&) { return false; }
bool ebusAddressConflict() { return conflict; }
bool ebusTake(EbusResult& out) {
  if (!waiting) return false;
  out=reply; waiting=false; return true;
}
bool ebusRequest(uint8_t dest,uint8_t primary,uint8_t secondary,const uint8_t* data,uint8_t size) {
  assert(!waiting);
  waiting=true; reply={}; ++submissions;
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
  const size_t flow=indexOf("flow_set"),dhw=indexOf("dhw_set"),power=indexOf("enabled"),outdoor=indexOf("outdoor");
  assert(!Boiler::command(flow,50));
  Boiler::setLinked(flow,false,true); Boiler::setLinked(dhw,false,true); Boiler::setLinked(power,true,true);
  cycle();
  float value;
  assert(Boiler::read(power,value) && value==1); // summer, encoded separately as raw mode 5
  assert(!Boiler::command(flow,NAN) && !Boiler::command(dhw,50.5f) && !Boiler::command(power,3));
  change(flow,50); assert(writes.size()==1 && writes.back().number==10816 && writes.back().value==500);
  change(flow,50); assert(writes.size()==1);
  registers[270]=1200; change(flow,52); assert(writes.size()==1 && strstr(Boiler::status(),"H54"));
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
  acknowledge=false; change(flow,51); assert(writes.size()==6 && strstr(Boiler::status(),"megerősítve")); acknowledge=true;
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
  conflict=true; assert(strstr(Boiler::status(),"címütközés"));
}
