#pragma once
#include <sys/socket.h>
#include <unistd.h>
#include <cstdint>
#include "../firmware/boiler.h"
#include "../firmware/display.h"

using IPAddress=uint32_t;
extern uint32_t clockMs, peerIp;
extern int accepted;
inline uint32_t millis() { return clockMs; }
struct NetworkClient {
  int socket=-1;
  int fd() const { return socket; }
  IPAddress remoteIP() const { return peerIp; }
  IPAddress localIP() const { return 1; }
  void stop() { if (socket>=0) close(socket); socket=-1; }
};
struct NetworkServer {
  bool listening=false;
  NetworkServer(int,int) {}
  void begin() { listening=true; }
  void end() { listening=false; }
  explicit operator bool() const { return listening; }
  NetworkClient accept() { NetworkClient c{accepted}; accepted=-1; return c; }
};
namespace AdapterNet { inline bool isPortalClient(IPAddress) { return false; } }
namespace AdapterPoints { inline uint32_t uptimeMinutes() { return 0x12345678; } }
