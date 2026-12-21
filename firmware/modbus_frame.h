#pragma once
#include <stddef.h>
#include <stdint.h>

namespace ModbusFrame {
constexpr size_t Capacity = 260;
inline uint16_t word(const uint8_t* p) { return uint16_t(p[0]) << 8 | p[1]; }
inline void put(uint8_t* p, uint16_t v) { p[0] = v >> 8; p[1] = v; }
// Once the six-byte prefix is available, zero denotes an invalid MBAP header.
inline size_t frameSize(const uint8_t* p) {
  const size_t n = word(p+4);
  return word(p+2)==0 && n>=2 && n<=254 ? n+6 : 0;
}
// Exactly one complete request. Preserve transaction ID and unit in place.
template<class Read, class Write>
size_t reply(uint8_t* p, size_t n, Read read, Write write) {
  if (n<8 || n!=frameSize(p) || p[6]!=1) return 0;
  const uint8_t fc=p[7];
  uint8_t error=0;
  size_t end=9;
  if (fc!=3 && fc!=4 && fc!=6) error=1;
  else if (n!=12) error=3;
  else {
    const uint16_t addr=word(p+8), arg=word(p+10);
    if (fc==6) { error=write(addr,arg); end=12; }
    else if (!arg || arg>125) error=3;
    else if (uint32_t(addr)+arg>65536) error=2;
    else {
      p[8]=2*arg;
      for (unsigned i=0;i<arg;++i) {
        uint16_t value=0;
        error=read(fc,addr+i,value);
        if (error) break;
        put(p+end,value);
        end+=2;
      }
    }
  }
  if (error) { p[7]=fc|0x80; p[8]=error; end=9; }
  put(p+4,end-6);
  return end;
}
}
