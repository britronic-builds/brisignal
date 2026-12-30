// Test sequence of the SelfTest example. Independent of Arduino, so that the sequence itself is
// tested on the host with a simulated hub (test/test_self_test).
#pragma once

#include <BriSignal.h>

namespace selftest {

enum class Outcome : uint8_t { Pending, Running, Pass, Fail, Skip };

const char* outcomeName(Outcome outcome);

enum StepId : uint8_t {
  kHubFound,
  kRemoteFound,
  kHubReady,
  kRemoteReady,
  kHubDevices,
  kTrainMotor,
  kRemoteDevices,
  kFloatOrder,
  kMappingOrder,
  kAlertFormat,
  kSensorValue,
  kMotorRuns,
  kMotorStops,
  kStability,
  kMessageLength,
  kSwitchOff,
  kDisconnect,
  kMotorReverse,
  kLed,
  kVoltage,
  kHubButton,
  kHubName,
  kRemoteLeft,
  kRemoteRight,
  kReconnect,
  kColorSensor,  // skipped if there is no such device
  kLight,        // skipped if there is no such device
  kStepCount
};

struct Step {
  const char* name;       // for the report
  const char* shortName;  // for the display, at most 12 characters
  Outcome outcome = Outcome::Pending;
  char detail[120] = {};  // the reason, with measured values
};

// A button the user has to press now.
struct Prompt {
  enum class Kind : uint8_t { None, RemoteButton, HubButton };
  Kind kind = Kind::None;
  // Only for the remote control
  lwp3::RemoteSide side{};
  lwp3::RemoteButton button{};
  uint8_t number = 0;  // from 1
  uint8_t count = 0;
};

// Receives the progress and the report.
class Output {
 public:
  virtual void stepChanged(size_t index, const Step& step) = 0;
  // What happens at the moment or what the user has to do.
  virtual void status(const char* text) = 0;
  // Called when the button to press changes; Kind::None = nothing to do.
  virtual void prompt(const Prompt& prompt) = 0;
  virtual void reportLine(const char* text) = 0;

 protected:
  ~Output() = default;
};

struct Timing {
  uint32_t searchMs = 120000;      // for both devices together
  uint32_t settleMs = 1500;        // for the Attached I/O messages
  uint32_t queryMs = 120000;       // upper limit
  uint32_t motorWarningMs = 8000;  // before the motor starts
  uint32_t motorRunMs = 2000;
  uint32_t buttonMs = 90000;    // for each button of the remote control
  uint32_t powerOnMs = 180000;  // to switch the hub on again
  uint32_t stabilityMs = 300000;
};

class Runner {
 public:
  Runner(lwp3::HubManager& hubs, lwp3::HubManager::Clock clock, Output& output);

  // Sets the callbacks of the HubManager and starts. begin() has to be called before.
  void start(const Timing& timing = Timing());
  // To be called after HubManager::update().
  void update();

  bool isFinished() const { return phase_ == Phase::Finished; }
  const Step& step(size_t index) const { return steps_[index]; }
  size_t count(Outcome outcome) const;
  // Every step passed, apart from those for devices that are not available.
  bool isPassed() const;
  void printReport();

 private:
  enum class Phase : uint8_t {
    Idle,
    Search,
    Settle,
    Query,
    Sensor,
    MotorWarning,
    MotorSubscribe,
    MotorOff,
    MotorOn,
    MotorStopped,
    MotorReverse,
    MotorBraked,
    Devices,
    Buttons,
    PowerOff,
    PowerOn,
    PowerSettle,
    Stability,
    SwitchOff,
    Disconnect,
    Finished
  };

  // Evidence for one of the open questions about the message format.
  struct Votes {
    uint16_t expected = 0;
    uint16_t opposite = 0;
  };

  struct Average {
    uint32_t sum = 0;
    uint16_t count = 0;
    void add(uint16_t value) {
      sum += value;
      ++count;
    }
    float mean() const { return count > 0 ? static_cast<float>(sum) / count : 0; }
  };

  struct Query {
    size_t port = 0;
    uint8_t mode = 0;
    uint8_t item = 0;
    bool waiting = false;
    bool haveInfo = false;
    lwp3::PortInformationMessage info;
    bool done = false;
  };

  // Tests of the Phase::Devices, one after the other.
  enum class DeviceTest : uint8_t { Led, Voltage, HubButton, HubName, ColorSensor, Light, Done };

  enum class Press : uint8_t { Missing, Ok, NoRelease, Wrong };
  static constexpr uint8_t kPressCount = 6;

  void enter(Phase phase);
  uint32_t elapsed() const { return clock_() - phaseStart_; }
  void setStep(StepId id, Outcome outcome) { setStep(id, outcome, "%s", ""); }
  void setStep(StepId id, Outcome outcome, const char* format, ...)
      __attribute__((format(printf, 4, 5)));
  void setStatus(const char* format, ...) __attribute__((format(printf, 2, 3)));
  void setPrompt(const Prompt& prompt);
  void skipPending(StepId first, StepId last, const char* reason);
  // Everything but the steps that do not need the hub.
  void skipRemaining(const char* reason);

  void onDiscovered(const lwp3::Advertisement& advertisement);
  void onConnected(lwp3::Hub& hub);
  void onConnectFailed(lwp3::Hub& hub);
  void onDisconnected(lwp3::Hub& hub);
  void onRawMessage(lwp3::Hub& hub, lwp3::MessageDirection direction, const uint8_t* data,
                    size_t size);

  void updateSearch();
  void checkReady(StepId id, const lwp3::Hub& hub, lwp3::HubKind expected);
  void checkDevices();
  void updateQuery();
  bool nextQuery(lwp3::Hub& hub, Query& query);
  void onModeInformation(const lwp3::CommandResult& result, const Query& query);
  void checkVotes(StepId id, const Votes& votes, const char* expected, const char* opposite);
  void updateSensor();
  void updateMotor();
  // Power in percent, 0 = coast, kPowerBrake = brake
  void setMotorPower(int8_t power);
  void sampleCurrent();
  void checkMotor();
  void checkMotorReverse();
  void updateDevices();
  bool updateDeviceTest(bool timeout);
  bool updateLed(bool timeout);
  bool updateVoltage(bool timeout);
  bool updateHubButton(bool timeout);
  bool updateHubName(bool timeout);
  bool updateColorSensor(bool timeout);
  bool updateLight(bool timeout);
  lwp3::CommandCallback countOk();
  void startButtons();
  void promptButton();
  void onRemoteButton(lwp3::RemoteSide side, lwp3::RemoteButton button);
  void endPress(Press result);
  void updateButtons();
  void finishButtons();
  void describePresses(uint8_t first, char* text, size_t size) const;
  void updatePowerCycle();
  void updateStability();
  void finish();

  void record(char device, lwp3::MessageDirection direction, const uint8_t* data, size_t size);

  lwp3::HubManager& hubs_;
  lwp3::HubManager::Clock clock_;
  Output& output_;
  Timing timing_;
  Phase phase_ = Phase::Idle;
  uint32_t phaseStart_ = 0;
  uint32_t testStart_ = 0;
  Step steps_[kStepCount];
  char status_[80] = {};

  lwp3::Hub* train_ = nullptr;   // while it is connected
  lwp3::Hub* remote_ = nullptr;  // while it is connected
  lwp3::BleAddress trainAddress_;
  lwp3::BleAddress remoteAddress_;
  bool trainKnown_ = false;
  bool remoteKnown_ = false;

  Query trainQuery_;
  Query remoteQuery_;
  uint8_t alertRequests_ = 0;
  Votes floatVotes_;
  Votes mappingVotes_;
  Votes alertVotes_;

  bool sensorConfirmed_ = false;
  bool sensorAnswered_ = false;
  uint16_t sensorValue_ = 0;

  float currentScale_ = 0;  // mA per step, 0 = unknown
  float currentRawMax_ = 0;
  float currentSiMax_ = 0;
  uint16_t currentValue_ = 0;  // last value the hub sent
  uint16_t currentUpdates_ = 0;
  uint32_t lastSample_ = 0;
  lwp3::CommandStatus motorOnStatus_ = lwp3::CommandStatus::Timeout;
  lwp3::CommandStatus motorOffStatus_ = lwp3::CommandStatus::Timeout;
  Average currentBefore_;
  Average currentRunning_;
  Average currentAfter_;
  Average currentReverse_;
  Average currentBraked_;
  lwp3::CommandStatus motorReverseStatus_ = lwp3::CommandStatus::Timeout;
  lwp3::CommandStatus motorBrakeStatus_ = lwp3::CommandStatus::Timeout;

  DeviceTest deviceTest_ = DeviceTest::Led;
  uint32_t deviceTestStart_ = 0;
  uint8_t deviceStage_ = 0;
  uint8_t deviceCommands_ = 0;  // sent in this test
  uint8_t deviceAnswers_ = 0;   // of these, accepted
  char hubName_[lwp3::kMaxHubNameLength + 1] = {};
  bool nameChanged_ = false;
  bool nameRestored_ = false;

  Prompt prompt_;
  uint8_t pressIndex_ = 0;
  Press presses_[kPressCount] = {};
  bool waitingForRelease_ = false;
  uint32_t pressStart_ = 0;  // of the prompt, then of the press
  uint8_t wrongPresses_ = 0;
  uint16_t buttonEvents_ = 0;
  char lastWrong_[24] = {};  // e.g. "right minus"

  uint32_t lastPoll_ = 0;
  uint16_t polls_[2] = {};
  uint16_t answers_[2] = {};

  uint32_t reconnectMs_ = 0;  // from switching the hub off until it was ready again
  bool switchOffAnnounced_ = false;

  uint32_t receivedCount_ = 0;
  uint32_t invalidCount_ = 0;

  // Messages for the report: time (4 bytes), device, direction, size, bytes.
  static constexpr size_t kLogCapacity = 16384;
  static constexpr size_t kLogHeaderSize = 7;
  uint8_t log_[kLogCapacity];
  size_t logSize_ = 0;
  uint32_t notRecorded_ = 0;
};

}  // namespace selftest
