#include "../firmware/modbus_frame.h"
#include <cassert>
#include <cstring>

int main() {
  using namespace ModbusFrame;
  uint8_t bytes[Capacity]{};
  auto request=[&](uint8_t function,uint16_t address,uint16_t quantity) {
    std::memset(bytes,0,sizeof(bytes));
    put(bytes,0xface); put(bytes+4,6); bytes[6]=1; bytes[7]=function;
    put(bytes+8,address); put(bytes+10,quantity);
  };
  auto process=[&]() {
    return reply(bytes,12,[](uint8_t fc,uint16_t addr,uint16_t& value){
      value=uint16_t(-20+addr);
      return (fc==4 && addr<125) || (fc==3 && addr==1000) ? 0 : 2;
    },[](uint16_t addr,uint16_t value){ return addr!=1000 ? 2 : value>90 ? 3 : 0; });
  };
  request(4,0,125);
  assert(process()==259 && word(bytes)==0xface && bytes[8]==250 && word(bytes+9)==65516);
  request(4,65535,2); assert(process()==9 && bytes[8]==2);
  request(4,0,0); assert(process()==9 && bytes[8]==3);
  request(3,1000,1); assert(process()==11);
  request(6,0,1); assert(process()==9 && bytes[7]==0x86 && bytes[8]==2);
  request(6,1000,91); assert(process()==9 && bytes[8]==3);
  request(6,1000,42); assert(process()==12 && word(bytes+10)==42);
  request(16,0,1); assert(process()==9 && bytes[8]==1);
  request(4,0,1); bytes[6]=0; assert(process()==0);
  request(4,0,1); bytes[3]=1; assert(!frameSize(bytes));
  request(4,0,1); put(bytes+4,255); assert(!frameSize(bytes));
  put(bytes+4,1); assert(!frameSize(bytes));
}
