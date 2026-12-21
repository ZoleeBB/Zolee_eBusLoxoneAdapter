#include "../firmware/modbus.cpp"
#include <cassert>
#include <cstring>
#include <array>

uint32_t clockMs=5000, peerIp=2;
int accepted=-1;
bool lamp=true;
namespace Boiler {
size_t count() { return 30; }
const Point& point(size_t) { static Point p{}; return p; }
bool read(size_t i,float& v) { v=-0.3f; return i==7; }
unsigned wireScale(size_t) { return 10; }
bool responding() { return true; }
uint16_t commandResult() { return 0; }
bool legalCommand(size_t,double) { return false; }
bool command(size_t,double) { assert(false); return false; }
void cancelCommands() {}
void setLinked(size_t,bool,bool) {}
}
namespace AdapterDisplay { void setActive(bool on) { lamp=on; } }

int connectPeer() {
  int ends[2];
  assert(socketpair(AF_UNIX,SOCK_STREAM,0,ends)==0);
  accepted=ends[0];
  return ends[1];
}
int main() {
  using namespace AdapterModbus;
  configure(3,true);
  int peer=connectPeer();
  tick(true);
  char scratch;
  assert(recv(peer,&scratch,1,MSG_DONTWAIT)==0);
  close(peer);
  peerIp=3;
  peer=connectPeer();
  std::array<uint8_t,12> packet{0,7,0,0,0,6,1,4,0,7,0,2};
  for (auto byte:packet) { assert(send(peer,&byte,1,0)==1); tick(true); }
  tick(true);
  uint8_t response[32]{};
  assert(recv(peer,response,sizeof(response),MSG_DONTWAIT)==13);
  assert(ModbusFrame::word(response+9)==uint16_t(-3) && ModbusFrame::word(response+11)==0x8000 && live());
  // Two requests arrive in a single stream, before either reply is consumed.
  packet[7]=6; ModbusFrame::put(packet.data()+8,1004); ModbusFrame::put(packet.data()+10,0);
  assert(send(peer,packet.data(),12,0)==12);
  packet[1]=8; packet[7]=3; packet[11]=1;
  assert(send(peer,packet.data(),12,0)==12);
  for (int i=0;i<8;i++) tick(true);
  assert(recv(peer,response,sizeof(response),MSG_DONTWAIT)==23);
  assert(!lamp && response[7]==6 && response[13]==8 && ModbusFrame::word(response+21)==0);
  close(peer); tick(true);
  clockMs+=60001; tick(true);
  assert(!live() && !lamp);
  configure(3,false);
  peer=connectPeer();
  packet[7]=6;
  assert(send(peer,packet.data(),12,0)==12);
  for (int i=0;i<4;i++) tick(true);
  assert(recv(peer,response,sizeof(response),MSG_DONTWAIT)==9 && response[8]==2);
  tick(false);
  assert(recv(peer,&scratch,1,MSG_DONTWAIT)==0);
  close(peer);
}
