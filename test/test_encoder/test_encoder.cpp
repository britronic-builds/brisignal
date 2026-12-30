// The documentation contains few complete messages. Where it does (RGB light, 6.1.), its
// bytes are used; the others are built by hand from the format table of the given section,
// and their size is checked against the size stated there.
#include "../support/TestSupport.h"

using namespace lwp3;

static uint8_t out[64];

void setUp() { memset(out, 0xEE, sizeof(out)); }
void tearDown() {}

static MessageView parsed(size_t size, MessageType type) {
  MessageView view;
  ASSERT_OK(parseMessage(out, size, view));
  ASSERT_ENUM(type, view.type);
  return view;
}

// 3.4.2.: 5 bytes + payload
static void test_hub_property_request() {
  const size_t size = encodeHubProperty(HubProperty::BatteryVoltage,
                                        HubPropertyOperation::RequestUpdate, out, sizeof(out));
  ASSERT_BYTES(bytes({0x05, 0x00, 0x01, 0x06, 0x05}), out, size);

  HubPropertyMessage message;
  ASSERT_OK(decodeHubProperty(parsed(size, MessageType::HubProperties), message));
  ASSERT_ENUM(HubProperty::BatteryVoltage, message.property);
  ASSERT_ENUM(HubPropertyOperation::RequestUpdate, message.operation);
  TEST_ASSERT_EQUAL_UINT(0, message.value.size);
}

static void test_hub_property_set() {
  const uint8_t volume[] = {100};
  const size_t size = encodeHubProperty(HubProperty::SpeakerVolume, HubPropertyOperation::Set,
                                        volume, sizeof(volume), out, sizeof(out));
  ASSERT_BYTES(bytes({0x06, 0x00, 0x01, 0x12, 0x01, 0x64}), out, size);
}

static void test_set_hub_name() {
  const size_t size = encodeSetHubName("Train 1", out, sizeof(out));
  ASSERT_BYTES(bytes({0x0C, 0x00, 0x01, 0x01, 0x01, 'T', 'r', 'a', 'i', 'n', ' ', '1'}), out, size);

  HubPropertyMessage message;
  ASSERT_OK(decodeHubProperty(parsed(size, MessageType::HubProperties), message));
  char name[kMaxHubNameLength + 1];
  TEST_ASSERT_TRUE(message.value.getString(name, sizeof(name)));
  TEST_ASSERT_EQUAL_STRING("Train 1", name);
}

// 3.4.5. note [B]: 1 to 14 characters
static void test_set_hub_name_checks_length() {
  TEST_ASSERT_EQUAL_UINT(0, encodeSetHubName(nullptr, out, sizeof(out)));
  TEST_ASSERT_EQUAL_UINT(0, encodeSetHubName("", out, sizeof(out)));
  TEST_ASSERT_EQUAL_UINT(19, encodeSetHubName("12345678901234", out, kSmallMessageCapacity));
  TEST_ASSERT_EQUAL_UINT(0, encodeSetHubName("123456789012345", out, sizeof(out)));
}

// 3.5.: 4 bytes
static void test_hub_action() {
  const size_t size = encodeHubAction(HubAction::SwitchOff, out, sizeof(out));
  ASSERT_BYTES(bytes({0x04, 0x00, 0x02, 0x01}), out, size);

  HubActionMessage message;
  ASSERT_OK(decodeHubAction(parsed(size, MessageType::HubActions), message));
  ASSERT_ENUM(HubAction::SwitchOff, message.action);
}

// 3.6.1.
static void test_hub_alert() {
  const size_t size =
      encodeHubAlert(HubAlert::HighCurrent, HubAlertOperation::EnableUpdates, out, sizeof(out));
  ASSERT_BYTES(bytes({0x05, 0x00, 0x03, 0x02, 0x01}), out, size);

  HubAlertMessage message;
  ASSERT_OK(decodeHubAlert(parsed(size, MessageType::HubAlerts), message));
  ASSERT_ENUM(HubAlert::HighCurrent, message.alert);
  ASSERT_ENUM(HubAlertOperation::EnableUpdates, message.operation);

  TEST_ASSERT_EQUAL_UINT(
      0, encodeHubAlert(HubAlert::HighCurrent, HubAlertOperation::Update, out, sizeof(out)));
}

// 3.20.: 5 bytes
static void test_port_information_request() {
  const size_t size = encodePortInformationRequest(
      0x32, PortInformationType::PossibleModeCombinations, out, sizeof(out));
  ASSERT_BYTES(bytes({0x05, 0x00, 0x21, 0x32, 0x02}), out, size);
  ASSERT_BYTES(bytes({0x32, 0x02}), parsed(size, MessageType::PortInformationRequest).payload.data,
               2);
}

// 3.21.: 6 bytes
static void test_port_mode_information_request() {
  const size_t size = encodePortModeInformationRequest(0x01, 0x03, ModeInformationType::ValueFormat,
                                                       out, sizeof(out));
  ASSERT_BYTES(bytes({0x06, 0x00, 0x22, 0x01, 0x03, 0x80}), out, size);
  ASSERT_BYTES(bytes({0x01, 0x03, 0x80}),
               parsed(size, MessageType::PortModeInformationRequest).payload.data, 3);
}

// 3.22.: 10 bytes
static void test_port_input_format_setup() {
  const size_t size = encodePortInputFormatSetup(0x01, 0x08, 0x12345678, true, out, sizeof(out));
  ASSERT_BYTES(bytes({0x0A, 0x00, 0x41, 0x01, 0x08, 0x78, 0x56, 0x34, 0x12, 0x01}), out, size);

  // The hub confirms with the same fields in a Port Input Format message (3.28.1.).
  out[2] = 0x47;
  PortInputFormatMessage message;
  ASSERT_OK(decodePortInputFormat(parsed(size, MessageType::PortInputFormatSingle), message));
  TEST_ASSERT_EQUAL_UINT8(0x01, message.portId);
  TEST_ASSERT_EQUAL_UINT8(0x08, message.mode);
  TEST_ASSERT_EQUAL_HEX32(0x12345678, message.deltaInterval);
  TEST_ASSERT_TRUE(message.notify);

  encodePortInputFormatSetup(0x01, 0x08, 1, false, out, sizeof(out));
  TEST_ASSERT_EQUAL_HEX8(0x00, out[9]);
}

// 6.1.: "Port ID, Startup and Completion Information, 0x51, 0x01, 0x30, 0x47, 0x55"
static void test_write_direct_mode_data_rgb_example() {
  const uint8_t rgb[] = {0x30, 0x47, 0x55};
  const size_t size =
      encodeWriteDirectModeData(0x32, Startup::ExecuteImmediately, Completion::CommandFeedback,
                                kRgbLightRgbMode, rgb, sizeof(rgb), out, sizeof(out));
  ASSERT_BYTES(bytes({0x0A, 0x00, 0x81, 0x32, 0x11, 0x51, 0x01, 0x30, 0x47, 0x55}), out, size);
  ASSERT_BYTES(bytes({0x32, 0x11, 0x51, 0x01, 0x30, 0x47, 0x55}),
               parsed(size, MessageType::PortOutputCommand).payload.data, 7);
}

// 3.31.2.
static void test_startup_and_completion() {
  const struct {
    Startup startup;
    Completion completion;
    uint8_t expected;
  } cases[] = {
      {Startup::BufferIfNecessary, Completion::NoAction, 0x00},
      {Startup::BufferIfNecessary, Completion::CommandFeedback, 0x01},
      {Startup::ExecuteImmediately, Completion::NoAction, 0x10},
      {Startup::ExecuteImmediately, Completion::CommandFeedback, 0x11},
  };
  for (const auto& testCase : cases) {
    encodeWriteDirectModeData(0, testCase.startup, testCase.completion, 0, nullptr, 0, out,
                              sizeof(out));
    TEST_ASSERT_EQUAL_HEX8(testCase.expected, out[4]);
  }
}

static void test_write_direct_mode_data_long_payload() {
  const Bytes data(130, 0x5A);
  Bytes longOut(200);
  const size_t size =
      encodeWriteDirectModeData(0x01, Startup::BufferIfNecessary, Completion::NoAction, 0x02,
                                data.data(), data.size(), longOut.data(), longOut.size());
  // 138 = 4 bytes header + 4 + 130, encoded as 0x8A 0x01 (3.2.)
  TEST_ASSERT_EQUAL_UINT(138, size);
  ASSERT_BYTES(bytes({0x8A, 0x01, 0x00, 0x81, 0x01, 0x00, 0x51, 0x02, 0x5A}), longOut.data(), 9);
}

// 3.32.1. and 6.1.: "Port ID, Startup and Completion Information, 0x51, 0x00, Power"
static void test_start_power() {
  const struct {
    int8_t power;
    uint8_t expected;
  } cases[] = {{1, 0x01},    {100, 0x64},      {-1, 0xFF},
               {-100, 0x9C}, {kPowerFloat, 0}, {kPowerBrake, 127}};
  for (const auto& testCase : cases) {
    const size_t size =
        encodeStartPower(0x00, Startup::ExecuteImmediately, Completion::CommandFeedback,
                         testCase.power, out, sizeof(out));
    ASSERT_BYTES(bytes({0x08, 0x00, 0x81, 0x00, 0x11, 0x51, 0x00, testCase.expected}), out, size);
    int8_t power;
    TEST_ASSERT_TRUE(parsed(size, MessageType::PortOutputCommand).payload.getInt8(4, power));
    TEST_ASSERT_EQUAL_INT8(testCase.power, power);
  }
}

static void test_start_power_rejects_undefined_values() {
  for (int power : {-128, -101, 101, 126}) {
    TEST_ASSERT_EQUAL_UINT(0, encodeStartPower(0, Startup::ExecuteImmediately, Completion::NoAction,
                                               static_cast<int8_t>(power), out, sizeof(out)));
  }
}

// Every encoder needs exactly the size it returns and writes nothing beyond it.
static void test_capacity() {
  const uint8_t data[] = {1, 2, 3};
  for (size_t capacity = 0; capacity < 24; ++capacity) {
    Bytes buffer(capacity);  // exact heap size: overruns are found by the address sanitizer
    uint8_t* p = buffer.data();
    const size_t none = 0;
    TEST_ASSERT_EQUAL_UINT(
        capacity < 5 ? none : 5,
        encodeHubProperty(HubProperty::Button, HubPropertyOperation::EnableUpdates, p, capacity));
    TEST_ASSERT_EQUAL_UINT(capacity < 8 ? none : 8, encodeSetHubName("Hub", p, capacity));
    TEST_ASSERT_EQUAL_UINT(capacity < 4 ? none : 4,
                           encodeHubAction(HubAction::Disconnect, p, capacity));
    TEST_ASSERT_EQUAL_UINT(
        capacity < 5 ? none : 5,
        encodeHubAlert(HubAlert::LowVoltage, HubAlertOperation::RequestUpdate, p, capacity));
    TEST_ASSERT_EQUAL_UINT(
        capacity < 5 ? none : 5,
        encodePortInformationRequest(0, PortInformationType::ModeInfo, p, capacity));
    TEST_ASSERT_EQUAL_UINT(
        capacity < 6 ? none : 6,
        encodePortModeInformationRequest(0, 0, ModeInformationType::Name, p, capacity));
    TEST_ASSERT_EQUAL_UINT(capacity < 10 ? none : 10,
                           encodePortInputFormatSetup(0, 0, 1, true, p, capacity));
    TEST_ASSERT_EQUAL_UINT(
        capacity < 10 ? none : 10,
        encodeWriteDirectModeData(0, Startup::ExecuteImmediately, Completion::NoAction, 1, data,
                                  sizeof(data), p, capacity));
    TEST_ASSERT_EQUAL_UINT(
        capacity < 8 ? none : 8,
        encodeStartPower(0, Startup::ExecuteImmediately, Completion::NoAction, 1, p, capacity));
  }
}

static void test_missing_or_oversized_payload() {
  const uint8_t data[1] = {0};
  TEST_ASSERT_EQUAL_UINT(0, encodeHubProperty(HubProperty::SpeakerVolume, HubPropertyOperation::Set,
                                              nullptr, 1, out, sizeof(out)));
  TEST_ASSERT_EQUAL_UINT(0, encodeHubProperty(HubProperty::SpeakerVolume, HubPropertyOperation::Set,
                                              data, SIZE_MAX, out, sizeof(out)));
  TEST_ASSERT_EQUAL_UINT(
      0, encodeWriteDirectModeData(0, Startup::ExecuteImmediately, Completion::NoAction, 0, nullptr,
                                   1, out, sizeof(out)));
  TEST_ASSERT_EQUAL_UINT(
      0, encodeWriteDirectModeData(0, Startup::ExecuteImmediately, Completion::NoAction, 0, data,
                                   SIZE_MAX, out, sizeof(out)));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_hub_property_request);
  RUN_TEST(test_hub_property_set);
  RUN_TEST(test_set_hub_name);
  RUN_TEST(test_set_hub_name_checks_length);
  RUN_TEST(test_hub_action);
  RUN_TEST(test_hub_alert);
  RUN_TEST(test_port_information_request);
  RUN_TEST(test_port_mode_information_request);
  RUN_TEST(test_port_input_format_setup);
  RUN_TEST(test_write_direct_mode_data_rgb_example);
  RUN_TEST(test_startup_and_completion);
  RUN_TEST(test_write_direct_mode_data_long_payload);
  RUN_TEST(test_start_power);
  RUN_TEST(test_start_power_rejects_undefined_values);
  RUN_TEST(test_capacity);
  RUN_TEST(test_missing_or_oversized_payload);
  return UNITY_END();
}
