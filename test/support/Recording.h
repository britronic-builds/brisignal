// The messages of a real 2 Port Hub (train motor at port 1) and a 2 Port Handset, taken from
// the reports of the SelfTest example in test/fixtures.
#pragma once

#include <stdio.h>
#include <stdlib.h>

#include <string>

#include "HubFixture.h"

namespace fixture {

struct RecordedMessage {
  uint32_t time;
  char device;  // 'H' = hub, 'R' = remote control
  bool received;
  Bytes data;
};

constexpr char kReportBasic[] = "test/fixtures/selftest-core2-basic.txt";
// With the buttons of the remote control, lights, brake and reconnection
constexpr char kReportDevices[] = "test/fixtures/selftest-core2-devices.txt";

inline std::vector<RecordedMessage> loadRecording(const char* path = kReportBasic) {
  // Tests run in the project directory.
  FILE* file = fopen(path, "rb");
  TEST_ASSERT_NOT_NULL_MESSAGE(file, "fixture not found");
  std::vector<RecordedMessage> result;
  char line[600];
  while (fgets(line, sizeof(line), file) != nullptr) {
    unsigned long time;
    char device;
    char direction;
    int position = 0;
    if (sscanf(line, "%lu %c %c %n", &time, &device, &direction, &position) != 3) continue;
    if ((device != 'H' && device != 'R') || (direction != '<' && direction != '>')) continue;
    RecordedMessage message{static_cast<uint32_t>(time), device, direction == '<', {}};
    // strtoul() skips blanks; a CR or LF ends the bytes.
    for (const char* p = line + position;;) {
      char* end;
      const unsigned long value = strtoul(p, &end, 16);
      if (end == p) break;
      message.data.push_back(static_cast<uint8_t>(value));
      p = end;
    }
    result.push_back(message);
  }
  fclose(file);
  return result;
}

// Answers commands with the recorded answers of one of the devices.
class RecordedDevice {
 public:
  RecordedDevice(lwp3::FakeTransport& transport, char device, const char* path = kReportBasic)
      : transport_(transport) {
    for (const RecordedMessage& message : loadRecording(path)) {
      if (message.device == device && message.received) messages_.push_back(message.data);
    }
  }

  // Returns the first recorded answer, or an empty message.
  Bytes answer(const Bytes& command) const {
    const auto port = [&](size_t i) { return command.size() > i ? command[i] : 0; };
    switch (static_cast<lwp3::MessageType>(command[2])) {
      case lwp3::MessageType::HubProperties:
        return find({0x01, port(3), 0x06});
      case lwp3::MessageType::PortInformationRequest:
        return port(4) == 0 ? find({0x45, port(3)}) : find({0x43, port(3), port(4)});
      case lwp3::MessageType::PortModeInformationRequest:
        return find({0x44, port(3), port(4), port(5)});
      case lwp3::MessageType::PortInputFormatSetupSingle:
        return find({0x47, port(3), port(4)});
      case lwp3::MessageType::PortOutputCommand:
        return find({0x82, port(3)});
      default:
        return {};
    }
  }

  // Answers everything that was written since the last call.
  void update() {
    for (; handled_ < transport_.writes().size(); ++handled_) {
      const auto write = transport_.writes()[handled_];
      if (!announced_) {
        announced_ = true;
        for (const Bytes& message : messages_) {
          if (message[2] == 0x04) transport_.notify(write.connection, message);
        }
      }
      const Bytes reply = answer(write.data);
      if (!reply.empty()) transport_.notify(write.connection, reply);
    }
  }

 private:
  // Compares the message type and the first bytes of the payload.
  Bytes find(std::initializer_list<int> start) const {
    const Bytes key = bytes(start);
    for (const Bytes& message : messages_) {
      if (message.size() >= key.size() + 2 &&
          std::equal(key.begin(), key.end(), message.begin() + 2)) {
        return message;
      }
    }
    return {};
  }

  lwp3::FakeTransport& transport_;
  std::vector<Bytes> messages_;
  size_t handled_ = 0;
  bool announced_ = false;
};

}  // namespace fixture
