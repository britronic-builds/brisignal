#include "../support/TestSupport.h"

using namespace lwp3;

void setUp() {}
void tearDown() {}

// Built from the table in 2.1. without its first two bytes (length 0x09, data type 0xFF).
static Bytes sample(int button, int kind) {
  return bytes({0x97, 0x03, button, kind, 0x06, 0x00, 0x61, 0x00});
}

static void test_two_port_hub() {
  const Bytes data = sample(1, 0x41);
  ManufacturerData result;
  TEST_ASSERT_TRUE(parseManufacturerData(data.data(), data.size(), result));
  TEST_ASSERT_TRUE(result.buttonPressed);
  ASSERT_ENUM(HubKind::TwoPortHub, result.kind);
  // 2.3.: 0x06 = peripheral role + LPF2 devices
  TEST_ASSERT_TRUE(result.has(HubCapability::PeripheralRole));
  TEST_ASSERT_TRUE(result.has(HubCapability::Lpf2Devices));
  TEST_ASSERT_FALSE(result.has(HubCapability::CentralRole));
  TEST_ASSERT_FALSE(result.has(HubCapability::RemoteController));
  TEST_ASSERT_EQUAL_UINT8(0, result.lastNetworkId);
  // 2.5.: 0x61 = can be peripheral + request window + request connect
  TEST_ASSERT_TRUE(result.has(AdvertisingStatus::CanBePeripheral));
  TEST_ASSERT_TRUE(result.has(AdvertisingStatus::RequestWindow));
  TEST_ASSERT_TRUE(result.has(AdvertisingStatus::RequestConnect));
  TEST_ASSERT_FALSE(result.has(AdvertisingStatus::CanBeCentral));
}

static void test_every_field_has_its_own_offset() {
  const Bytes data = bytes({0x97, 0x03, 0x00, 0x42, 0x0A, 0xFB, 0x02, 0x7F});
  ManufacturerData result;
  TEST_ASSERT_TRUE(parseManufacturerData(data.data(), data.size(), result));
  TEST_ASSERT_FALSE(result.buttonPressed);
  ASSERT_ENUM(HubKind::Handset, result.kind);
  TEST_ASSERT_TRUE(result.has(HubCapability::RemoteController));
  TEST_ASSERT_EQUAL_HEX8(0x0A, result.capabilities);
  TEST_ASSERT_EQUAL_UINT8(251, result.lastNetworkId);
  TEST_ASSERT_EQUAL_HEX8(0x02, result.status);
  TEST_ASSERT_EQUAL_HEX8(0x7F, result.option);
}

// System type (bits 5-7) and device number (bits 0-4) as listed in 2.2.
static void test_hub_kinds() {
  const struct {
    int systemType, deviceNumber;
    HubKind kind;
    const char* name;
  } cases[] = {
      {0b000, 0b00000, HubKind::WeDoHub, "WeDo Hub"},
      {0b001, 0b00000, HubKind::DuploTrain, "Duplo Train"},
      {0b010, 0b00000, HubKind::BoostHub, "Boost Hub"},
      {0b010, 0b00001, HubKind::TwoPortHub, "2 Port Hub"},
      {0b010, 0b00010, HubKind::Handset, "2 Port Handset"},
      {0b010, 0b00011, HubKind::Mario, "LEGO Mario"},
      {0b010, 0b00100, HubKind::Luigi, "LEGO Luigi"},
      {0b010, 0b00101, HubKind::Peach, "LEGO Peach"},
      {0b100, 0b00000, HubKind::TechnicHub, "Technic Hub"},
      {0b100, 0b00001, HubKind::SpikePrime, "SPIKE Prime"},
      {0b100, 0b00010, HubKind::Mindstorms, "MINDSTORMS"},
      {0b100, 0b00011, HubKind::SpikeEssential, "SPIKE Essential"},
      {0b100, 0b00100, HubKind::TechnicMoveHub, "Technic Move Hub"},
  };
  for (const auto& testCase : cases) {
    const Bytes data = sample(0, testCase.systemType << 5 | testCase.deviceNumber);
    ManufacturerData result;
    TEST_ASSERT_TRUE(parseManufacturerData(data.data(), data.size(), result));
    ASSERT_ENUM(testCase.kind, result.kind);
    TEST_ASSERT_EQUAL_STRING(testCase.name, hubKindName(result.kind));
  }
}

static void test_unknown_kind_is_passed_on() {
  const Bytes data = sample(0, 0x9F);
  ManufacturerData result;
  TEST_ASSERT_TRUE(parseManufacturerData(data.data(), data.size(), result));
  ASSERT_ENUM(0x9F, result.kind);
  TEST_ASSERT_NULL(hubKindName(result.kind));
}

static void test_rejects_invalid_data() {
  ManufacturerData result;
  result.option = 0x55;
  const Bytes data = sample(1, 0x41);
  for (size_t size = 0; size < data.size(); ++size) {
    const Bytes cut(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(size));
    TEST_ASSERT_FALSE(parseManufacturerData(cut.data(), cut.size(), result));
  }
  TEST_ASSERT_FALSE(parseManufacturerData(nullptr, 8, result));

  Bytes otherVendor = data;
  otherVendor[0] = 0x4C;
  TEST_ASSERT_FALSE(parseManufacturerData(otherVendor.data(), otherVendor.size(), result));
  Bytes wrongByteOrder = data;
  wrongByteOrder[0] = 0x03;
  wrongByteOrder[1] = 0x97;
  TEST_ASSERT_FALSE(parseManufacturerData(wrongByteOrder.data(), wrongByteOrder.size(), result));

  TEST_ASSERT_EQUAL_HEX8(0x55, result.option);  // unchanged
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_two_port_hub);
  RUN_TEST(test_every_field_has_its_own_offset);
  RUN_TEST(test_hub_kinds);
  RUN_TEST(test_unknown_kind_is_passed_on);
  RUN_TEST(test_rejects_invalid_data);
  return UNITY_END();
}
