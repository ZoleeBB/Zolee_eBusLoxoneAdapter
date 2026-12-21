#include "modbus_frame.h"
#ifdef MODBUS_HOST_TEST
#include "../tests/modbus_socket_stub.h"
#else
#include "modbus.h"
#include "adapter_points.h"
#include "display.h"
#include "network.h"
#include <NetworkServer.h>
#include <NetworkClient.h>
#include <lwip/sockets.h>
#endif
#include <errno.h>
#include <math.h>

namespace AdapterModbus {
namespace {
IPAddress allowed{uint32_t(0)};
bool gate, listening, seen, displayRequest=true;
NetworkServer server(502,1);
NetworkClient client;
uint8_t frame[ModbusFrame::Capacity];
size_t received, target=6, sent, outgoing;
uint32_t lastRequest, progress, uptimeSnapshot;
uint32_t lastListenAttempt=0U-5000U;
void resetFrame() { received=sent=outgoing=0; target=6; }
void closeClient() { client.stop(); resetFrame(); }
uint8_t readRegister(uint8_t fc,uint16_t address,uint16_t& value) {
  float sample;
  if (fc==3) {
    if (address==1004) { value=displayRequest; return 0; }
    if (address<1000 || address>1003) return 2;
    if (!Boiler::read(address-1000,sample)) return 4;
    value=lroundf(sample);
    return 0;
  }
  if (address<Boiler::count()) {
    value=Boiler::read(address,sample) ? uint16_t(lroundf(sample*Boiler::wireScale(address))) : 0x8000;
    return 0;
  }
  switch (address) {
    case 30: value=uptimeSnapshot>>16; break;
    case 31: value=uptimeSnapshot; break;
    case 32: value=Boiler::responding(); break;
    case 33: case 34: {
      value=0;
      const unsigned first=(address-33)*16;
      for (unsigned bit=0;bit<16 && first+bit<Boiler::count();++bit)
        if (Boiler::read(first+bit,sample)) value|=1U<<bit;
      break;
    }
    case 35: value=Boiler::commandResult(); break;
    default: return 2;
  }
  return 0;
}
uint8_t writeRegister(uint16_t address,uint16_t value) {
  if (address==1004) {
    if (!gate) return 2;
    if (value>1) return 3;
    displayRequest=value;
    AdapterDisplay::setActive(displayRequest);
    return 0;
  }
  if (address<1000 || address>1003) return 2;
  if (Boiler::commandResult()==1) return 6;
  if (!Boiler::legalCommand(address-1000,value)) return 3;
  return Boiler::command(address-1000,value) ? 0 : 4;
}
}
void configure(IPAddress ip,bool remoteDisplay) { allowed=ip; gate=remoteDisplay; }
bool live() { return seen && millis()-lastRequest<60000; }
const char* status() {
  if (!uint32_t(allowed)) return "Letiltva (nincs Miniserver IPv4-cím)";
  if (!listening) return "A hálózatra vár";
  return live() ? "Aktív Modbus-forgalom" : "Miniserver-lekérdezésre vár";
}
void tick(bool online) {
  const bool enable=online && uint32_t(allowed);
  if (enable!=listening) {
    if (enable) {
      if (millis()-lastListenAttempt<5000) return;
      lastListenAttempt=millis();
      server.begin();
      if (!server) { server.end(); return; }
    }
    else { closeClient(); server.end(); seen=false; Boiler::cancelCommands(); }
    listening=enable;
    for (size_t i=0;i<Boiler::count();++i)
      Boiler::setLinked(i,enable,enable && Boiler::point(i).writable);
  }
  if (!listening) return;
  const auto now=millis();
  if (seen && now-lastRequest>=60000) seen=false;
  if (client.fd()<0) {
    client=server.accept();
    if (client.fd()<0) return;
    if (client.remoteIP()!=allowed || AdapterNet::isPortalClient(client.localIP())) { closeClient(); return; }
    progress=now;
  }
  if (now-progress>(received || outgoing ? 3000U : 60000U)) { closeClient(); return; }
  if (outgoing) {
    int n=send(client.fd(),frame+sent,outgoing-sent,MSG_DONTWAIT);
    if (n>0) { sent+=n; progress=now; if (sent==outgoing) resetFrame(); }
    else if (n==0 || (errno!=EWOULDBLOCK && errno!=EAGAIN && errno!=EINTR)) closeClient();
    return;
  }
  int n=recv(client.fd(),frame+received,target-received,MSG_DONTWAIT);
  if (n<=0) {
    if (!n || (errno!=EWOULDBLOCK && errno!=EAGAIN && errno!=EINTR)) closeClient();
    return;
  }
  received+=n; progress=now;
  if (received!=target) return;
  if (target==6) { target=ModbusFrame::frameSize(frame); if (!target) closeClient(); return; }
  uptimeSnapshot=AdapterPoints::uptimeMinutes();
  outgoing=ModbusFrame::reply(frame,received,readRegister,writeRegister);
  if (!outgoing) { closeClient(); return; }
  if (!(frame[7]&0x80)) { seen=true; lastRequest=now; }
}
}
