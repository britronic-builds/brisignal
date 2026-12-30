// Runs the sequence of the SelfTest example with simulated devices. This proves that the
// example finds faults; it says nothing about the behaviour of real hubs.
#include "../../examples/SelfTest/SelfTestRunner.h"

#include "../../examples/SelfTest/SelfTestRunner.cpp"
#include "../support/SimulatedDevices.h"

using namespace fixture;
using selftest::Outcome;

namespace {

struct TestOutput final : selftest::Output {
  std::vector<std::string> report;
  std::string lastStatus;
  void stepChanged(size_t, const selftest::Step& step) override {
    TEST_ASSERT_TRUE(strlen(step.shortName) <= 12);
  }
  void status(const char* text) override { lastStatus = text; }
  void prompt(const selftest::Prompt& prompt) override {
    current = prompt;
    since = fixture::now;
    if (prompt.kind != selftest::Prompt::Kind::None) ++prompts;
  }
  selftest::Prompt current;
  uint32_t since = 0;
  int prompts = 0;
  void reportLine(const char* text) override { report.push_back(text); }
};

constexpr uint32_t kTick = 10;

struct Run {
  FakeTransport transport;
  HubManager hubs{transport, fixture::clock};
  TestOutput output;
  selftest::Runner runner{hubs, fixture::clock, output};
  SimulatedDevices devices;
  std::function<void(Run&)> onTick;

  explicit Run(const Faults& faults = Faults(), bool train = true, bool remote = true)
      : devices(transport, faults) {
    fixture::now = 1000;
    if (train) transport.addDevice(address(1), "T", manufacturerData(HubKind::TwoPortHub));
    if (remote) transport.addDevice(address(2), "R", manufacturerData(HubKind::Handset));
    devices.nextKind_ = [train, remote](ConnectionId id) {
      if (!train) return 2;
      if (!remote) return 1;
      return id == 1 ? 2 : 1;  // the hub is connected again later
    };
    TEST_ASSERT_TRUE(hubs.begin());
  }

  // Does what the display asks for: presses for 200 ms, one second after the prompt.
  void react() {
    const selftest::Prompt& prompt = output.current;
    const uint32_t waited = fixture::now - output.since;
    if (prompt.kind == selftest::Prompt::Kind::HubButton && waited == 1000) {
      devices.switchTrainOn();
    }
    if (prompt.kind != selftest::Prompt::Kind::RemoteButton) return;
    if (waited % 5000 == 1000) {
      if (wrongPresses > 0) {
        --wrongPresses;
        devices.press(prompt.side, prompt.button == RemoteButton::Plus ? RemoteButton::Minus
                                                                       : RemoteButton::Plus);
      } else {
        devices.press(prompt.side, prompt.button);
      }
    }
    if (waited % 5000 == 1200) devices.press(prompt.side, RemoteButton::Released);
  }
  int wrongPresses = 0;

  Run& execute() {
    runner.start();
    for (int i = 0; i < 100000 && !runner.isFinished(); ++i) {
      fixture::now += kTick;
      hubs.update();
      runner.update();
      devices.update();
      react();
      if (onTick) onTick(*this);
    }
    TEST_ASSERT_TRUE_MESSAGE(runner.isFinished(), output.lastStatus.c_str());
    return *this;
  }
};

// Checks the listed steps; all others have to pass, apart from those for missing devices.
struct Expected {
  selftest::StepId step;
  Outcome outcome;
};

void assertOutcomes(const Run& run, std::initializer_list<Expected> exceptions) {
  for (size_t i = 0; i < selftest::kStepCount; ++i) {
    const bool optional = i == selftest::kColorSensor || i == selftest::kLight;
    Outcome expected = optional ? Outcome::Skip : Outcome::Pass;
    for (const Expected& exception : exceptions) {
      if (exception.step == i) expected = exception.outcome;
    }
    const selftest::Step& step = run.runner.step(i);
    const std::string text = std::string(step.name) + ": " + step.detail;
    TEST_ASSERT_EQUAL_STRING_MESSAGE(selftest::outcomeName(expected),
                                     selftest::outcomeName(step.outcome), text.c_str());
  }
}

}  // namespace

void setUp() {}
void tearDown() {}

static void test_everything_passes() {
  Run run;
  run.execute();
  assertOutcomes(run, {});
  TEST_ASSERT_TRUE(run.runner.isPassed());
  TEST_ASSERT_EQUAL_INT(7, run.output.prompts);
  TEST_ASSERT_EQUAL_STRING("Finished: 25 passed, 0 failed, 2 skipped",
                           run.output.lastStatus.c_str());
  run.runner.printReport();
  TEST_ASSERT_EQUAL_STRING("Result: 25 PASS, 0 FAIL, 2 SKIP", run.output.report[0].c_str());
  TEST_ASSERT_EQUAL_STRING("Messages not recorded: 0", run.output.report.back().c_str());
  bool attachedMessage = false;
  for (const std::string& line : run.output.report) {
    attachedMessage =
        attachedMessage ||
        line.find("H < 0F 00 04 00 01 02 00 00 00 00 10 00 00 00 10") != std::string::npos;
  }
  TEST_ASSERT_TRUE(attachedMessage);
  if (getenv("SELFTEST_PRINT") != nullptr) {
    for (const std::string& line : run.output.report) printf("%s\n", line.c_str());
  }
}

static void test_nothing_found() {
  Run run(Faults(), false, false);
  run.execute();
  TEST_ASSERT_EQUAL_UINT(2, run.runner.count(Outcome::Fail));
  TEST_ASSERT_EQUAL_UINT(selftest::kStepCount - 2, run.runner.count(Outcome::Skip));
}

static void test_no_remote() {
  Run run(Faults(), true, false);
  run.execute();
  assertOutcomes(run, {{selftest::kRemoteFound, Outcome::Fail},
                       {selftest::kRemoteReady, Outcome::Skip},
                       {selftest::kRemoteDevices, Outcome::Skip},
                       {selftest::kRemoteLeft, Outcome::Skip},
                       {selftest::kRemoteRight, Outcome::Skip},
                       {selftest::kStability, Outcome::Fail},
                       {selftest::kDisconnect, Outcome::Skip}});
}

static void test_no_hub() {
  Run run(Faults(), false, true);
  run.execute();
  ASSERT_ENUM(Outcome::Fail, run.runner.step(selftest::kHubFound).outcome);
  ASSERT_ENUM(Outcome::Pass, run.runner.step(selftest::kRemoteReady).outcome);
  ASSERT_ENUM(Outcome::Skip, run.runner.step(selftest::kMotorRuns).outcome);
  ASSERT_ENUM(Outcome::Pass, run.runner.step(selftest::kDisconnect).outcome);
}

static void test_no_motor() {
  Faults faults;
  faults.noMotor = true;
  Run run(faults);
  run.execute();
  assertOutcomes(run, {{selftest::kTrainMotor, Outcome::Fail},
                       {selftest::kMotorRuns, Outcome::Skip},
                       {selftest::kMotorStops, Outcome::Skip},
                       {selftest::kMotorReverse, Outcome::Skip}});
}

static void test_motor_without_current() {
  Faults faults;
  faults.motorBlocked = true;
  Run run(faults);
  run.execute();
  assertOutcomes(run, {{selftest::kMotorRuns, Outcome::Fail},
                       {selftest::kMotorStops, Outcome::Fail},
                       {selftest::kMotorReverse, Outcome::Fail}});
}

static void test_motor_does_not_stop() {
  Faults faults;
  faults.motorDoesNotStop = true;
  Run run(faults);
  run.execute();
  assertOutcomes(
      run, {{selftest::kMotorStops, Outcome::Fail}, {selftest::kMotorReverse, Outcome::Fail}});
}

static void test_current_sensor_does_not_answer() {
  Faults faults;
  faults.noCurrentValues = true;
  Run run(faults);
  run.execute();
  assertOutcomes(run, {{selftest::kMotorRuns, Outcome::Fail},
                       {selftest::kMotorStops, Outcome::Fail},
                       {selftest::kMotorReverse, Outcome::Fail}});
}

static void test_motor_runs_two_seconds() {
  for (const bool silentSensor : {false, true}) {
    Faults faults;
    faults.noCurrentValues = silentSensor;
    Run run(faults);
    // The first stop command counts, not the repetition after a failed measurement.
    uint32_t stoppedAt = 0;
    run.onTick = [&stoppedAt](Run& current) {
      if (stoppedAt == 0) stoppedAt = current.devices.stoppedAt;
    };
    run.execute();
    TEST_ASSERT_UINT32_WITHIN(50, 2000, stoppedAt - run.devices.startedAt);
  }
}

static void test_refused_motor_commands() {
  Faults faults;
  faults.commandsRefused = true;
  Run run(faults);
  run.execute();
  assertOutcomes(run, {{selftest::kMotorRuns, Outcome::Fail},
                       {selftest::kMotorStops, Outcome::Fail},
                       {selftest::kMotorReverse, Outcome::Fail},
                       {selftest::kLed, Outcome::Fail}});
}

static void test_colour_sensor_and_light() {
  Faults faults;
  faults.sensorAndLight = true;
  Run run(faults);
  run.execute();
  assertOutcomes(run, {{selftest::kColorSensor, Outcome::Pass}, {selftest::kLight, Outcome::Pass}});
}

static void test_faults_of_the_device_classes() {
  Faults faults;
  faults.noReverse = true;
  faults.noVoltageValues = true;
  faults.nameIsFixed = true;
  Run run(faults);
  run.execute();
  assertOutcomes(run, {{selftest::kSensorValue, Outcome::Fail},
                       {selftest::kMotorReverse, Outcome::Fail},
                       {selftest::kVoltage, Outcome::Fail},
                       {selftest::kHubName, Outcome::Fail}});
}

static void test_brake_without_effect() {
  Faults faults;
  faults.brakeIgnored = true;
  Run run(faults);
  run.execute();
  assertOutcomes(run, {{selftest::kMotorReverse, Outcome::Fail}});
}

// The connection ends between the last button and switching the hub off.
static void test_hub_lost_before_power_cycle() {
  Run run;
  bool dropped = false;
  run.onTick = [&dropped](Run& current) {
    if (dropped || current.runner.step(selftest::kRemoteRight).outcome != Outcome::Pass) return;
    dropped = true;
    current.transport.dropConnection(0);
  };
  run.execute();
  TEST_ASSERT_TRUE(dropped);
  assertOutcomes(run, {{selftest::kReconnect, Outcome::Skip},
                       {selftest::kStability, Outcome::Fail},
                       {selftest::kSwitchOff, Outcome::Skip}});
}

static void test_name_is_restored() {
  Run run;
  bool changed = false;
  std::string name;
  run.onTick = [&](Run& current) {
    Hub* hub = current.hubs.hubAt(0);
    if (hub == nullptr || hub->kind() != HubKind::TwoPortHub) return;
    name = hub->name();
    changed = changed || name == "LWP3 test";
  };
  run.execute();
  TEST_ASSERT_TRUE(changed);
  TEST_ASSERT_EQUAL_STRING("T", name.c_str());
}

static void test_wrong_button_is_corrected() {
  Run run;
  run.wrongPresses = 2;
  run.execute();
  assertOutcomes(run, {});
}

static void test_wrong_buttons() {
  Run run;
  run.wrongPresses = 3;
  run.execute();
  assertOutcomes(run, {{selftest::kRemoteLeft, Outcome::Fail}});
  TEST_ASSERT_EQUAL_STRING("plus WRONG button received, stop ok, minus ok; left minus",
                           run.runner.step(selftest::kRemoteLeft).detail);
}

static void test_swapped_sides() {
  Faults faults;
  faults.swappedSides = true;
  Run run(faults);
  run.execute();
  assertOutcomes(run,
                 {{selftest::kRemoteLeft, Outcome::Fail}, {selftest::kRemoteRight, Outcome::Fail}});
}

static void test_no_release() {
  Faults faults;
  faults.noRelease = true;
  Run run(faults);
  run.execute();
  assertOutcomes(run,
                 {{selftest::kRemoteLeft, Outcome::Fail}, {selftest::kRemoteRight, Outcome::Fail}});
}

static void test_nobody_presses() {
  Faults faults;
  faults.noButtons = true;
  faults.nobodySwitchesOn = true;
  Run run(faults);
  run.execute();
  assertOutcomes(run, {{selftest::kRemoteLeft, Outcome::Fail},
                       {selftest::kRemoteRight, Outcome::Fail},
                       {selftest::kReconnect, Outcome::Fail},
                       {selftest::kStability, Outcome::Fail},
                       {selftest::kSwitchOff, Outcome::Skip}});
  TEST_ASSERT_EQUAL_INT(2, run.output.prompts);  // gives up after the first button
  ASSERT_ENUM(selftest::Prompt::Kind::None, run.output.current.kind);
}

static void test_wrong_assumptions() {
  Faults faults;
  faults.bigEndianFloats = true;
  faults.outputMappingFirst = true;
  faults.shortAlerts = true;
  faults.wrongLength = true;
  Run run(faults);
  run.execute();
  assertOutcomes(run, {{selftest::kFloatOrder, Outcome::Fail},
                       {selftest::kMappingOrder, Outcome::Fail},
                       {selftest::kAlertFormat, Outcome::Fail},
                       {selftest::kMessageLength, Outcome::Fail}});
}

static void test_alerts_not_supported() {
  Faults faults;
  faults.noAlerts = true;
  Run run(faults);
  run.execute();
  assertOutcomes(run, {{selftest::kAlertFormat, Outcome::Skip}});
}

static void test_hub_stays_connected() {
  Faults faults;
  faults.ignoresSwitchOff = true;
  Run run(faults);
  run.execute();
  assertOutcomes(run,
                 {{selftest::kReconnect, Outcome::Fail}, {selftest::kSwitchOff, Outcome::Fail}});
}

static void test_silent_devices() {
  Faults faults;
  faults.silent = true;
  Run run(faults);
  run.execute();
  ASSERT_ENUM(Outcome::Fail, run.runner.step(selftest::kHubReady).outcome);
  ASSERT_ENUM(Outcome::Fail, run.runner.step(selftest::kRemoteReady).outcome);
  ASSERT_ENUM(Outcome::Fail, run.runner.step(selftest::kStability).outcome);
}

// Drops a connection as soon as the given step is running for a while.
static void dropDuring(Run& run, selftest::StepId step, ConnectionId connection) {
  int ticks = 0;
  run.onTick = [=](Run& current) mutable {
    if (current.runner.step(step).outcome == Outcome::Running && ++ticks == 50) {
      current.transport.dropConnection(connection);
    }
  };
  run.execute();
}

static void test_remote_lost_during_stability_test() {
  Run run;
  dropDuring(run, selftest::kStability, 1);
  assertOutcomes(run,
                 {{selftest::kStability, Outcome::Fail}, {selftest::kDisconnect, Outcome::Skip}});
}

static void test_hub_lost_during_stability_test() {
  Run run;
  dropDuring(run, selftest::kStability, 2);
  assertOutcomes(run,
                 {{selftest::kStability, Outcome::Fail}, {selftest::kSwitchOff, Outcome::Skip}});
}

static void test_hub_lost_while_motor_runs() {
  Run run;
  dropDuring(run, selftest::kMotorRuns, 0);
  assertOutcomes(run, {{selftest::kMotorRuns, Outcome::Fail},
                       {selftest::kMotorStops, Outcome::Skip},
                       {selftest::kMotorReverse, Outcome::Skip},
                       {selftest::kLed, Outcome::Skip},
                       {selftest::kVoltage, Outcome::Skip},
                       {selftest::kHubButton, Outcome::Skip},
                       {selftest::kHubName, Outcome::Skip},
                       {selftest::kRemoteLeft, Outcome::Skip},
                       {selftest::kRemoteRight, Outcome::Skip},
                       {selftest::kReconnect, Outcome::Skip},
                       {selftest::kStability, Outcome::Fail},
                       {selftest::kSwitchOff, Outcome::Skip}});
}

static void test_remote_lost_while_buttons_are_tested() {
  Run run;
  dropDuring(run, selftest::kRemoteLeft, 1);
  assertOutcomes(run, {{selftest::kRemoteLeft, Outcome::Fail},
                       {selftest::kRemoteRight, Outcome::Fail},
                       {selftest::kStability, Outcome::Fail},
                       {selftest::kDisconnect, Outcome::Skip}});
  ASSERT_ENUM(selftest::Prompt::Kind::None, run.output.current.kind);
}

static void test_connection_is_retried() {
  Run run;
  run.transport.setConnectHangs(true);
  int ticks = 0;
  run.onTick = [ticks](Run& current) mutable {
    if (++ticks != 100) return;
    current.transport.setConnectHangs(false);
    current.transport.dropConnection(0);
  };
  run.devices.nextKind_ = [](ConnectionId id) { return id == 2 ? 2 : 1; };
  run.execute();
  assertOutcomes(run, {});
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_everything_passes);
  RUN_TEST(test_nothing_found);
  RUN_TEST(test_no_remote);
  RUN_TEST(test_no_hub);
  RUN_TEST(test_no_motor);
  RUN_TEST(test_motor_without_current);
  RUN_TEST(test_motor_does_not_stop);
  RUN_TEST(test_current_sensor_does_not_answer);
  RUN_TEST(test_motor_runs_two_seconds);
  RUN_TEST(test_refused_motor_commands);
  RUN_TEST(test_colour_sensor_and_light);
  RUN_TEST(test_faults_of_the_device_classes);
  RUN_TEST(test_brake_without_effect);
  RUN_TEST(test_hub_lost_before_power_cycle);
  RUN_TEST(test_name_is_restored);
  RUN_TEST(test_wrong_button_is_corrected);
  RUN_TEST(test_wrong_buttons);
  RUN_TEST(test_swapped_sides);
  RUN_TEST(test_no_release);
  RUN_TEST(test_nobody_presses);
  RUN_TEST(test_remote_lost_while_buttons_are_tested);
  RUN_TEST(test_wrong_assumptions);
  RUN_TEST(test_alerts_not_supported);
  RUN_TEST(test_hub_stays_connected);
  RUN_TEST(test_silent_devices);
  RUN_TEST(test_remote_lost_during_stability_test);
  RUN_TEST(test_hub_lost_during_stability_test);
  RUN_TEST(test_hub_lost_while_motor_runs);
  RUN_TEST(test_connection_is_retried);
  return UNITY_END();
}
