// HubManager on top of a FakeTransport, with a clock that is controlled by the test.
#pragma once

#include <transport/FakeTransport.h>

#include <string>

#include "TestSupport.h"

namespace fixture {

inline uint32_t now = 0;
inline uint32_t clock() { return now; }

inline lwp3::BleAddress address(uint8_t last) {
  lwp3::BleAddress result;
  result.bytes[0] = 0x90;
  result.bytes[5] = last;
  return result;
}

inline Bytes manufacturerData(lwp3::HubKind kind, bool button = false) {
  return bytes({0x97, 0x03, button ? 1 : 0, static_cast<int>(kind), 0x06, 0x00, 0x41, 0x00});
}

// Builds a message with its header.
inline Bytes message(std::initializer_list<int> typeAndPayload) {
  Bytes result = bytes({static_cast<int>(typeAndPayload.size()) + 2, 0x00});
  for (int value : typeAndPayload) result.push_back(static_cast<uint8_t>(value));
  return result;
}

inline Bytes attached(int port, int type) {
  return message({0x04, port, 0x01, type, 0x00, 0, 0, 0, 0x10, 0, 0, 0, 0x10});
}
inline Bytes detached(int port) { return message({0x04, port, 0x00}); }

inline std::string hex(const Bytes& data) {
  char text[200];
  lwp3::formatHex(data.data(), data.size(), text, sizeof(text));
  return text;
}

struct Fixture {
  lwp3::FakeTransport transport;
  lwp3::HubManager hubs{transport, clock};
  std::string log;

  Fixture() {
    now = 0xFFFFFF00;  // the clock overflows during most tests
    transport.addDevice(address(1), "Train", manufacturerData(lwp3::HubKind::TwoPortHub));
    transport.addDevice(address(2), "Handset", manufacturerData(lwp3::HubKind::Handset));
    hubs.onConnected([this](lwp3::Hub& hub) { note("connected", hub); });
    hubs.onConnectFailed([this](lwp3::Hub& hub) { note("failed", hub); });
    hubs.onDisconnected([this](lwp3::Hub& hub) { note("disconnected", hub); });
    TEST_ASSERT_TRUE(hubs.begin());
  }

  void note(const char* event, lwp3::Hub& hub) {
    log += std::string(event) + " " + std::to_string(hub.address().bytes[5]) + "; ";
  }
  std::string take() {
    std::string result;
    result.swap(log);
    return result;
  }

  void run(int updates = 1, uint32_t msPerUpdate = 10) {
    for (int i = 0; i < updates; ++i) {
      now += msPerUpdate;
      hubs.update();
    }
  }

  // Hex text of the oldest message that was written, "" if there is none.
  std::string written() {
    if (writtenCount_ >= transport.writes().size()) return "";
    return hex(transport.writes()[writtenCount_++].data);
  }

  // Answers the property requests a hub gets after connecting.
  void answerInit(lwp3::ConnectionId id, int kind = 0x41) {
    TEST_ASSERT_EQUAL_STRING("05 00 01 01 05", written().c_str());
    transport.notify(id, message({0x01, 0x01, 0x06, 'T', 'r', 'a', 'i', 'n'}));
    run();
    TEST_ASSERT_EQUAL_STRING("05 00 01 0B 05", written().c_str());
    transport.notify(id, message({0x01, 0x0B, 0x06, kind}));
    run();
    TEST_ASSERT_EQUAL_STRING("05 00 01 03 05", written().c_str());
    transport.notify(id, message({0x01, 0x03, 0x06, 0x00, 0x00, 0x00, 0x11}));
    run();
    TEST_ASSERT_EQUAL_STRING("05 00 01 06 05", written().c_str());
    transport.notify(id, message({0x01, 0x06, 0x06, 0x64}));
    run();
    TEST_ASSERT_EQUAL_STRING("", written().c_str());
  }

  // Returns a hub that is ready, using connection `id`.
  lwp3::Hub& connect(lwp3::ConnectionId id = 0, uint8_t device = 1) {
    lwp3::Hub* hub = hubs.connect(address(device));
    TEST_ASSERT_NOT_NULL(hub);
    run();
    answerInit(id);
    TEST_ASSERT_TRUE(hub->isReady());
    take();
    return *hub;
  }

 private:
  size_t writtenCount_ = 0;
};

}  // namespace fixture

#define ASSERT_TEXT(expected, actual) \
  TEST_ASSERT_EQUAL_STRING(expected, std::string(actual).c_str())
