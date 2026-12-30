// Decodes the messages of real devices, see support/Recording.h.
#include "../support/Recording.h"

#include <map>

using namespace lwp3;
using namespace fixture;

void setUp() {}
void tearDown() {}

namespace {

// Everything the devices told about their modes.
struct Mode {
  std::string name, symbol;
  ValueRange raw, percent, si;
  uint8_t inputMapping = 0, outputMapping = 0;
  ValueFormat format;
  int answers = 0;
};

struct Expected {
  char device;
  uint8_t port;
  uint8_t mode;
  const char* name;
  float rawMin, rawMax;
  float siMin, siMax;
  const char* symbol;
  uint8_t inputMapping, outputMapping;
  uint8_t datasets;
  DatasetType type;
};

constexpr Expected kModes[] = {
    {'H', 1, 0, "LPF2-TRAIN", -100, 100, -100, 100, "", 0x00, 0x18, 1, DatasetType::Bits8},
    {'H', 50, 0, "COL O", 0, 10, 0, 10, "", 0x00, 0x44, 1, DatasetType::Bits8},
    {'H', 50, 1, "RGB O", 0, 255, 0, 255, "", 0x00, 0x10, 3, DatasetType::Bits8},
    {'H', 59, 0, "CUR L", 0, 4095, 0, 2444, "mA", 0x10, 0x00, 1, DatasetType::Bits16},
    {'H', 59, 1, "CUR S", 0, 4095, 0, 2444, "mA", 0x10, 0x00, 1, DatasetType::Bits16},
    {'H', 60, 0, "VLT L", 0, 3893, 0, 9600, "mV", 0x10, 0x00, 1, DatasetType::Bits16},
    {'H', 60, 1, "VLT S", 0, 3893, 0, 9600, "mV", 0x10, 0x00, 1, DatasetType::Bits16},
    {'R', 0, 0, "RCKEY", -1, 1, -1, 1, "btn", 0x18, 0x00, 1, DatasetType::Bits8},
    {'R', 0, 1, "KEYA ", -1, 1, -1, 1, "btn", 0x70, 0x00, 1, DatasetType::Bits8},
    {'R', 0, 2, "KEYR ", -1, 1, -1, 1, "btn", 0x68, 0x00, 1, DatasetType::Bits8},
    {'R', 0, 3, "KEYD ", 0, 7, 0, 7, "btn", 0x04, 0x00, 1, DatasetType::Bits8},
    {'R', 0, 4, "KEYSD", 0, 1, 0, 1, "btn", 0x04, 0x00, 3, DatasetType::Bits8},
    {'R', 1, 0, "RCKEY", -1, 1, -1, 1, "btn", 0x18, 0x00, 1, DatasetType::Bits8},
    {'R', 1, 4, "KEYSD", 0, 1, 0, 1, "btn", 0x04, 0x00, 3, DatasetType::Bits8},
    {'R', 52, 0, "COL 0", 0, 10, 0, 10, "idx", 0x00, 0x64, 1, DatasetType::Bits8},
    {'R', 52, 1, "RGB 0", 0, 255, 0, 255, "rgb", 0x00, 0x50, 3, DatasetType::Bits8},
    {'R', 59, 0, "VLT L", 0, 3200, 0, 6400, "mv", 0x10, 0x00, 1, DatasetType::Bits16},
    {'R', 60, 0, "RSSI ", -80, -30, -80, -30, "dbm", 0x50, 0x00, 1, DatasetType::Bits8},
};

}  // namespace

static void test_all_messages_are_valid() {
  size_t received = 0;
  auto messages = loadRecording(kReportBasic);
  const auto second = loadRecording(kReportDevices);
  messages.insert(messages.end(), second.begin(), second.end());
  for (const RecordedMessage& message : messages) {
    MessageView view;
    ASSERT_OK(parseMessage(message.data.data(), message.data.size(), view));
    char text[200];
    TEST_ASSERT_TRUE(formatMessage(message.data.data(), message.data.size(), text, sizeof(text)) >
                     0);
    received += message.received ? 1 : 0;
  }
  // The answers to the 120 battery requests of the stability test are not in the reports.
  TEST_ASSERT_EQUAL_UINT((364 - 120) + (438 - 120), received);
}

static void test_mode_information() {
  std::map<std::string, Mode> modes;
  for (const RecordedMessage& message : loadRecording()) {
    PortModeInformationMessage info;
    if (decode(decodePortModeInformation, message.data, info) != DecodeStatus::Ok) continue;
    Mode& mode = modes[std::string(1, message.device) + std::to_string(info.portId) + "/" +
                       std::to_string(info.mode)];
    ++mode.answers;
    switch (info.type) {
      case ModeInformationType::Name:
        mode.name = info.name;
        break;
      case ModeInformationType::Raw:
        mode.raw = info.range;
        break;
      case ModeInformationType::Percent:
        mode.percent = info.range;
        break;
      case ModeInformationType::Si:
        mode.si = info.range;
        break;
      case ModeInformationType::Symbol:
        mode.symbol = info.symbol;
        break;
      case ModeInformationType::Mapping:
        mode.inputMapping = info.inputMapping;
        mode.outputMapping = info.outputMapping;
        break;
      case ModeInformationType::ValueFormat:
        mode.format = info.valueFormat;
        break;
      default:
        TEST_FAIL_MESSAGE("not requested");
    }
  }
  TEST_ASSERT_EQUAL_UINT(7 + 15, modes.size());
  for (const auto& entry : modes) {
    TEST_ASSERT_EQUAL_INT_MESSAGE(7, entry.second.answers, entry.first.c_str());
  }
  for (const Expected& expected : kModes) {
    const std::string key = std::string(1, expected.device) + std::to_string(expected.port) + "/" +
                            std::to_string(expected.mode);
    const Mode& mode = modes[key];
    const char* text = key.c_str();
    TEST_ASSERT_EQUAL_STRING_MESSAGE(expected.name, mode.name.c_str(), text);
    TEST_ASSERT_EQUAL_FLOAT_MESSAGE(expected.rawMin, mode.raw.min, text);
    TEST_ASSERT_EQUAL_FLOAT_MESSAGE(expected.rawMax, mode.raw.max, text);
    TEST_ASSERT_EQUAL_FLOAT_MESSAGE(expected.siMin, mode.si.min, text);
    TEST_ASSERT_EQUAL_FLOAT_MESSAGE(expected.siMax, mode.si.max, text);
    TEST_ASSERT_EQUAL_FLOAT_MESSAGE(100, mode.percent.max, text);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(expected.symbol, mode.symbol.c_str(), text);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(expected.inputMapping, mode.inputMapping, text);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(expected.outputMapping, mode.outputMapping, text);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(expected.datasets, mode.format.datasetCount, text);
    TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(expected.type),
                                  static_cast<int>(mode.format.datasetType), text);
  }
}

static void test_port_information() {
  std::string text;
  for (const RecordedMessage& message : loadRecording()) {
    PortInformationMessage info;
    if (decode(decodePortInformation, message.data, info) != DecodeStatus::Ok) continue;
    text += std::string(1, message.device) + std::to_string(info.portId) + ":" +
            std::to_string(info.modeCount) + "/" + std::to_string(info.inputModes) + "/" +
            std::to_string(info.outputModes) + " ";
  }
  // Port: number of modes / input modes / output modes (bit fields)
  TEST_ASSERT_EQUAL_STRING(
      "R0:5/31/0 H1:1/0/1 H50:2/0/3 H59:2/3/0 R1:5/31/0 H60:2/3/0 R52:2/0/3 R59:2/3/0 "
      "R60:1/1/0 ",
      text.c_str());
}

static void test_alerts_and_actions() {
  int alerts = 0;
  std::string actions;
  for (const RecordedMessage& message : loadRecording()) {
    if (!message.received) continue;
    HubAlertMessage alert;
    if (decode(decodeHubAlert, message.data, alert) == DecodeStatus::Ok) {
      ASSERT_ENUM(HubAlertOperation::Update, alert.operation);
      TEST_ASSERT_FALSE(alert.active);
      ++alerts;
    }
    HubActionMessage action;
    if (decode(decodeHubAction, message.data, action) == DecodeStatus::Ok) {
      actions += std::to_string(static_cast<int>(action.action)) + " ";
    }
  }
  TEST_ASSERT_EQUAL_INT(4, alerts);
  TEST_ASSERT_EQUAL_STRING("48 49 ", actions.c_str());  // WillSwitchOff, WillDisconnect
}

namespace {

// A connection of the library to a recorded device.
struct Session {
  FakeTransport transport;
  HubManager hubs{transport, fixture::clock};
  RecordedDevice device;
  Hub* hub;

  explicit Session(char name, const char* path = kReportBasic) : device(transport, name, path) {
    fixture::now = 0;
    transport.addDevice(address(1), "", manufacturerData(HubKind::TwoPortHub));
    hubs.begin();
    hub = hubs.connect(address(1));
    run();
    TEST_ASSERT_TRUE(hub->isReady());
  }
  void run(int updates = 20) {
    for (int i = 0; i < updates; ++i) {
      fixture::now += 10;
      hubs.update();
      device.update();
    }
  }
};

}  // namespace

static void test_connect_to_recorded_hub() {
  Session session('H');
  Hub& hub = *session.hub;
  TEST_ASSERT_EQUAL_STRING("zug", hub.name());
  ASSERT_ENUM(HubKind::TwoPortHub, hub.kind());
  TEST_ASSERT_EQUAL_INT(100, hub.batteryLevel());
  Version version;
  TEST_ASSERT_TRUE(hub.firmwareVersion(version));
  TEST_ASSERT_EQUAL_UINT8(1, version.majorVersion);
  TEST_ASSERT_EQUAL_UINT8(1, version.minorVersion);
  TEST_ASSERT_EQUAL_UINT8(2, version.bugfix);
  TEST_ASSERT_EQUAL_UINT(4, hub.portCount());

  auto* motor = hub.port(1)->as<BasicMotor>();
  TEST_ASSERT_NOT_NULL(motor);
  bool ok = false;
  TEST_ASSERT_TRUE(motor->setPower(50, [&](const CommandResult& result) { ok = result.ok(); }));
  session.run();
  TEST_ASSERT_TRUE(ok);
  // The same bytes that made the real motor run.
  ASSERT_TEXT("08 00 81 01 11 51 00 32", hex(session.transport.writes().back().data));
  TEST_ASSERT_NOT_NULL(hub.port(50)->as<RgbLight>());
}

static void test_voltage_of_recorded_hub() {
  Session session('H');
  auto* sensor = session.hub->findPort(IoType::Voltage)->as<VoltageSensor>();
  TEST_ASSERT_NOT_NULL(sensor);
  int reported = 0;
  TEST_ASSERT_TRUE(sensor->onVoltage([&](VoltageSensor&, int value) { reported = value; }));
  session.run();
  // The recorded answer to the request of the value: 3219 * 9600 / 3893
  TEST_ASSERT_EQUAL_INT(7938, reported);
}

static void test_recorded_remote_control() {
  Session session('R');
  Hub& hub = *session.hub;
  TEST_ASSERT_EQUAL_STRING("Handset", hub.name());
  ASSERT_ENUM(HubKind::Handset, hub.kind());
  auto* left = hub.port(0)->as<RemoteButtons>();
  auto* right = hub.port(1)->as<RemoteButtons>();
  TEST_ASSERT_NOT_NULL(left);
  TEST_ASSERT_NOT_NULL(right);
  ASSERT_ENUM(RemoteSide::Left, left->side());
  ASSERT_ENUM(RemoteSide::Right, right->side());
  TEST_ASSERT_NOT_NULL(hub.port(52)->as<RgbLight>());

  // Its voltage has another scale than that of the hub. The value is constructed.
  auto* sensor = hub.port(59)->as<VoltageSensor>();
  TEST_ASSERT_TRUE(sensor->onVoltage(nullptr));
  session.run();
  session.transport.notify(0, message({0x47, 59, 0, 10, 0, 0, 0, 1}));
  session.transport.notify(0, message({0x45, 59, 0x40, 0x06}));  // 1600
  session.run();
  TEST_ASSERT_EQUAL_INT(3200, sensor->millivolts());
}

static void test_recorded_buttons() {
  Session session('R', kReportDevices);
  std::string log;
  for (int port : {0, 1}) {
    auto* buttons = session.hub->port(static_cast<uint8_t>(port))->as<RemoteButtons>();
    TEST_ASSERT_TRUE(buttons->onButton([&log](RemoteButtons& source, RemoteButton button) {
      log += std::string(remoteSideName(source.side())) + " " + remoteButtonName(button) + "; ";
    }));
  }
  session.run();
  log.clear();  // the simulation answers the subscription only
  for (const RecordedMessage& message : loadRecording(kReportDevices)) {
    PortValueMessage value;
    if (message.device != 'R' || !message.received ||
        decode(decodePortValue, message.data, value) != DecodeStatus::Ok || value.portId > 1) {
      continue;
    }
    session.transport.notify(0, message.data);
    session.run(1);
  }
  // The self test asked for the buttons in this order.
  TEST_ASSERT_EQUAL_STRING(
      "left plus; left released; left stop; left released; left minus; left released; "
      "right plus; right released; right stop; right released; right minus; right released; ",
      log.c_str());
}

// The library still sends the bytes the real devices accepted.
static void test_recorded_light_commands() {
  for (const char name : {'H', 'R'}) {
    std::string expected;
    const int port = name == 'H' ? 50 : 52;
    for (const RecordedMessage& message : loadRecording(kReportDevices)) {
      if (message.device != name || message.received || message.data[3] != port) continue;
      if (message.data[2] == 0x41 || message.data[2] == 0x81) expected += hex(message.data) + "; ";
    }
    Session fresh(name, kReportDevices);
    auto* light = fresh.hub->port(static_cast<uint8_t>(port))->as<RgbLight>();
    const size_t before = fresh.transport.writes().size();
    int accepted = 0;
    const auto count = [&accepted](const CommandResult& result) { accepted += result.ok(); };
    light->setColor(Color::Red, count);
    light->setRgb(0, 0, 255, count);
    light->setColor(Color::Green, count);
    fresh.run();
    TEST_ASSERT_EQUAL_INT(3, accepted);
    std::string sent;
    for (size_t i = before; i < fresh.transport.writes().size(); ++i) {
      sent += hex(fresh.transport.writes()[i].data) + "; ";
    }
    TEST_ASSERT_EQUAL_STRING(expected.c_str(), sent.c_str());
  }
}

static void test_recorded_voltages() {
  const struct {
    char name;
    int millivolts;
  } kCases[] = {{'H', 7928}, {'R', 5488}};  // raw 3215 (first value of the report) and 2744
  for (const auto& testCase : kCases) {
    Session session(testCase.name, kReportDevices);
    auto* sensor = session.hub->findPort(IoType::Voltage)->as<VoltageSensor>();
    TEST_ASSERT_TRUE(sensor->onVoltage(nullptr));
    session.run();
    TEST_ASSERT_EQUAL_INT(testCase.millivolts, sensor->millivolts());
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_all_messages_are_valid);
  RUN_TEST(test_mode_information);
  RUN_TEST(test_port_information);
  RUN_TEST(test_alerts_and_actions);
  RUN_TEST(test_connect_to_recorded_hub);
  RUN_TEST(test_voltage_of_recorded_hub);
  RUN_TEST(test_recorded_remote_control);
  RUN_TEST(test_recorded_buttons);
  RUN_TEST(test_recorded_light_commands);
  RUN_TEST(test_recorded_voltages);
  return UNITY_END();
}
