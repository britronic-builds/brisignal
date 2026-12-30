#include "SelfTestRunner.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>

using namespace lwp3;

namespace selftest {

namespace {

// 3.32.1.: percent. Enough to start a train, slow enough to stay on a table.
constexpr int8_t kMotorPower = 50;
constexpr uint32_t kSamplePeriodMs = 100;
constexpr uint32_t kSampleDurationMs = 1200;
constexpr uint32_t kSampleDelayMs = 400;  // until the current has settled
// Assumption: a train motor needs clearly more than this, even without load.
constexpr float kMinCurrentRiseMa = 10;
constexpr float kMinCurrentRiseRaw = 15;  // if the hub does not tell the scale
constexpr uint32_t kSensorTimeoutMs = 6000;
constexpr uint32_t kPollPeriodMs = 5000;
constexpr uint32_t kSwitchOffTimeoutMs = 15000;
constexpr uint32_t kDisconnectTimeoutMs = 10000;
constexpr uint32_t kDeviceTimeoutMs = 8000;
constexpr uint32_t kLedPeriodMs = 1000;  // long enough to see each colour
constexpr uint32_t kReleaseTimeoutMs = 10000;
constexpr uint8_t kMaxWrongPresses = 3;
constexpr uint32_t kPowerDownMs = 4000;  // until the hub is off and its button starts it again

constexpr char kTestName[] = "LWP3 test";

// Six AAA batteries in the hub, four in the remote control.
constexpr int kMinHubMillivolts = 4000;
constexpr int kMaxHubMillivolts = 10000;
constexpr int kMinRemoteMillivolts = 2500;
constexpr int kMaxRemoteMillivolts = 7000;

constexpr RemoteButton kButtons[] = {RemoteButton::Plus, RemoteButton::Stop, RemoteButton::Minus};

constexpr HubAlert kAlerts[] = {HubAlert::LowVoltage, HubAlert::HighCurrent,
                                HubAlert::LowSignalStrength, HubAlert::OverPower};
constexpr size_t kAlertCount = sizeof(kAlerts) / sizeof(kAlerts[0]);

constexpr ModeInformationType kItems[] = {
    ModeInformationType::Name,       ModeInformationType::Raw,    ModeInformationType::Percent,
    ModeInformationType::Si,         ModeInformationType::Symbol, ModeInformationType::Mapping,
    ModeInformationType::ValueFormat};
constexpr size_t kItemCount = sizeof(kItems) / sizeof(kItems[0]);

// Ranges of modes are zero or numbers of a usual size. Read in the wrong byte order, they are
// extremely small or large.
bool isPlausible(float value) {
  const float size = fabsf(value);
  return value == 0 || (size >= 0.001f && size <= 1e7f);
}

float readBigEndian(const uint8_t* p) {
  const uint8_t swapped[] = {p[3], p[2], p[1], p[0]};
  return readFloat(swapped);
}

unsigned long seconds(uint32_t ms) { return (static_cast<unsigned long>(ms) + 999) / 1000; }

}  // namespace

const char* outcomeName(Outcome outcome) {
  switch (outcome) {
    case Outcome::Pending:
      return "PENDING";
    case Outcome::Running:
      return "RUNNING";
    case Outcome::Pass:
      return "PASS";
    case Outcome::Fail:
      return "FAIL";
    case Outcome::Skip:
      return "SKIP";
  }
  return "";
}

Runner::Runner(HubManager& hubs, HubManager::Clock clock, Output& output)
    : hubs_(hubs), clock_(clock), output_(output) {
  static const char* const kNames[kStepCount][2] = {
      {"Hub found", "Hub found"},
      {"Remote control found", "Remote found"},
      {"Hub connected, properties read", "Hub ready"},
      {"Remote control connected, properties read", "Remote ready"},
      {"Built-in devices of the hub", "Hub devices"},
      {"Train motor detected", "Train motor"},
      {"Buttons of the remote control detected", "Remote keys"},
      {"Assumption: floats are little endian", "Float order"},
      {"Assumption: mapping lists input before output", "Mapping"},
      {"Assumption: alerts have 6 bytes", "Alert format"},
      {"Sensor subscription (voltage)", "Sensor value"},
      {"Motor runs (current rises)", "Motor runs"},
      {"Motor stops (current falls)", "Motor stops"},
      {"Both connections stable", "Stability"},
      {"Assumption: length field matches", "Msg length"},
      {"Switching off the hub is noticed", "Switch off"},
      {"Remote control disconnected by the library", "Disconnect"},
      {"Motor runs backwards and brakes (BasicMotor)", "Motor back"},
      {"Light of hub and remote control accepts colours (RgbLight)", "LED colours"},
      {"Battery voltage is plausible (VoltageSensor)", "Battery mV"},
      {"Button of the hub can be read", "Hub button"},
      {"Name of the hub can be changed and restored", "Hub name"},
      {"Buttons on the left side (RemoteButtons)", "Keys left"},
      {"Buttons on the right side (RemoteButtons)", "Keys right"},
      {"Hub reconnects by itself after off and on", "Reconnect"},
      {"Colour and distance sensor (ColorDistanceSensor)", "Colour sens."},
      {"LED light accepts brightness (Light)", "LED light"},
  };
  for (size_t i = 0; i < kStepCount; ++i) {
    steps_[i].name = kNames[i][0];
    steps_[i].shortName = kNames[i][1];
  }
}

size_t Runner::count(Outcome outcome) const {
  size_t result = 0;
  for (const Step& step : steps_) result += step.outcome == outcome ? 1 : 0;
  return result;
}

bool Runner::isPassed() const {
  for (size_t i = 0; i < kStepCount; ++i) {
    const bool optional = i == kColorSensor || i == kLight;
    if (steps_[i].outcome == Outcome::Pass) continue;
    if (!optional || steps_[i].outcome != Outcome::Skip) return false;
  }
  return true;
}

// --- Helpers --------------------------------------------------------------------------------

void Runner::enter(Phase phase) {
  phase_ = phase;
  phaseStart_ = clock_();
}

void Runner::setStep(StepId id, Outcome outcome, const char* format, ...) {
  Step& step = steps_[id];
  // The first result counts.
  if (step.outcome != Outcome::Pending && step.outcome != Outcome::Running) return;
  if (outcome == Outcome::Running && step.outcome == Outcome::Running) return;
  step.outcome = outcome;
  va_list args;
  va_start(args, format);
  vsnprintf(step.detail, sizeof(step.detail), format, args);
  va_end(args);
  output_.stepChanged(id, step);
}

void Runner::setStatus(const char* format, ...) {
  char text[sizeof(status_)];
  va_list args;
  va_start(args, format);
  vsnprintf(text, sizeof(text), format, args);
  va_end(args);
  if (strcmp(text, status_) == 0) return;
  memcpy(status_, text, sizeof(status_));
  output_.status(status_);
}

void Runner::skipPending(StepId first, StepId last, const char* reason) {
  for (int i = first; i <= last; ++i) setStep(static_cast<StepId>(i), Outcome::Skip, "%s", reason);
}

void Runner::skipRemaining(const char* reason) {
  for (int i = 0; i < kStepCount; ++i) {
    if (i == kMessageLength || i == kDisconnect) continue;
    setStep(static_cast<StepId>(i), Outcome::Skip, "%s", reason);
  }
}

void Runner::setPrompt(const Prompt& prompt) {
  if (prompt.kind == Prompt::Kind::None && prompt_.kind == Prompt::Kind::None) return;
  prompt_ = prompt;
  output_.prompt(prompt_);
}

// --- Sequence -------------------------------------------------------------------------------

void Runner::start(const Timing& timing) {
  timing_ = timing;
  testStart_ = clock_();
  hubs_.onDiscovered([this](const Advertisement& advertisement) { onDiscovered(advertisement); });
  hubs_.onConnected([this](Hub& hub) { onConnected(hub); });
  hubs_.onConnectFailed([this](Hub& hub) { onConnectFailed(hub); });
  hubs_.onDisconnected([this](Hub& hub) { onDisconnected(hub); });
  hubs_.onRawMessage([this](Hub& hub, MessageDirection direction, const uint8_t* data,
                            size_t size) { onRawMessage(hub, direction, data, size); });
  setStep(kHubFound, Outcome::Running);
  setStep(kRemoteFound, Outcome::Running);
  // Only wanted in the step that tests it. Everywhere else a lost connection is a fault.
  hubs_.setAutoReconnect(false);
  enter(Phase::Search);
  hubs_.startScan(0);
}

void Runner::update() {
  if (phase_ == Phase::Idle || phase_ == Phase::Finished) return;

  // Every phase between these two needs the hub, unless it is switched off on purpose.
  const bool switchedOff = (phase_ == Phase::PowerOff || phase_ == Phase::PowerOn) &&
                           steps_[kReconnect].outcome != Outcome::Pending;
  if (phase_ > Phase::Search && phase_ < Phase::SwitchOff && !switchedOff && train_ == nullptr) {
    for (int i = 0; i < kStepCount; ++i) {
      if (steps_[i].outcome == Outcome::Running) {
        setStep(static_cast<StepId>(i), Outcome::Fail, "connection to the hub lost");
      }
    }
    setStep(kStability, Outcome::Fail, "connection to the hub lost");
    skipRemaining("connection to the hub lost");
    setPrompt(Prompt());
    hubs_.setAutoReconnect(false);
    enter(Phase::Disconnect);
  }

  switch (phase_) {
    case Phase::Search:
      updateSearch();
      break;
    case Phase::Settle:
      if (elapsed() < timing_.settleMs) break;
      checkDevices();
      setStatus("Reading device information ...");
      setStep(kFloatOrder, Outcome::Running);
      setStep(kMappingOrder, Outcome::Running);
      setStep(kAlertFormat, Outcome::Running);
      enter(Phase::Query);
      break;
    case Phase::Query:
      updateQuery();
      break;
    case Phase::Sensor:
      updateSensor();
      break;
    case Phase::MotorWarning:
    case Phase::MotorSubscribe:
    case Phase::MotorOff:
    case Phase::MotorOn:
    case Phase::MotorStopped:
    case Phase::MotorReverse:
    case Phase::MotorBraked:
      updateMotor();
      break;
    case Phase::Devices:
      updateDevices();
      break;
    case Phase::Buttons:
      updateButtons();
      break;
    case Phase::PowerOff:
    case Phase::PowerOn:
    case Phase::PowerSettle:
      updatePowerCycle();
      break;
    case Phase::Stability:
      updateStability();
      break;
    case Phase::SwitchOff:
      if (train_ == nullptr) {
        setStep(kSwitchOff, Outcome::Pass, "reported after %lu ms, %s",
                static_cast<unsigned long>(elapsed()),
                switchOffAnnounced_ ? "announced by the hub" : "not announced by the hub");
        enter(Phase::Disconnect);
      } else if (elapsed() >= kSwitchOffTimeoutMs) {
        setStep(kSwitchOff, Outcome::Fail, "still connected after %lu s",
                seconds(kSwitchOffTimeoutMs));
        train_->disconnect();
        enter(Phase::Disconnect);
      }
      break;
    case Phase::Disconnect:
      if (steps_[kDisconnect].outcome == Outcome::Pending) {
        if (remote_ == nullptr) {
          setStep(kDisconnect, Outcome::Skip, "remote control not connected");
        } else {
          setStep(kDisconnect, Outcome::Running);
          remote_->disconnect();
        }
      } else if (steps_[kDisconnect].outcome == Outcome::Running) {
        if (remote_ == nullptr) {
          setStep(kDisconnect, Outcome::Pass, "reported after %lu ms",
                  static_cast<unsigned long>(elapsed()));
        } else if (elapsed() >= kDisconnectTimeoutMs) {
          setStep(kDisconnect, Outcome::Fail, "no report within %lu s",
                  seconds(kDisconnectTimeoutMs));
        }
      } else {
        finish();
      }
      break;
    case Phase::Idle:
    case Phase::Finished:
      break;
  }
}

// --- Search and connection ------------------------------------------------------------------

void Runner::onDiscovered(const Advertisement& advertisement) {
  if (phase_ != Phase::Search) return;
  const bool isTrain = advertisement.kind == HubKind::TwoPortHub;
  if (!isTrain && advertisement.kind != HubKind::Handset) return;
  bool& known = isTrain ? trainKnown_ : remoteKnown_;
  BleAddress& address = isTrain ? trainAddress_ : remoteAddress_;
  if (known && address != advertisement.address) return;  // the first one is used
  if (hubs_.connect(advertisement) == nullptr) return;
  known = true;
  address = advertisement.address;

  const uint8_t* a = address.bytes;
  setStep(isTrain ? kHubFound : kRemoteFound, Outcome::Pass,
          "%s \"%s\" %02X:%02X:%02X:%02X:%02X:%02X type %u, %d dBm, data %02X %02X %02X %02X",
          hubKindName(advertisement.kind), advertisement.name, a[0], a[1], a[2], a[3], a[4], a[5],
          address.type, advertisement.rssi, advertisement.data.capabilities,
          advertisement.data.lastNetworkId, advertisement.data.status, advertisement.data.option);
  setStep(isTrain ? kHubReady : kRemoteReady, Outcome::Running);
}

void Runner::onConnected(Hub& hub) {
  const bool isTrain = trainKnown_ && hub.address() == trainAddress_;
  // The library may be faster than the user is asked to switch the hub on.
  const bool reconnected = isTrain && (phase_ == Phase::PowerOff || phase_ == Phase::PowerOn);
  if (phase_ != Phase::Search && !reconnected) {
    hub.disconnect();  // too late
    return;
  }
  if (isTrain) {
    train_ = &hub;
    hub.onAction([this](Hub&, const HubActionMessage& action) {
      if (action.action == HubAction::WillSwitchOff) switchOffAnnounced_ = true;
    });
    checkReady(kHubReady, hub, HubKind::TwoPortHub);
  } else {
    remote_ = &hub;
    checkReady(kRemoteReady, hub, HubKind::Handset);
  }
}

void Runner::onConnectFailed(Hub&) {
  // Restarting the scan reports the device again.
  if (phase_ == Phase::Search) hubs_.startScan(0);
}

void Runner::onDisconnected(Hub& hub) {
  if (&hub == train_) train_ = nullptr;
  if (&hub == remote_) remote_ = nullptr;
  if (phase_ == Phase::Search) hubs_.startScan(0);
}

void Runner::checkReady(StepId id, const Hub& hub, HubKind expected) {
  Version version;
  const bool hasVersion = hub.firmwareVersion(version);
  const bool complete = hub.kind() == expected && hub.name()[0] != '\0' && hasVersion &&
                        hub.batteryLevel() >= 0 && hub.batteryLevel() <= 100;
  setStep(id, complete ? Outcome::Pass : Outcome::Fail,
          "name \"%s\", kind 0x%02X, firmware %u.%u.%02u.%04u%s, battery %d %%", hub.name(),
          static_cast<unsigned>(hub.kind()), version.majorVersion, version.minorVersion,
          version.bugfix, version.build, hasVersion ? "" : " (no answer)", hub.batteryLevel());
}

void Runner::updateSearch() {
  const bool timeout = elapsed() >= timing_.searchMs;
  if ((train_ == nullptr || remote_ == nullptr) && !timeout) {
    const char* what = train_ == nullptr && remote_ == nullptr ? "hub AND remote"
                       : train_ == nullptr                     ? "HUB"
                                                               : "REMOTE";
    setStatus("Press green button: %s (%lu s)", what, seconds(timing_.searchMs - elapsed()));
    return;
  }

  hubs_.stopScan();
  if (timeout) {
    const char* const reason = "not found in time";
    setStep(kHubFound, Outcome::Fail, "%s", reason);
    setStep(kRemoteFound, Outcome::Fail, "%s", reason);
    if (train_ == nullptr)
      setStep(kHubReady, trainKnown_ ? Outcome::Fail : Outcome::Skip, "no connection");
    if (remote_ == nullptr)
      setStep(kRemoteReady, remoteKnown_ ? Outcome::Fail : Outcome::Skip, "no connection");
  }
  if (train_ == nullptr) {
    skipRemaining("hub not connected");
    enter(Phase::Disconnect);
    return;
  }
  setStatus("Waiting for the devices ...");
  enter(Phase::Settle);
}

void Runner::checkDevices() {
  const Port* light = train_->findPort(IoType::RgbLight);
  const Port* voltage = train_->findPort(IoType::Voltage);
  const Port* current = train_->findPort(IoType::Current);
  setStep(
      kHubDevices,
      light != nullptr && voltage != nullptr && current != nullptr ? Outcome::Pass : Outcome::Fail,
      "ports: RGB light %d, voltage %d, current %d, %u devices",
      light != nullptr ? light->id() : -1, voltage != nullptr ? voltage->id() : -1,
      current != nullptr ? current->id() : -1, static_cast<unsigned>(train_->portCount()));

  const Port* motor = train_->findPort(IoType::TrainMotor);
  if (motor != nullptr) {
    setStep(kTrainMotor, Outcome::Pass, "port %u", motor->id());
  } else {
    setStep(kTrainMotor, Outcome::Fail, "no device of type 0x0002, is the motor plugged in?");
  }

  if (remote_ == nullptr) {
    setStep(kRemoteDevices, Outcome::Skip, "remote control not connected");
    return;
  }
  int ports[2] = {-1, -1};
  size_t buttons = 0;
  for (size_t i = 0; i < remote_->portCount(); ++i) {
    const Port& port = *remote_->portAt(i);
    if (port.ioType() != IoType::RemoteButtons) continue;
    if (buttons < 2) ports[buttons] = port.id();
    ++buttons;
  }
  setStep(kRemoteDevices, buttons == 2 ? Outcome::Pass : Outcome::Fail,
          "%u button groups, ports %d and %d, %u devices", static_cast<unsigned>(buttons), ports[0],
          ports[1], static_cast<unsigned>(remote_->portCount()));
}

// --- Device information and open questions --------------------------------------------------

void Runner::updateQuery() {
  // The remote control may disappear without an effect on the hub.
  if (remote_ == nullptr) remoteQuery_.done = true;
  while (alertRequests_ < kAlertCount && train_->queuedCommands() < 4) {
    if (!train_->requestAlert(kAlerts[alertRequests_])) break;
    ++alertRequests_;
  }
  while (!trainQuery_.done && !trainQuery_.waiting && train_->queuedCommands() < 4) {
    trainQuery_.done = !nextQuery(*train_, trainQuery_);
  }
  while (!remoteQuery_.done && !remoteQuery_.waiting && remote_->queuedCommands() < 4) {
    remoteQuery_.done = !nextQuery(*remote_, remoteQuery_);
  }

  const bool idle =
      train_->queuedCommands() == 0 && (remote_ == nullptr || remote_->queuedCommands() == 0);
  const bool complete = trainQuery_.done && remoteQuery_.done && idle;
  if (!complete && elapsed() < timing_.queryMs) return;

  checkVotes(kFloatOrder, floatVotes_, "little endian", "big endian");
  checkVotes(kMappingOrder, mappingVotes_, "input first", "output first");
  checkVotes(kAlertFormat, alertVotes_, "6 bytes", "another size");

  setStatus("Checking the voltage sensor ...");
  setStep(kSensorValue, Outcome::Running);
  Port* voltage = train_->findPort(IoType::Voltage);
  if (voltage != nullptr) {
    voltage->onValue([this](Port&, const ByteView& value) {
      uint16_t number;
      if (value.size == 2 && value.getUInt16(0, number)) {
        sensorValue_ = number;
        sensorAnswered_ = true;
      }
    });
    voltage->setInputFormat(
        0, 1, true, [this](const CommandResult& result) { sensorConfirmed_ = result.ok(); });
    voltage->requestValue();
  }
  enter(Phase::Sensor);
}

bool Runner::nextQuery(Hub& hub, Query& query) {
  Port* port = hub.portAt(query.port);
  if (port == nullptr) return false;
  if (!query.haveInfo) {
    query.waiting = true;
    query.info = PortInformationMessage();
    query.haveInfo = true;
    query.mode = 0;
    query.item = 0;
    return port->requestInformation(PortInformationType::ModeInfo,
                                    [&query](const CommandResult& result) {
                                      query.waiting = false;
                                      if (result.ok())
                                        decodePortInformation(*result.reply, query.info);
                                    });
  }
  // Modes above 15 have no bit in the lists of input and output modes.
  const uint8_t modeCount = query.info.modeCount < 16 ? query.info.modeCount : 16;
  if (query.mode >= modeCount) {
    query.haveInfo = false;
    ++query.port;
    return true;
  }
  const uint8_t mode = query.mode;
  const ModeInformationType item = kItems[query.item];
  if (++query.item == kItemCount) {
    query.item = 0;
    ++query.mode;
  }
  // The answers need query.info, so the next port has to wait for the last one.
  const bool last = query.mode >= modeCount;
  query.waiting = last;
  return port->requestModeInformation(mode, item,
                                      [this, &query, last](const CommandResult& result) {
                                        onModeInformation(result, query);
                                        if (last) query.waiting = false;
                                      });
}

void Runner::onModeInformation(const CommandResult& result, const Query& query) {
  PortModeInformationMessage info;
  if (!result.ok() || decodePortModeInformation(*result.reply, info) != DecodeStatus::Ok) return;

  const uint8_t* data = result.reply->payload.data + 3;
  switch (info.type) {
    case ModeInformationType::Raw:
    case ModeInformationType::Percent:
    case ModeInformationType::Si:
      for (int i = 0; i < 2; ++i) {
        const bool little = isPlausible(readFloat(data + 4 * i));
        const bool big = isPlausible(readBigEndian(data + 4 * i));
        if (little && !big) ++floatVotes_.expected;
        if (big && !little) ++floatVotes_.opposite;
      }
      break;
    case ModeInformationType::Mapping: {
      // Clear only for modes that are either input or output, but not both.
      const bool input = (query.info.inputModes >> info.mode) & 1;
      const bool output = (query.info.outputModes >> info.mode) & 1;
      if (input == output || (data[0] == 0) == (data[1] == 0)) break;
      if ((data[0] != 0) == input) {
        ++mappingVotes_.expected;
      } else {
        ++mappingVotes_.opposite;
      }
      break;
    }
    default:
      break;
  }

  if (train_ == nullptr || &query != &trainQuery_ || info.mode != 0) return;
  const Port* current = train_->findPort(IoType::Current);
  if (current == nullptr || current->id() != info.portId) return;
  if (info.type == ModeInformationType::Raw) currentRawMax_ = info.range.max;
  if (info.type == ModeInformationType::Si) currentSiMax_ = info.range.max;
  if (currentRawMax_ > 0 && currentSiMax_ > 0) currentScale_ = currentSiMax_ / currentRawMax_;
}

void Runner::checkVotes(StepId id, const Votes& votes, const char* expected, const char* opposite) {
  if (votes.expected == 0 && votes.opposite == 0) {
    setStep(id, Outcome::Skip, "no usable answer, see the raw messages");
    return;
  }
  setStep(id, votes.opposite == 0 ? Outcome::Pass : Outcome::Fail, "%s: %u times, %s: %u times",
          expected, votes.expected, opposite, votes.opposite);
}

// --- Sensor ---------------------------------------------------------------------------------

void Runner::updateSensor() {
  Port* voltage = train_->findPort(IoType::Voltage);
  const bool ok = sensorConfirmed_ && sensorAnswered_ && sensorValue_ > 0;
  if (voltage != nullptr && !ok && elapsed() < kSensorTimeoutMs) return;
  if (voltage == nullptr) {
    setStep(kSensorValue, Outcome::Skip, "no voltage sensor");
  } else {
    setStep(kSensorValue, ok ? Outcome::Pass : Outcome::Fail,
            "input format %s, value %s, raw value %u",
            sensorConfirmed_ ? "confirmed" : "NOT confirmed",
            sensorAnswered_ ? "received" : "NOT received", sensorValue_);
    voltage->setInputFormat(0, 1, false);
  }

  if (train_->findPort(IoType::TrainMotor) == nullptr ||
      train_->findPort(IoType::Current) == nullptr) {
    skipPending(kMotorRuns, kMotorStops, "needs train motor and current sensor");
    setStep(kMotorReverse, Outcome::Skip, "needs train motor and current sensor");
    enter(Phase::Devices);
    return;
  }
  enter(Phase::MotorWarning);
}

// --- Motor ----------------------------------------------------------------------------------

void Runner::setMotorPower(int8_t power) {
  Port* port = train_->findPort(IoType::TrainMotor);
  CommandStatus& status = power == kPowerFloat   ? motorOffStatus_
                          : power == kPowerBrake ? motorBrakeStatus_
                          : power < 0            ? motorReverseStatus_
                                                 : motorOnStatus_;
  BasicMotor* motor = port != nullptr ? port->as<BasicMotor>() : nullptr;
  if (motor == nullptr) return;
  const auto callback = [this, &status](const CommandResult& result) { status = result.status; };
  if (power == kPowerFloat) {
    motor->stop(callback);
  } else if (power == kPowerBrake) {
    motor->brake(callback);
  } else {
    motor->setPower(power, callback);
  }
}

// Takes the last value of the subscription. Requests would delay the command that stops the
// motor if the hub did not answer one of them.
void Runner::sampleCurrent() {
  if (currentUpdates_ == 0 || clock_() - lastSample_ < kSamplePeriodMs) return;
  lastSample_ = clock_();
  Average& average = phase_ == Phase::MotorOff       ? currentBefore_
                     : phase_ == Phase::MotorOn      ? currentRunning_
                     : phase_ == Phase::MotorReverse ? currentReverse_
                     : phase_ == Phase::MotorBraked  ? currentBraked_
                                                     : currentAfter_;
  average.add(currentValue_);
}

void Runner::updateMotor() {
  switch (phase_) {
    case Phase::MotorWarning:
      if (elapsed() < timing_.motorWarningMs) {
        setStatus("MOTOR STARTS in %lu s! Hold the train",
                  seconds(timing_.motorWarningMs - elapsed()));
        return;
      }
      setStatus("Measuring the motor current ...");
      setStep(kMotorRuns, Outcome::Running);
      if (Port* current = train_->findPort(IoType::Current)) {
        current->onValue([this](Port&, const ByteView& value) {
          if (value.getUInt16(0, currentValue_)) ++currentUpdates_;
        });
        current->setInputFormat(0, 1, true);
        current->requestValue();
      }
      enter(Phase::MotorSubscribe);
      break;
    case Phase::MotorSubscribe:
      // The queue has to be empty, so that nothing delays the commands for the motor.
      if (train_->queuedCommands() > 0) return;
      enter(Phase::MotorOff);
      break;
    case Phase::MotorOff:
      sampleCurrent();
      if (elapsed() < kSampleDurationMs) return;
      setMotorPower(kMotorPower);
      enter(Phase::MotorOn);
      break;
    case Phase::MotorOn:
      if (elapsed() >= kSampleDelayMs) sampleCurrent();
      if (elapsed() < timing_.motorRunMs) return;
      setStep(kMotorStops, Outcome::Running);
      setMotorPower(kPowerFloat);
      enter(Phase::MotorStopped);
      break;
    case Phase::MotorStopped:
      if (elapsed() < kSampleDelayMs) return;
      if (elapsed() < kSampleDelayMs + kSampleDurationMs) {
        sampleCurrent();
        return;
      }
      if (train_->queuedCommands() > 0) return;
      checkMotor();
      setStep(kMotorReverse, Outcome::Running);
      setMotorPower(-kMotorPower);
      enter(Phase::MotorReverse);
      break;
    case Phase::MotorReverse:
      if (elapsed() >= kSampleDelayMs) sampleCurrent();
      if (elapsed() < timing_.motorRunMs) return;
      setMotorPower(kPowerBrake);
      enter(Phase::MotorBraked);
      break;
    case Phase::MotorBraked:
      if (elapsed() < kSampleDelayMs) return;
      if (elapsed() < kSampleDelayMs + kSampleDurationMs) {
        sampleCurrent();
        return;
      }
      if (train_->queuedCommands() > 0) return;
      checkMotorReverse();
      if (Port* current = train_->findPort(IoType::Current)) current->setInputFormat(0, 1, false);
      enter(Phase::Devices);
      break;
    default:
      break;
  }
}

void Runner::checkMotor() {
  const float scale = currentScale_ > 0 ? currentScale_ : 1;
  const float threshold = currentScale_ > 0 ? kMinCurrentRiseMa : kMinCurrentRiseRaw;
  const char* unit = currentScale_ > 0 ? "mA" : "(raw)";
  const float before = currentBefore_.mean() * scale;
  const float running = currentRunning_.mean() * scale;
  const float after = currentAfter_.mean() * scale;
  const bool measured =
      currentBefore_.count > 0 && currentRunning_.count > 0 && currentAfter_.count > 0;
  const bool rises = measured && running - before >= threshold;
  const bool falls = rises && after - before <= (running - before) / 2;

  setStep(kMotorRuns, motorOnStatus_ == CommandStatus::Ok && rises ? Outcome::Pass : Outcome::Fail,
          "command %s, current off %.1f, on %.1f %s, %u updates", commandStatusName(motorOnStatus_),
          static_cast<double>(before), static_cast<double>(running), unit, currentUpdates_);
  setStep(kMotorStops,
          motorOffStatus_ == CommandStatus::Ok && falls ? Outcome::Pass : Outcome::Fail,
          "command %s, current on %.1f, stopped %.1f %s", commandStatusName(motorOffStatus_),
          static_cast<double>(running), static_cast<double>(after), unit);
  // Once more, in case the command got lost.
  if (motorOffStatus_ != CommandStatus::Ok || !falls) setMotorPower(kPowerFloat);
}

void Runner::checkMotorReverse() {
  const float scale = currentScale_ > 0 ? currentScale_ : 1;
  const float threshold = currentScale_ > 0 ? kMinCurrentRiseMa : kMinCurrentRiseRaw;
  const float before = currentAfter_.mean() * scale;
  const float running = currentReverse_.mean() * scale;
  const float braked = currentBraked_.mean() * scale;
  const bool measured =
      currentAfter_.count > 0 && currentReverse_.count > 0 && currentBraked_.count > 0;
  const bool rises = measured && running - before >= threshold;
  const bool falls = rises && braked - before <= (running - before) / 2;
  const bool accepted =
      motorReverseStatus_ == CommandStatus::Ok && motorBrakeStatus_ == CommandStatus::Ok;
  setStep(kMotorReverse, accepted && falls ? Outcome::Pass : Outcome::Fail,
          "commands %s and %s, current off %.1f, backwards %.1f, braked %.1f %s",
          commandStatusName(motorReverseStatus_), commandStatusName(motorBrakeStatus_),
          static_cast<double>(before), static_cast<double>(running), static_cast<double>(braked),
          currentScale_ > 0 ? "mA" : "(raw)");
  // In any case without power, and once more if the brake command got lost.
  setMotorPower(kPowerFloat);
}

// --- Device classes and hub -----------------------------------------------------------------

CommandCallback Runner::countOk() {
  ++deviceCommands_;
  return [this](const CommandResult& result) { deviceAnswers_ += result.ok() ? 1 : 0; };
}

void Runner::updateDevices() {
  static constexpr StepId kSteps[] = {kLed, kVoltage, kHubButton, kHubName, kColorSensor, kLight};
  if (deviceTest_ == DeviceTest::Done) {
    startButtons();
    return;
  }
  const StepId step = kSteps[static_cast<size_t>(deviceTest_)];
  if (steps_[step].outcome == Outcome::Pending) {
    if (train_->queuedCommands() > 0) return;
    deviceTestStart_ = clock_();
    deviceStage_ = 0;
    deviceCommands_ = 0;
    deviceAnswers_ = 0;
    setStep(step, Outcome::Running);
    setStatus("Testing: %s", steps_[step].name);
  }
  if (!updateDeviceTest(clock_() - deviceTestStart_ >= kDeviceTimeoutMs)) return;
  deviceTest_ = static_cast<DeviceTest>(static_cast<uint8_t>(deviceTest_) + 1);
}

// Each of these tests returns true when it has set its result.
bool Runner::updateDeviceTest(bool timeout) {
  switch (deviceTest_) {
    case DeviceTest::Led:
      return updateLed(timeout);
    case DeviceTest::Voltage:
      return updateVoltage(timeout);
    case DeviceTest::HubButton:
      return updateHubButton(timeout);
    case DeviceTest::HubName:
      return updateHubName(timeout);
    case DeviceTest::ColorSensor:
      return updateColorSensor(timeout);
    case DeviceTest::Light:
      return updateLight(timeout);
    case DeviceTest::Done:
      break;
  }
  return true;
}

bool Runner::updateLed(bool timeout) {
  constexpr uint8_t kColors = 3;
  if (deviceStage_ < kColors) {
    if (clock_() - deviceTestStart_ < deviceStage_ * kLedPeriodMs) return false;
    for (Hub* hub : {train_, remote_}) {
      Port* port = hub != nullptr ? hub->findPort(IoType::RgbLight) : nullptr;
      if (port == nullptr) continue;
      RgbLight& light = *port->as<RgbLight>();
      if (deviceStage_ == 0) light.setColor(Color::Red, countOk());
      if (deviceStage_ == 1) light.setRgb(0, 0, 255, countOk());
      if (deviceStage_ == 2) light.setColor(Color::Green, countOk());
    }
    ++deviceStage_;
    return false;
  }
  const uint8_t expected = remote_ != nullptr ? 2 * kColors : kColors;
  const bool ok = deviceAnswers_ >= expected;
  if (!ok && !timeout) return false;
  setStep(kLed, ok ? Outcome::Pass : Outcome::Fail,
          "%u of %u commands accepted (red, blue as RGB, green; not visible for the test)",
          deviceAnswers_, expected);
  return true;
}

bool Runner::updateVoltage(bool timeout) {
  int millivolts[2] = {-1, -1};
  Hub* const devices[] = {train_, remote_};
  for (size_t i = 0; i < 2; ++i) {
    Port* port = devices[i] != nullptr ? devices[i]->findPort(IoType::Voltage) : nullptr;
    if (port == nullptr) continue;
    VoltageSensor& sensor = *port->as<VoltageSensor>();
    if (deviceStage_ == 0) sensor.onVoltage(nullptr);
    millivolts[i] = sensor.millivolts();
  }
  deviceStage_ = 1;
  if ((millivolts[0] < 0 || (remote_ != nullptr && millivolts[1] < 0)) && !timeout) return false;
  const bool hubOk = millivolts[0] >= kMinHubMillivolts && millivolts[0] <= kMaxHubMillivolts;
  const bool remoteOk =
      millivolts[1] >= kMinRemoteMillivolts && millivolts[1] <= kMaxRemoteMillivolts;
  setStep(kVoltage, hubOk && (remote_ == nullptr || remoteOk) ? Outcome::Pass : Outcome::Fail,
          "hub %d mV, remote control %d mV (-1 = no value)", millivolts[0], millivolts[1]);
  for (Hub* hub : devices) {
    Port* port = hub != nullptr ? hub->findPort(IoType::Voltage) : nullptr;
    if (port != nullptr) port->setInputFormat(0, 1, false);
  }
  return true;
}

bool Runner::updateHubButton(bool timeout) {
  if (deviceStage_ == 0) {
    deviceStage_ = 1;
    train_->requestProperty(HubProperty::Button, countOk());
  }
  if (deviceAnswers_ == 0 && !timeout && train_->queuedCommands() > 0) return false;
  setStep(kHubButton,
          deviceAnswers_ > 0 && !train_->isButtonPressed() ? Outcome::Pass : Outcome::Fail,
          "%s, %s", deviceAnswers_ > 0 ? "answered" : "no answer",
          train_->isButtonPressed() ? "pressed" : "not pressed");
  return true;
}

bool Runner::updateHubName(bool timeout) {
  if (deviceStage_ == 0) {
    snprintf(hubName_, sizeof(hubName_), "%s", train_->name());
    if (hubName_[0] == '\0') {
      setStep(kHubName, Outcome::Skip, "the name of the hub is not known");
      return true;
    }
    train_->setName(kTestName, countOk());
    deviceStage_ = 1;
    return false;
  }
  if (train_->queuedCommands() > 0 && !timeout) return false;
  if (deviceStage_ == 1) {
    nameChanged_ = deviceAnswers_ == 1 && strcmp(train_->name(), kTestName) == 0;
  } else {
    nameRestored_ = strcmp(train_->name(), hubName_) == 0;
  }
  // The original name is written up to three times.
  if (!nameRestored_ && deviceStage_ < 4 && !timeout) {
    train_->setName(hubName_, countOk());
    ++deviceStage_;
    return false;
  }
  setStep(kHubName, nameChanged_ && nameRestored_ ? Outcome::Pass : Outcome::Fail,
          "\"%s\" -> \"%s\" %s, original name %s", hubName_, kTestName,
          nameChanged_ ? "ok" : "FAILED", nameRestored_ ? "restored" : "NOT restored");
  return true;
}

bool Runner::updateColorSensor(bool timeout) {
  Port* port = train_->findPort(IoType::VisionSensor);
  if (port == nullptr) {
    setStep(kColorSensor, Outcome::Skip, "no such device at the hub");
    return true;
  }
  ColorDistanceSensor& sensor = *port->as<ColorDistanceSensor>();
  if (deviceStage_ == 0) {
    deviceStage_ = 1;
    sensor.onColor(nullptr);
  }
  if (sensor.distance() < 0 && !timeout) return false;
  setStep(kColorSensor, sensor.distance() >= 0 ? Outcome::Pass : Outcome::Fail,
          "colour %u, distance %d mm (-1 = no value)", static_cast<unsigned>(sensor.color()),
          sensor.distance());
  port->setInputFormat(0, 1, false);
  return true;
}

bool Runner::updateLight(bool timeout) {
  Port* port = train_->findPort(IoType::Light);
  if (port == nullptr) {
    setStep(kLight, Outcome::Skip, "no such device at the hub");
    return true;
  }
  if (deviceStage_ < 2) {
    if (clock_() - deviceTestStart_ < deviceStage_ * kLedPeriodMs) return false;
    port->as<Light>()->setBrightness(deviceStage_ == 0 ? 100 : 0, countOk());
    ++deviceStage_;
    return false;
  }
  if (deviceAnswers_ < 2 && !timeout) return false;
  setStep(kLight, deviceAnswers_ == 2 ? Outcome::Pass : Outcome::Fail,
          "%u of 2 commands accepted (100 %%, 0 %%)", deviceAnswers_);
  return true;
}

// --- Buttons of the remote control ----------------------------------------------------------

void Runner::startButtons() {
  enter(Phase::Buttons);
  size_t sides = 0;
  for (size_t i = 0; remote_ != nullptr && i < remote_->portCount(); ++i) {
    RemoteButtons* buttons = remote_->portAt(i)->as<RemoteButtons>();
    if (buttons == nullptr) continue;
    ++sides;
    buttons->onButton([this](RemoteButtons& source, RemoteButton button) {
      onRemoteButton(source.side(), button);
    });
  }
  if (sides != 2) {
    skipPending(kRemoteLeft, kRemoteRight, "remote control or its buttons not available");
    enter(Phase::PowerOff);
    return;
  }
  setStep(kRemoteLeft, Outcome::Running);
  promptButton();
}

void Runner::promptButton() {
  waitingForRelease_ = false;
  wrongPresses_ = 0;
  pressStart_ = clock_();
  Prompt prompt;
  prompt.kind = Prompt::Kind::RemoteButton;
  prompt.side = pressIndex_ < 3 ? RemoteSide::Left : RemoteSide::Right;
  prompt.button = kButtons[pressIndex_ % 3];
  prompt.number = static_cast<uint8_t>(pressIndex_ + 1);
  prompt.count = kPressCount;
  setPrompt(prompt);
}

void Runner::onRemoteButton(RemoteSide side, RemoteButton button) {
  if (phase_ != Phase::Buttons || pressIndex_ >= kPressCount) return;
  ++buttonEvents_;
  if (button == RemoteButton::Released) {
    if (waitingForRelease_ && side == prompt_.side) endPress(Press::Ok);
    return;
  }
  if (waitingForRelease_) return;
  if (side == prompt_.side && button == prompt_.button) {
    waitingForRelease_ = true;
    pressStart_ = clock_();
    return;
  }
  snprintf(lastWrong_, sizeof(lastWrong_), "%s %s", remoteSideName(side), remoteButtonName(button));
  if (++wrongPresses_ >= kMaxWrongPresses) endPress(Press::Wrong);
}

void Runner::endPress(Press result) {
  presses_[pressIndex_++] = result;
  if (pressIndex_ == 3) setStep(kRemoteRight, Outcome::Running);
  if (pressIndex_ < kPressCount) promptButton();
}

void Runner::updateButtons() {
  if (remote_ == nullptr) {
    setStep(kRemoteLeft, Outcome::Fail, "connection to the remote control lost");
    setStep(kRemoteRight, Outcome::Fail, "connection to the remote control lost");
    pressIndex_ = kPressCount;
  }
  if (pressIndex_ >= kPressCount) {
    finishButtons();
    return;
  }
  const uint32_t waited = clock_() - pressStart_;
  if (waitingForRelease_) {
    setStatus("OK! Now release the button");
    if (waited >= kReleaseTimeoutMs) endPress(Press::NoRelease);
    return;
  }
  if (waited >= timing_.buttonMs) {
    // Nobody there, or no values at all: do not ask for the other buttons.
    if (buttonEvents_ == 0) pressIndex_ = kPressCount;
    if (pressIndex_ < kPressCount) endPress(Press::Missing);
    return;
  }
  const unsigned long left = seconds(timing_.buttonMs - waited);
  if (wrongPresses_ > 0) {
    setStatus("That was %s. Please press the button shown above (%lu s)", lastWrong_, left);
  } else {
    setStatus("Press this button of the remote control (%lu s)", left);
  }
}

void Runner::describePresses(uint8_t first, char* text, size_t size) const {
  static const char* const kTexts[] = {"NOT received", "ok", "ok, but NOT its release",
                                       "WRONG button received"};
  snprintf(text, size, "%s %s, %s %s, %s %s", remoteButtonName(kButtons[0]),
           kTexts[static_cast<size_t>(presses_[first])], remoteButtonName(kButtons[1]),
           kTexts[static_cast<size_t>(presses_[first + 1])], remoteButtonName(kButtons[2]),
           kTexts[static_cast<size_t>(presses_[first + 2])]);
}

void Runner::finishButtons() {
  setPrompt(Prompt());
  for (uint8_t side = 0; side < 2; ++side) {
    const uint8_t first = static_cast<uint8_t>(3 * side);
    bool ok = true;
    for (uint8_t i = 0; i < 3; ++i) ok = ok && presses_[first + i] == Press::Ok;
    char text[100];
    describePresses(first, text, sizeof(text));
    setStep(side == 0 ? kRemoteLeft : kRemoteRight, ok ? Outcome::Pass : Outcome::Fail, "%s%s%s",
            text, !ok && lastWrong_[0] != '\0' ? "; " : "", ok ? "" : lastWrong_);
  }
  for (size_t i = 0; remote_ != nullptr && i < remote_->portCount(); ++i) {
    Port& port = *remote_->portAt(i);
    if (port.ioType() == IoType::RemoteButtons) port.setInputFormat(0, 1, false);
  }
  enter(Phase::PowerOff);
}

// --- Hub off and on -------------------------------------------------------------------------

void Runner::updatePowerCycle() {
  if (phase_ == Phase::PowerOff) {
    if (steps_[kReconnect].outcome == Outcome::Pending) {
      setStep(kReconnect, Outcome::Running);
      setStatus("Switching the hub off. Please wait ...");
      hubs_.setAutoReconnect(true);
      train_->switchOff();
    }
    if (train_ == nullptr) {
      enter(Phase::PowerOn);
    } else if (elapsed() >= kSwitchOffTimeoutMs) {
      setStep(kReconnect, Outcome::Fail, "the hub does not switch off");
      hubs_.setAutoReconnect(false);
      enter(Phase::Stability);
    }
    return;
  }

  if (phase_ == Phase::PowerOn) {
    if (train_ != nullptr) {
      setPrompt(Prompt());
      setStatus("The hub is back. Reading its devices ...");
      reconnectMs_ = elapsed();
      enter(Phase::PowerSettle);
    } else if (elapsed() >= kPowerDownMs + timing_.powerOnMs) {
      setPrompt(Prompt());
      setStep(kReconnect, Outcome::Fail, "no connection within %lu s",
              seconds(kPowerDownMs + timing_.powerOnMs));
      setStep(kStability, Outcome::Fail, "hub not connected");
      skipRemaining("hub not connected");
      hubs_.setAutoReconnect(false);
      enter(Phase::Disconnect);
    } else if (elapsed() >= kPowerDownMs) {
      if (prompt_.kind == Prompt::Kind::None) {
        Prompt prompt;
        prompt.kind = Prompt::Kind::HubButton;
        setPrompt(prompt);
      }
      setStatus("Switch the hub on: press its green button once (%lu s)",
                seconds(kPowerDownMs + timing_.powerOnMs - elapsed()));
    }
    return;
  }

  if (elapsed() < timing_.settleMs) return;
  const bool hadMotor = steps_[kTrainMotor].outcome == Outcome::Pass;
  const bool hasMotor = train_->findPort(IoType::TrainMotor) != nullptr;
  setStep(kReconnect, hasMotor || !hadMotor ? Outcome::Pass : Outcome::Fail,
          "connected again %lu s after it was switched off, %u devices, motor %s",
          seconds(reconnectMs_), static_cast<unsigned>(train_->portCount()),
          hasMotor ? "found" : "not found");
  hubs_.setAutoReconnect(false);
  switchOffAnnounced_ = false;
  enter(Phase::Stability);
}

// --- Stability and end ----------------------------------------------------------------------

void Runner::updateStability() {
  if (remote_ != nullptr) {
    setStep(kStability, Outcome::Running);
  } else if (polls_[1] == 0) {
    setStep(kStability, Outcome::Fail, "remote control not connected");
  } else {
    setStep(kStability, Outcome::Fail, "connection to the remote control lost after %lu s",
            seconds(elapsed()));
  }

  if (steps_[kStability].outcome == Outcome::Running && elapsed() < timing_.stabilityMs) {
    const unsigned long left = seconds(timing_.stabilityMs - elapsed());
    setStatus("Stability test, %lu:%02lu left", left / 60, left % 60);
    if (polls_[0] > 0 && clock_() - lastPoll_ < kPollPeriodMs) return;
    lastPoll_ = clock_();
    Hub* const devices[] = {train_, remote_};
    for (size_t i = 0; i < 2; ++i) {
      ++polls_[i];
      devices[i]->requestProperty(HubProperty::BatteryVoltage,
                                  [this, i](const CommandResult& result) {
                                    if (result.ok()) ++answers_[i];
                                  });
    }
    return;
  }

  if (steps_[kStability].outcome == Outcome::Running) {
    // The answer to the last question may be missing without a fault.
    if ((train_->queuedCommands() > 0 || remote_->queuedCommands() > 0) &&
        elapsed() < timing_.stabilityMs + 2 * Hub::kCommandTimeoutMs) {
      return;
    }
    const bool ok = answers_[0] * 20 >= polls_[0] * 19 && answers_[1] * 20 >= polls_[1] * 19;
    setStep(kStability, ok ? Outcome::Pass : Outcome::Fail,
            "%lu s, answers: hub %u of %u, remote %u of %u", seconds(timing_.stabilityMs),
            answers_[0], polls_[0], answers_[1], polls_[1]);
  }

  setStatus("Switching off the hub ...");
  setStep(kSwitchOff, Outcome::Running);
  train_->switchOff();
  enter(Phase::SwitchOff);
}

void Runner::finish() {
  setStep(kMessageLength,
          receivedCount_ == 0  ? Outcome::Skip
          : invalidCount_ == 0 ? Outcome::Pass
                               : Outcome::Fail,
          "%lu of %lu messages have a wrong length", static_cast<unsigned long>(invalidCount_),
          static_cast<unsigned long>(receivedCount_));
  enter(Phase::Finished);
  setStatus(
      "Finished: %u passed, %u failed, %u skipped", static_cast<unsigned>(count(Outcome::Pass)),
      static_cast<unsigned>(count(Outcome::Fail)), static_cast<unsigned>(count(Outcome::Skip)));
}

// --- Messages and report --------------------------------------------------------------------

void Runner::onRawMessage(Hub& hub, MessageDirection direction, const uint8_t* data, size_t size) {
  const char device = hub.address() == trainAddress_ ? 'H' : 'R';
  MessageView view;
  bool valid = true;
  if (direction == MessageDirection::Received) {
    ++receivedCount_;
    valid = parseMessage(data, size, view) == DecodeStatus::Ok;
    if (!valid) ++invalidCount_;
    // 3.6.: an update is alert type, operation and, according to 3.6.4., the status.
    if (valid && view.type == MessageType::HubAlerts && view.payload.size >= 2 &&
        view.payload.data[1] == static_cast<uint8_t>(HubAlertOperation::Update)) {
      if (size == 6) {
        ++alertVotes_.expected;
      } else {
        ++alertVotes_.opposite;
      }
    }
  }
  // The questions of the stability test would fill the log.
  const bool isPoll = phase_ == Phase::Stability && size > 3 &&
                      data[2] == static_cast<uint8_t>(MessageType::HubProperties);
  if (!valid || !isPoll) record(device, direction, data, size);
}

void Runner::record(char device, MessageDirection direction, const uint8_t* data, size_t size) {
  if (size > 0xFF || logSize_ + kLogHeaderSize + size > kLogCapacity) {
    ++notRecorded_;
    return;
  }
  uint8_t* entry = log_ + logSize_;
  writeUInt32(entry, clock_() - testStart_);
  entry[4] = static_cast<uint8_t>(device);
  entry[5] = direction == MessageDirection::Received ? '<' : '>';
  entry[6] = static_cast<uint8_t>(size);
  if (size > 0) memcpy(entry + kLogHeaderSize, data, size);
  logSize_ += kLogHeaderSize + size;
}

void Runner::printReport() {
  // Large enough for the longest recorded message.
  static char line[24 + 3 * 0xFF];
  snprintf(line, sizeof(line), "Result: %u PASS, %u FAIL, %u SKIP",
           static_cast<unsigned>(count(Outcome::Pass)), static_cast<unsigned>(count(Outcome::Fail)),
           static_cast<unsigned>(count(Outcome::Skip)));
  output_.reportLine(line);
  for (size_t i = 0; i < kStepCount; ++i) {
    snprintf(line, sizeof(line), "%2u %s  %s: %s", static_cast<unsigned>(i + 1),
             outcomeName(steps_[i].outcome), steps_[i].name, steps_[i].detail);
    output_.reportLine(line);
  }
  output_.reportLine("Messages: ms, H = hub / R = remote control, < received / > sent, bytes");
  for (size_t position = 0; position < logSize_;) {
    const uint8_t* entry = log_ + position;
    const size_t size = entry[6];
    const int length = snprintf(line, sizeof(line), "%lu %c %c ",
                                static_cast<unsigned long>(readUInt32(entry)), entry[4], entry[5]);
    formatHex(entry + kLogHeaderSize, size, line + length,
              sizeof(line) - static_cast<size_t>(length));
    output_.reportLine(line);
    position += kLogHeaderSize + size;
  }
  snprintf(line, sizeof(line), "Messages not recorded: %lu",
           static_cast<unsigned long>(notRecorded_));
  output_.reportLine(line);
}

}  // namespace selftest
