#include <string>

#include "../support/TestSupport.h"

using namespace lwp3;

void setUp() {}
void tearDown() {}

static std::string text(const Bytes& data) {
  char out[200];
  const size_t length = formatMessage(data.data(), data.size(), out, sizeof(out));
  TEST_ASSERT_EQUAL_UINT(strlen(out), length);
  return out;
}
#define ASSERT_MESSAGE(expected, ...) \
  TEST_ASSERT_EQUAL_STRING(expected, text(bytes({__VA_ARGS__})).c_str())

static void test_messages() {
  ASSERT_MESSAGE("Hub Properties: name = \"T?\"", 7, 0, 0x01, 0x01, 0x06, 'T', 0x07);
  ASSERT_MESSAGE("Hub Properties: battery request", 5, 0, 0x01, 0x06, 0x05);
  ASSERT_MESSAGE("Hub Properties: battery = 87 %", 6, 0, 0x01, 0x06, 0x06, 87);
  ASSERT_MESSAGE("Hub Properties: RSSI = -60 dBm", 6, 0, 0x01, 0x05, 0x06, 0xC4);
  ASSERT_MESSAGE("Hub Properties: system type = 2 Port Hub", 6, 0, 0x01, 0x0B, 0x06, 0x41);
  ASSERT_MESSAGE("Hub Actions: will switch off", 4, 0, 0x02, 0x30);
  ASSERT_MESSAGE("Hub Alerts: low voltage = OK", 6, 0, 0x03, 0x01, 0x04, 0x00);
  // Example in section 6.6.
  ASSERT_MESSAGE(
      "Hub Attached I/O: port 50 attached: RGB Light (0x0017), hardware 1.0.00.0000, software "
      "1.0.00.0000",
      0x0F, 0, 0x04, 0x32, 0x01, 0x17, 0, 0, 0, 0, 0x10, 0, 0, 0, 0x10);
  ASSERT_MESSAGE("Hub Attached I/O: port 1 detached", 5, 0, 0x04, 0x01, 0x00);
  ASSERT_MESSAGE("Generic Error: invalid use for Port Output Command", 5, 0, 0x05, 0x81, 0x06);
  ASSERT_MESSAGE("Port Information: port 0 capabilities 0x03, 2 modes, input 0x0002, output 0x0001",
                 11, 0, 0x43, 0, 1, 3, 2, 2, 0, 1, 0);
  ASSERT_MESSAGE("Port Mode Information: port 0 mode 1 percent 0..100", 14, 0, 0x44, 0, 1, 2, 0, 0,
                 0, 0, 0, 0, 0xC8, 0x42);
  ASSERT_MESSAGE("Port Mode Information: port 0 mode 1 mapping input 0x10, output 0x00", 8, 0, 0x44,
                 0, 1, 5, 0x10, 0);
  ASSERT_MESSAGE(
      "Port Mode Information: port 0 mode 1 value format 1 x 16 bit, 4 figures, 0 decimals", 10, 0,
      0x44, 0, 1, 0x80, 1, 1, 4, 0);
  ASSERT_MESSAGE("Port Value: port 60 = 34 12", 6, 0, 0x45, 60, 0x34, 0x12);
  ASSERT_MESSAGE("Port Input Format: port 60 mode 0, delta 5, notify on", 10, 0, 0x47, 60, 0, 5, 0,
                 0, 0, 1);
  ASSERT_MESSAGE("Port Output Command Feedback: port 0: completed idle", 5, 0, 0x82, 0, 0x0A);
}

static void test_unknown_and_invalid_messages() {
  ASSERT_MESSAGE("0x7E: 01 02", 5, 0, 0x7E, 1, 2);
  ASSERT_MESSAGE("Hub Properties: 0x55 = 01", 6, 0, 0x01, 0x55, 0x06, 1);
  ASSERT_MESSAGE("Hub Alerts: NOT DECODED: truncated", 5, 0, 0x03, 0x01, 0x04);
  ASSERT_MESSAGE("INVALID MESSAGE: truncated, 3 bytes received, length field 9", 9, 0, 0x45);
  ASSERT_MESSAGE("INVALID MESSAGE: invalid length, 5 bytes received, length field 4", 4, 0, 2, 1,
                 0);
  TEST_ASSERT_EQUAL_STRING("INVALID MESSAGE: truncated, 0 bytes received, length field 0",
                           text(Bytes()).c_str());
}

static void test_missing_data_and_long_length() {
  char out[100];
  formatMessage(nullptr, 5, out, sizeof(out));
  TEST_ASSERT_EQUAL_STRING("INVALID MESSAGE: truncated, 5 bytes received, length field 0", out);
  TEST_ASSERT_EQUAL_UINT(0, formatHex(nullptr, 5, out, sizeof(out)));
  ASSERT_MESSAGE("INVALID MESSAGE: truncated, 2 bytes received, length field 256", 0x80, 0x02);
}

static void test_output_is_cut_off() {
  const Bytes data = bytes({4, 0, 0x02, 0x30});
  char out[8];
  TEST_ASSERT_EQUAL_UINT(7, formatMessage(data.data(), data.size(), out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("Hub Act", out);
  TEST_ASSERT_EQUAL_UINT(7, formatHex(data.data(), data.size(), out, sizeof(out)));
  TEST_ASSERT_EQUAL_STRING("04 00 0", out);
  TEST_ASSERT_EQUAL_UINT(0, formatHex(data.data(), data.size(), out, 1));
  TEST_ASSERT_EQUAL_UINT(0, formatHex(data.data(), data.size(), nullptr, 0));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_messages);
  RUN_TEST(test_unknown_and_invalid_messages);
  RUN_TEST(test_missing_data_and_long_length);
  RUN_TEST(test_output_is_cut_off);
  return UNITY_END();
}
