#include "../support/TestSupport.h"

using namespace lwp3;

void setUp() {}
void tearDown() {}

// Builds a message with the given 2-byte length field; the remaining bytes are zero.
static Bytes longMessage(uint8_t first, uint8_t second, size_t size) {
  Bytes data(size, 0);
  data[0] = first;
  data[1] = second;
  data[3] = 0x45;
  return data;
}

// The three examples of the table in 3.2.
static void test_length_examples_from_documentation() {
  const struct {
    uint8_t first, second;
    size_t length;
  } examples[] = {{0x80, 0x01, 128}, {0x81, 0x01, 129}, {0x82, 0x01, 130}};
  for (const auto& example : examples) {
    MessageView view;
    const Bytes data = longMessage(example.first, example.second, example.length);
    ASSERT_OK(parseMessage(data.data(), data.size(), view));
    ASSERT_ENUM(MessageType::PortValueSingle, view.type);
    TEST_ASSERT_EQUAL_UINT(example.length - 4, view.payload.size);
    TEST_ASSERT_EQUAL_PTR(data.data() + 4, view.payload.data);
  }
}

static void test_short_header() {
  const Bytes data = bytes({0x05, 0x07, 0x05, 0x81, 0x06});
  MessageView view;
  ASSERT_OK(parseMessage(data.data(), data.size(), view));
  TEST_ASSERT_EQUAL_UINT8(0x07, view.hubId);
  ASSERT_ENUM(MessageType::GenericError, view.type);
  ASSERT_BYTES(bytes({0x81, 0x06}), view.payload.data, view.payload.size);
}

static void test_message_without_payload() {
  const Bytes data = bytes({0x03, 0x00, 0x02});
  MessageView view;
  ASSERT_OK(parseMessage(data.data(), data.size(), view));
  TEST_ASSERT_EQUAL_UINT(0, view.payload.size);
}

static void test_encode_switches_to_long_length() {
  const Bytes payload(200, 0xAB);
  uint8_t out[210];

  // 3.2.: up to 127 bytes in total are represented in 1 byte
  TEST_ASSERT_EQUAL_UINT(
      127, encodeMessage(MessageType::PortOutputCommand, payload.data(), 124, out, sizeof(out)));
  TEST_ASSERT_EQUAL_HEX8(127, out[0]);
  TEST_ASSERT_EQUAL_HEX8(0x81, out[2]);

  // One more byte needs the long form, which itself adds one: 129 = 0x81 0x01
  TEST_ASSERT_EQUAL_UINT(
      129, encodeMessage(MessageType::PortOutputCommand, payload.data(), 125, out, sizeof(out)));
  ASSERT_BYTES(bytes({0x81, 0x01, 0x00, 0x81, 0xAB}), out, 5);
}

static void test_round_trip_of_all_sizes() {
  Bytes payload(600);
  for (size_t i = 0; i < payload.size(); ++i) payload[i] = static_cast<uint8_t>(i * 7);
  for (size_t size = 0; size <= payload.size(); ++size) {
    Bytes out(size + 4);
    const size_t total =
        encodeMessage(MessageType::HubProperties, payload.data(), size, out.data(), out.size());
    MessageView view;
    ASSERT_OK(parseMessage(out.data(), total, view));
    TEST_ASSERT_EQUAL_UINT8(0, view.hubId);
    ASSERT_ENUM(MessageType::HubProperties, view.type);
    TEST_ASSERT_EQUAL_UINT(size, view.payload.size);
    if (size > 0) TEST_ASSERT_EQUAL_HEX8_ARRAY(payload.data(), view.payload.data, size);
  }
}

static void test_encode_rejects_invalid_arguments() {
  const uint8_t payload[2] = {1, 2};
  uint8_t out[8] = {};
  TEST_ASSERT_EQUAL_UINT(0, encodeMessage(MessageType::HubActions, payload, 2, out, 4));
  TEST_ASSERT_EQUAL_UINT(5, encodeMessage(MessageType::HubActions, payload, 2, out, 5));
  TEST_ASSERT_EQUAL_UINT(0, encodeMessage(MessageType::HubActions, payload, 2, nullptr, 5));
  TEST_ASSERT_EQUAL_UINT(0, encodeMessage(MessageType::HubActions, nullptr, 2, out, 5));
  TEST_ASSERT_EQUAL_UINT(0, encodeHeader(MessageType::HubActions, kMaxMessageLength - 3, out,
                                         kMaxMessageLength + 100));
  TEST_ASSERT_EQUAL_UINT(0, encodeHeader(MessageType::HubActions, SIZE_MAX, out, SIZE_MAX));
  TEST_ASSERT_EQUAL_UINT(
      4, encodeHeader(MessageType::HubActions, kMaxMessageLength - 4, out, kMaxMessageLength));
  TEST_ASSERT_EQUAL_HEX8(0xFF, out[0]);
  TEST_ASSERT_EQUAL_HEX8(0xFF, out[1]);
}

static void test_parse_rejects_invalid_lengths() {
  const struct {
    Bytes data;
    DecodeStatus status;
  } cases[] = {
      {bytes({}), DecodeStatus::Truncated},
      {bytes({0x05}), DecodeStatus::Truncated},
      {bytes({0x05, 0x00, 0x05, 0x81}), DecodeStatus::Truncated},
      {bytes({0x05, 0x00, 0x05, 0x81, 0x06, 0x00}), DecodeStatus::InvalidLength},
      {bytes({0x00}), DecodeStatus::InvalidLength},
      {bytes({0x02, 0x00}), DecodeStatus::InvalidLength},
      {bytes({0x81}), DecodeStatus::Truncated},
      {bytes({0x81, 0x01, 0x00, 0x45}), DecodeStatus::Truncated},
      {bytes({0x83, 0x00, 0x00}), DecodeStatus::InvalidLength},
  };
  for (const auto& testCase : cases) {
    MessageView view;
    ASSERT_STATUS(testCase.status, parseMessage(testCase.data.data(), testCase.data.size(), view));
  }
  MessageView view;
  ASSERT_STATUS(DecodeStatus::Truncated, parseMessage(nullptr, 5, view));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_length_examples_from_documentation);
  RUN_TEST(test_short_header);
  RUN_TEST(test_message_without_payload);
  RUN_TEST(test_encode_switches_to_long_length);
  RUN_TEST(test_round_trip_of_all_sizes);
  RUN_TEST(test_encode_rejects_invalid_arguments);
  RUN_TEST(test_parse_rejects_invalid_lengths);
  return UNITY_END();
}
