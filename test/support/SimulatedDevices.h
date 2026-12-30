// A train hub and a remote control for the SelfTest example. They answer according to the
// documentation. This is a model for testing the sequence, not a recording of real devices.
#pragma once

#include "HubFixture.h"

namespace fixture {

struct Faults {
  bool noMotor = false;
  bool motorBlocked = false;  // the current does not rise
  bool motorDoesNotStop = false;
  bool commandsRefused = false;  // output commands are answered with an error
  bool bigEndianFloats = false;
  bool outputMappingFirst = false;
  bool shortAlerts = false;  // 5 bytes, as the sizes in section 3.6. suggest
  bool noAlerts = false;
  bool wrongLength = false;  // one message with an additional byte
  bool ignoresSwitchOff = false;
  bool silent = false;           // answers nothing
  bool noCurrentValues = false;  // nothing about the current sensor is answered
  bool noReverse = false;        // no current when running backwards
  bool brakeIgnored = false;     // accepted without effect
  bool noVoltageValues = false;
  bool nameIsFixed = false;   // the hub ignores a new name
  bool swappedSides = false;  // the remote control reports the other side
  bool noRelease = false;     // a released button is not reported
  bool noButtons = false;     // or nobody presses them
  bool nobodySwitchesOn = false;
  bool sensorAndLight = false;  // the hub also has a colour sensor and a light
};

class SimulatedDevices {
 public:
  SimulatedDevices(lwp3::FakeTransport& transport, const Faults& faults)
      : transport_(transport), faults_(faults) {}

  // Answers everything that was written since the last call.
  void update() {
    for (; handled_ < transport_.writes().size(); ++handled_) {
      const auto write = transport_.writes()[handled_];
      if (write.connection >= kinds_.size()) kinds_.resize(write.connection + 1u);
      answer(write.connection, write.data);
    }
  }

 private:
  struct Device {
    int port;
    int type;
    bool input;
    bool output;
  };

  bool isTrain(lwp3::ConnectionId id) const { return kinds_[id] == 1; }

  std::vector<Device> devices(lwp3::ConnectionId id) const {
    if (!isTrain(id))
      return {{0, 0x37, true, false},
              {1, 0x37, true, false},
              {52, 0x17, false, true},
              {59, 0x14, true, false}};
    std::vector<Device> result = {
        {50, 0x17, false, true}, {59, 0x15, true, false}, {60, 0x14, true, false}};
    if (!faults_.noMotor) result.push_back({0, 0x02, false, true});
    if (faults_.sensorAndLight) {
      result.push_back({1, 0x25, true, false});
      result.push_back({2, 0x08, false, true});
    }
    return result;
  }

  int typeOf(lwp3::ConnectionId id, int port) const {
    for (const Device& device : devices(id)) {
      if (device.port == port) return device.type;
    }
    return 0;
  }

  // Sends the current value of an input.
  void sendValue(lwp3::ConnectionId id, int port) {
    const auto send = [&](const Bytes& reply) { transport_.notify(id, reply); };
    switch (typeOf(id, port)) {
      case 0x14:  // 6000 or 5000 mV, see modeInformation()
        if (faults_.noVoltageValues) return;
        return send(isTrain(id) ? message({0x45, port, 0xB8, 0x0B})
                                : message({0x45, port, 0xC4, 0x09}));
      case 0x15:
        return sendCurrent(id);
      case 0x25:
        return send(message({0x45, port, 0x09, 0x02, 0x10, 0x00}));
      case 0x37:
        return send(message({0x45, port, 0x00}));
      default:
        return;
    }
  }

  Bytes floats(int port, int mode, int type, float min, float max) const {
    Bytes result = message({0x44, port, mode, type});
    uint8_t raw[8];
    lwp3::writeFloat(raw, min);
    lwp3::writeFloat(raw + 4, max);
    for (int i = 0; i < 8; ++i)
      result.push_back(faults_.bigEndianFloats ? raw[(i / 4) * 4 + 3 - i % 4] : raw[i]);
    result[0] = static_cast<uint8_t>(result.size());
    return result;
  }

  int current() const {
    const bool backwards = power_ > 127;
    if (backwards && faults_.noReverse) return 20;
    const bool running = (power_ != 0 && power_ != 127) || faults_.motorDoesNotStop;
    return running && everStarted_ && !faults_.motorBlocked ? 120 : 20;  // raw
  }

  void sendCurrent(lwp3::ConnectionId id) {
    transport_.notify(id, message({0x45, 59, current() & 0xFF, current() >> 8}));
  }

  void answer(lwp3::ConnectionId id, const Bytes& data) {
    if (faults_.silent) return;
    if (faults_.noCurrentValues && isTrain(id) && data[3] == 59 && data[2] != 0x22 &&
        data[4] != 0x01)
      return;
    const auto send = [&](const Bytes& reply) { transport_.notify(id, reply); };
    const int port = data.size() > 3 ? data[3] : 0;
    switch (static_cast<lwp3::MessageType>(data[2])) {
      case lwp3::MessageType::HubProperties:
        if (data[3] == 0x01 && data[4] == 0x01) {  // Set
          if (!faults_.nameIsFixed) name_ = Bytes(data.begin() + 5, data.end());
        } else if (data[4] != 0x05) {  // enables or disables updates
        } else if (data[3] == 0x01 && data.size() == 5 && kinds_[id] != 0) {
          sendName(id);
        } else if (data[3] == 0x01) {
          // The first request after connecting. The order of the connections is not fixed, so
          // the kind is derived from the address the test connects to.
          kinds_[id] = nextKind_(id);
          sendName(id);
          for (const Device& device : devices(id)) send(attached(device.port, device.type));
        } else if (data[3] == 0x0B) {
          send(message({0x01, 0x0B, 0x06, isTrain(id) ? 0x41 : 0x42}));
        } else if (data[3] == 0x03) {
          send(message({0x01, 0x03, 0x06, 0x17, 0x00, 0x00, 0x11}));
        } else if (data[3] == 0x06) {
          send(message({0x01, 0x06, 0x06, 80}));
        } else if (data[3] == 0x02) {
          send(message({0x01, 0x02, 0x06, 0x00}));
        }
        break;
      case lwp3::MessageType::HubActions:
        if (data[3] != 0x01 || faults_.ignoresSwitchOff) break;
        send(message({0x02, 0x30}));
        transport_.dropConnection(id);
        transport_.setSwitchedOn(0, false);  // the train is the first device
        currentSubscribed_ = false;
        break;
      case lwp3::MessageType::HubAlerts:
        if (faults_.noAlerts) {
          send(message({0x05, 0x03, 0x05}));
        } else if (faults_.shortAlerts) {
          send(message({0x03, data[3], 0x04}));
        } else {
          send(message({0x03, data[3], 0x04, 0x00}));
        }
        break;
      case lwp3::MessageType::PortInformationRequest:
        if (data[4] == 0x00) {
          sendValue(id, port);
          if (faults_.wrongLength) {
            Bytes wrong = message({0x45, port, 0, 0});
            wrong.push_back(0);
            send(wrong);
          }
        } else {
          for (const Device& device : devices(id)) {
            if (device.port != port) continue;
            const int modes = 2;
            const int mask = 3;
            send(message({0x43, port, 0x01, device.input ? 2 : 1, modes, device.input ? mask : 0, 0,
                          device.output ? mask : 0, 0}));
          }
        }
        break;
      case lwp3::MessageType::PortModeInformationRequest:
        modeInformation(id, port, data[4], data[5]);
        break;
      case lwp3::MessageType::PortInputFormatSetupSingle: {
        Bytes reply = data;
        reply[2] = 0x47;
        send(reply);
        if (typeOf(id, port) == 0x15) currentSubscribed_ = data[9] != 0;
        if (data[9] != 0) sendValue(id, port);
        break;
      }
      case lwp3::MessageType::PortOutputCommand:
        if (faults_.commandsRefused) {
          send(message({0x05, 0x81, 0x06}));
          break;
        }
        send(message({0x82, port, 0x0A}));
        if (typeOf(id, port) != 0x02) break;  // a light
        if (faults_.brakeIgnored && data[7] == 127) break;
        power_ = data[7];
        everStarted_ = everStarted_ || power_ != 0;
        if (power_ == 0 && stoppedAt == 0) stoppedAt = now;
        if (power_ != 0 && startedAt == 0) startedAt = now;
        if (currentSubscribed_) sendCurrent(id);
        break;
      default:
        TEST_FAIL_MESSAGE("unexpected command");
    }
  }

  void sendName(lwp3::ConnectionId id) {
    Bytes result = message({0x01, 0x01, 0x06});
    const Bytes name = isTrain(id) ? name_ : bytes({'R'});
    result.insert(result.end(), name.begin(), name.end());
    result[0] = static_cast<uint8_t>(result.size());
    transport_.notify(id, result);
  }

  // Ranges of the sensors, 100 for other devices.
  float max(lwp3::ConnectionId id, int port, float current, float hubVoltage,
            float remoteVoltage) const {
    const int type = typeOf(id, port);
    if (type == 0x15) return current;
    if (type == 0x14) return isTrain(id) ? hubVoltage : remoteVoltage;
    return 100;
  }

  void modeInformation(lwp3::ConnectionId id, int port, int mode, int type) {
    const auto send = [&](const Bytes& reply) { transport_.notify(id, reply); };
    bool input = false;
    for (const Device& device : devices(id)) {
      if (device.port == port) input = device.input;
    }
    switch (static_cast<lwp3::ModeInformationType>(type)) {
      case lwp3::ModeInformationType::Raw:
        return send(floats(port, mode, type, 0, max(id, port, 4000, 4000, 3200)));
      case lwp3::ModeInformationType::Percent:
        return send(floats(port, mode, type, 0, 100));
      case lwp3::ModeInformationType::Si:
        return send(floats(port, mode, type, 0, max(id, port, 2000, 8000, 6400)));
      case lwp3::ModeInformationType::Mapping: {
        const bool first = input != faults_.outputMappingFirst;
        return send(message({0x44, port, mode, type, first ? 0x10 : 0, first ? 0 : 0x10}));
      }
      case lwp3::ModeInformationType::ValueFormat:
        return send(message({0x44, port, mode, type, 1, 1, 4, 0}));
      default:
        return send(message({0x44, port, mode, type, 'X'}));
    }
  }

 public:
  // The user presses (or releases) a button of the remote control.
  void press(lwp3::RemoteSide side, lwp3::RemoteButton button) {
    const bool left = (side == lwp3::RemoteSide::Left) != faults_.swappedSides;
    if (faults_.noButtons) return;
    if (button == lwp3::RemoteButton::Released && faults_.noRelease) return;
    for (size_t id = 0; id < kinds_.size(); ++id) {
      if (kinds_[id] != 2) continue;
      transport_.notify(static_cast<lwp3::ConnectionId>(id),
                        message({0x45, left ? 0 : 1, static_cast<int>(button)}));
    }
  }
  void switchTrainOn() {
    if (!faults_.nobodySwitchesOn) transport_.setSwitchedOn(0, true);
  }

  // Returns 1 for the train hub and 2 for the remote control.
  std::function<int(lwp3::ConnectionId)> nextKind_;
  uint32_t startedAt = 0;  // of the motor, for the first time
  uint32_t stoppedAt = 0;

 private:
  lwp3::FakeTransport& transport_;
  Faults faults_;
  size_t handled_ = 0;
  std::vector<int> kinds_;
  Bytes name_ = bytes({'T'});
  int power_ = 0;
  bool everStarted_ = false;
  bool currentSubscribed_ = false;
};

}  // namespace fixture
