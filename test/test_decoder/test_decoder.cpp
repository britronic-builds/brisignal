// The documentation contains hardly any complete messages from a hub. Its examples are used
// where they exist (version number 3.4.6., manufacturer name 3.4.5., mode combinations
// 3.23.3.); everything else is built by hand from the format table of the given section, and
// the message size is the one stated there. None of the bytes were recorded from a real hub.
//
// Round trip: Rebuild writes the decoded fields back to a message, which has to equal the
// original.
#include "../support/TestSupport.h"

using namespace lwp3;

void setUp() {}
void tearDown() {}

namespace {

class Rebuild {
 public:
  explicit Rebuild(MessageType type) : type_(type) {}

  template <typename T>
  Rebuild& u8(T value) {
    payload_.push_back(static_cast<uint8_t>(value));
    return *this;
  }
  template <typename T>
  Rebuild& u16(T value) {
    uint8_t p[2];
    writeUInt16(p, static_cast<uint16_t>(value));
    return raw(p, sizeof(p));
  }
  Rebuild& u32(uint32_t value) {
    uint8_t p[4];
    writeUInt32(p, value);
    return raw(p, sizeof(p));
  }
  Rebuild& f32(float value) {
    uint8_t p[4];
    writeFloat(p, value);
    return raw(p, sizeof(p));
  }
  Rebuild& version(const Version& v) {
    return u32(static_cast<uint32_t>(v.majorVersion) << 28 |
               static_cast<uint32_t>(v.minorVersion) << 24 | bcd(v.bugfix) << 16 | bcd(v.build));
  }
  Rebuild& raw(const uint8_t* data, size_t size) {
    payload_.insert(payload_.end(), data, data + size);
    return *this;
  }
  Rebuild& text(const char* text) {
    return raw(reinterpret_cast<const uint8_t*>(text), strlen(text));
  }

  void assertEquals(const Bytes& expected) const {
    Bytes out(payload_.size() + 4);
    const size_t size =
        encodeMessage(type_, payload_.data(), payload_.size(), out.data(), out.size());
    ASSERT_BYTES(expected, out.data(), size);
  }

 private:
  static uint32_t bcd(uint32_t value) {
    uint32_t result = 0;
    for (int shift = 0; value > 0; shift += 4, value /= 10) result |= (value % 10) << shift;
    return result;
  }

  MessageType type_;
  Bytes payload_;
};

void assertVersion(int major, int minor, int bugfix, int build, const Version& actual) {
  TEST_ASSERT_EQUAL_INT(major, actual.majorVersion);
  TEST_ASSERT_EQUAL_INT(minor, actual.minorVersion);
  TEST_ASSERT_EQUAL_INT(bugfix, actual.bugfix);
  TEST_ASSERT_EQUAL_INT(build, actual.build);
}

}  // namespace

// --- 3.4. Hub Properties -------------------------------------------------------------------

// 3.4.6.: "1.7.37.1510 is encoded as" 0x17 (MSB), 0x37, 0x15, 0x10 (LSB)
static void test_hub_property_version_example() {
  const Bytes data = bytes({0x09, 0x00, 0x01, 0x03, 0x06, 0x10, 0x15, 0x37, 0x17});
  HubPropertyMessage message;
  ASSERT_OK(decode(decodeHubProperty, data, message));
  ASSERT_ENUM(HubProperty::FwVersion, message.property);
  ASSERT_ENUM(HubPropertyOperation::Update, message.operation);
  Version version;
  TEST_ASSERT_TRUE(message.getVersion(version));
  assertVersion(1, 7, 37, 1510, version);

  Rebuild(MessageType::HubProperties)
      .u8(message.property)
      .u8(message.operation)
      .version(version)
      .assertEquals(data);
  assertRejectsShorter(decodeHubProperty, data, 6);
  assertRejectsWrongType(decodeHubProperty, data);
}

// 3.4.5., property 0x08: "LEGO System A/S"
static void test_hub_property_manufacturer_name_example() {
  const Bytes data = bytes({0x14, 0x00, 0x01, 0x08, 0x06, 'L', 'E', 'G', 'O', ' ',
                            'S',  'y',  's',  't',  'e',  'm', ' ', 'A', '/', 'S'});
  HubPropertyMessage message;
  ASSERT_OK(decode(decodeHubProperty, data, message));
  char name[16];
  TEST_ASSERT_TRUE(message.value.getString(name, sizeof(name)));
  TEST_ASSERT_EQUAL_STRING("LEGO System A/S", name);

  char tooSmall[15];
  TEST_ASSERT_FALSE(message.value.getString(tooSmall, sizeof(tooSmall)));
  TEST_ASSERT_EQUAL_STRING("", tooSmall);
}

static void test_hub_property_value_types() {
  HubPropertyMessage message;
  uint8_t u8;
  int8_t i8;
  uint16_t u16;
  uint32_t u32;

  // Views refer to the message, so each one has to stay alive while it is used.
  const Bytes button = bytes({0x06, 0x00, 0x01, 0x02, 0x06, 0x01});
  ASSERT_OK(decode(decodeHubProperty, button, message));
  TEST_ASSERT_TRUE(message.value.getUInt8(0, u8));
  TEST_ASSERT_EQUAL_UINT8(1, u8);
  Version version;
  TEST_ASSERT_FALSE(message.getVersion(version));

  const Bytes rssi = bytes({0x06, 0x00, 0x01, 0x05, 0x06, 0xC4});
  ASSERT_OK(decode(decodeHubProperty, rssi, message));
  TEST_ASSERT_TRUE(message.value.getInt8(0, i8));
  TEST_ASSERT_EQUAL_INT8(-60, i8);

  // 3.4.7.: major version in byte 1, minor version in byte 0
  const Bytes lwpVersion = bytes({0x07, 0x00, 0x01, 0x0A, 0x06, 0x10, 0x03});
  ASSERT_OK(decode(decodeHubProperty, lwpVersion, message));
  TEST_ASSERT_TRUE(message.value.getUInt16(0, u16));
  TEST_ASSERT_EQUAL_UINT8(3, decodeLwpVersion(u16).majorVersion);
  TEST_ASSERT_EQUAL_UINT8(10, decodeLwpVersion(u16).minorVersion);

  const Bytes chargeTime = bytes({0x09, 0x00, 0x01, 0x14, 0x06, 0x10, 0x0E, 0x00, 0x00});
  ASSERT_OK(decode(decodeHubProperty, chargeTime, message));
  TEST_ASSERT_TRUE(message.value.getUInt32(0, u32));
  TEST_ASSERT_EQUAL_UINT32(3600, u32);
}

// --- 3.5. Hub Actions: 4 bytes -------------------------------------------------------------

static void test_hub_action() {
  const Bytes data = bytes({0x04, 0x00, 0x02, 0x31});
  HubActionMessage message;
  ASSERT_OK(decode(decodeHubAction, data, message));
  ASSERT_ENUM(HubAction::WillDisconnect, message.action);
  Rebuild(MessageType::HubActions).u8(message.action).assertEquals(data);
  assertRejectsShorter(decodeHubAction, data, 4);
  assertRejectsWrongType(decodeHubAction, data);
}

// --- 3.6. Hub Alerts: 5 bytes + status -----------------------------------------------------

static void test_hub_alert() {
  const Bytes data = bytes({0x06, 0x00, 0x03, 0x01, 0x04, 0xFF});
  HubAlertMessage message;
  ASSERT_OK(decode(decodeHubAlert, data, message));
  ASSERT_ENUM(HubAlert::LowVoltage, message.alert);
  ASSERT_ENUM(HubAlertOperation::Update, message.operation);
  TEST_ASSERT_TRUE(message.active);
  Rebuild(MessageType::HubAlerts)
      .u8(message.alert)
      .u8(message.operation)
      .u8(message.active ? 0xFF : 0x00)
      .assertEquals(data);
  assertRejectsShorter(decodeHubAlert, data, 6);
  assertRejectsWrongType(decodeHubAlert, data);

  ASSERT_OK(decode(decodeHubAlert, bytes({0x06, 0x00, 0x03, 0x01, 0x04, 0x00}), message));
  TEST_ASSERT_FALSE(message.active);
}

// --- 3.7. Hub Attached I/O -----------------------------------------------------------------

// 15 bytes; the software revision is the example of 3.4.6.
static void test_attached_io() {
  const Bytes data = bytes(
      {0x0F, 0x00, 0x04, 0x00, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00, 0x10, 0x10, 0x15, 0x37, 0x17});
  AttachedIoMessage message;
  ASSERT_OK(decode(decodeAttachedIo, data, message));
  TEST_ASSERT_EQUAL_UINT8(0, message.portId);
  ASSERT_ENUM(IoEvent::Attached, message.event);
  ASSERT_ENUM(IoType::TrainMotor, message.ioType);
  assertVersion(1, 0, 0, 0, message.hardwareRevision);
  assertVersion(1, 7, 37, 1510, message.softwareRevision);
  Rebuild(MessageType::HubAttachedIo)
      .u8(message.portId)
      .u8(message.event)
      .u16(message.ioType)
      .version(message.hardwareRevision)
      .version(message.softwareRevision)
      .assertEquals(data);
  assertRejectsShorter(decodeAttachedIo, data, 15);
  assertRejectsWrongType(decodeAttachedIo, data);
}

// 5 bytes
static void test_detached_io() {
  const Bytes data = bytes({0x05, 0x00, 0x04, 0x01, 0x00});
  AttachedIoMessage message;
  message.ioType = IoType::Light;
  ASSERT_OK(decode(decodeAttachedIo, data, message));
  TEST_ASSERT_EQUAL_UINT8(1, message.portId);
  ASSERT_ENUM(IoEvent::Detached, message.event);
  ASSERT_ENUM(0, message.ioType);  // nothing left from a previous message
  Rebuild(MessageType::HubAttachedIo).u8(message.portId).u8(message.event).assertEquals(data);
  assertRejectsShorter(decodeAttachedIo, data, 5);
}

// 9 bytes
static void test_attached_virtual_io() {
  const Bytes data = bytes({0x09, 0x00, 0x04, 0x10, 0x02, 0x27, 0x00, 0x00, 0x01});
  AttachedIoMessage message;
  ASSERT_OK(decode(decodeAttachedIo, data, message));
  TEST_ASSERT_EQUAL_HEX8(0x10, message.portId);
  ASSERT_ENUM(IoEvent::AttachedVirtual, message.event);
  ASSERT_ENUM(IoType::InternalMotorWithTacho, message.ioType);
  TEST_ASSERT_EQUAL_UINT8(0, message.portIdA);
  TEST_ASSERT_EQUAL_UINT8(1, message.portIdB);
  Rebuild(MessageType::HubAttachedIo)
      .u8(message.portId)
      .u8(message.event)
      .u16(message.ioType)
      .u8(message.portIdA)
      .u8(message.portIdB)
      .assertEquals(data);
  assertRejectsShorter(decodeAttachedIo, data, 9);
}

static void test_attached_io_unknown_values() {
  AttachedIoMessage message;
  // An unknown device type is passed on, ...
  ASSERT_OK(decode(decodeAttachedIo,
                   bytes({0x0F, 0, 0x04, 0x00, 0x01, 0xCD, 0xAB, 0, 0, 0, 0, 0, 0, 0, 0}),
                   message));
  ASSERT_ENUM(0xABCD, message.ioType);
  // ... an unknown event is an error, because the format of the rest is unknown.
  ASSERT_STATUS(DecodeStatus::InvalidValue,
                decode(decodeAttachedIo, bytes({0x05, 0x00, 0x04, 0x00, 0x03}), message));
}

// --- 3.8. Generic Error Messages: 5 bytes --------------------------------------------------

static void test_generic_error() {
  const Bytes data = bytes({0x05, 0x00, 0x05, 0x81, 0x06});
  GenericErrorMessage message;
  ASSERT_OK(decode(decodeGenericError, data, message));
  ASSERT_ENUM(MessageType::PortOutputCommand, message.command);
  ASSERT_ENUM(ErrorCode::InvalidUse, message.code);
  Rebuild(MessageType::GenericError).u8(message.command).u8(message.code).assertEquals(data);
  assertRejectsShorter(decodeGenericError, data, 5);
  assertRejectsWrongType(decodeGenericError, data);
}

// --- 3.24. Port Information ----------------------------------------------------------------

// Information type 0x01: 11 bytes
static void test_port_information_mode_info() {
  const Bytes data = bytes({0x0B, 0x00, 0x43, 0x01, 0x01, 0x07, 0x0B, 0x5F, 0x06, 0xA0, 0x04});
  PortInformationMessage message;
  ASSERT_OK(decode(decodePortInformation, data, message));
  TEST_ASSERT_EQUAL_UINT8(1, message.portId);
  ASSERT_ENUM(PortInformationType::ModeInfo, message.type);
  TEST_ASSERT_TRUE(hasFlag(message.capabilities, PortCapability::Output));
  TEST_ASSERT_TRUE(hasFlag(message.capabilities, PortCapability::Input));
  TEST_ASSERT_TRUE(hasFlag(message.capabilities, PortCapability::LogicalCombinable));
  TEST_ASSERT_FALSE(hasFlag(message.capabilities, PortCapability::LogicalSynchronizable));
  TEST_ASSERT_EQUAL_UINT8(11, message.modeCount);
  TEST_ASSERT_EQUAL_HEX16(0x065F, message.inputModes);
  TEST_ASSERT_EQUAL_HEX16(0x04A0, message.outputModes);
  Rebuild(MessageType::PortInformation)
      .u8(message.portId)
      .u8(message.type)
      .u8(message.capabilities)
      .u8(message.modeCount)
      .u16(message.inputModes)
      .u16(message.outputModes)
      .assertEquals(data);
  assertRejectsShorter(decodePortInformation, data, 11);
  assertRejectsWrongType(decodePortInformation, data);
}

// Information type 0x02 with the example of 3.23.3.: modes 1+2+4, 0+1, 0+3, end of
// combinations. 21 bytes for 8 combinations.
static void test_port_information_combinations_example() {
  const Bytes data = bytes({0x15, 0x00, 0x43, 0x01, 0x02, 0x16, 0x00, 0x03, 0x00, 0x09, 0x00,
                            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
  PortInformationMessage message;
  ASSERT_OK(decode(decodePortInformation, data, message));
  ASSERT_ENUM(PortInformationType::PossibleModeCombinations, message.type);
  TEST_ASSERT_EQUAL_UINT8(3, message.combinationCount);
  TEST_ASSERT_EQUAL_HEX16(1 << 1 | 1 << 2 | 1 << 4, message.combinations[0]);
  TEST_ASSERT_EQUAL_HEX16(1 << 0 | 1 << 1, message.combinations[1]);
  TEST_ASSERT_EQUAL_HEX16(1 << 0 | 1 << 3, message.combinations[2]);
  Rebuild rebuild(MessageType::PortInformation);
  rebuild.u8(message.portId).u8(message.type);
  for (uint16_t combination : message.combinations) rebuild.u16(combination);
  rebuild.assertEquals(data);
}

static void test_port_information_combination_count() {
  PortInformationMessage message;
  // 7 bytes: 1 combination
  ASSERT_OK(decode(decodePortInformation, bytes({0x07, 0, 0x43, 0x01, 0x02, 0x34, 0x12}), message));
  TEST_ASSERT_EQUAL_UINT8(1, message.combinationCount);
  TEST_ASSERT_EQUAL_HEX16(0x1234, message.combinations[0]);

  // More than the documented maximum of 8 must not exceed the array.
  Bytes data(5 + 2 * 9, 0x01);
  data[0] = static_cast<uint8_t>(data.size());
  data[2] = 0x43;
  data[4] = 0x02;
  ASSERT_OK(decode(decodePortInformation, data, message));
  TEST_ASSERT_EQUAL_UINT8(8, message.combinationCount);

  // Half a combination, none at all, unknown information type
  ASSERT_STATUS(DecodeStatus::Truncated,
                decode(decodePortInformation, bytes({0x06, 0, 0x43, 0x01, 0x02, 0x34}), message));
  ASSERT_STATUS(DecodeStatus::Truncated,
                decode(decodePortInformation, bytes({0x05, 0, 0x43, 0x01, 0x02}), message));
  ASSERT_STATUS(DecodeStatus::InvalidValue,
                decode(decodePortInformation, bytes({0x05, 0, 0x43, 0x01, 0x03}), message));
}

// --- 3.25. Port Mode Information -----------------------------------------------------------

static Rebuild modeInformation(const PortModeInformationMessage& message) {
  Rebuild rebuild(MessageType::PortModeInformation);
  rebuild.u8(message.portId).u8(message.mode).u8(message.type);
  return rebuild;
}

static void test_mode_information_name() {
  const Bytes data = bytes({0x0B, 0x00, 0x44, 0x01, 0x02, 0x00, 'C', 'O', 'U', 'N', 'T'});
  PortModeInformationMessage message;
  ASSERT_OK(decode(decodePortModeInformation, data, message));
  TEST_ASSERT_EQUAL_UINT8(1, message.portId);
  TEST_ASSERT_EQUAL_UINT8(2, message.mode);
  ASSERT_ENUM(ModeInformationType::Name, message.type);
  TEST_ASSERT_EQUAL_STRING("COUNT", message.name);
  modeInformation(message).text(message.name).assertEquals(data);
  assertRejectsShorter(decodePortModeInformation, data, 7);
  assertRejectsWrongType(decodePortModeInformation, data);

  // 17 bytes, the maximum of 11 characters
  ASSERT_OK(
      decode(decodePortModeInformation,
             bytes({0x11, 0, 0x44, 1, 2, 0, 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K'}),
             message));
  TEST_ASSERT_EQUAL_STRING("ABCDEFGHIJK", message.name);
  // 17 bytes, padded with zeros
  ASSERT_OK(decode(decodePortModeInformation,
                   bytes({0x11, 0, 0x44, 1, 2, 0, 'L', 'P', 'F', '2', 0, 0, 0, 0, 0, 0, 0}),
                   message));
  TEST_ASSERT_EQUAL_STRING("LPF2", message.name);
  // 12 characters
  ASSERT_STATUS(DecodeStatus::InvalidValue,
                decode(decodePortModeInformation,
                       bytes({0x12, 0, 0x44, 1, 2, 0, 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I',
                              'J', 'K', 'L'}),
                       message));
}

// 14 bytes; IEEE 754: -100.0 = 0xC2C80000, 100.0 = 0x42C80000
static void test_mode_information_ranges() {
  for (auto type :
       {ModeInformationType::Raw, ModeInformationType::Percent, ModeInformationType::Si}) {
    const Bytes data = bytes({0x0E, 0x00, 0x44, 0x00, 0x00, static_cast<int>(type), 0x00, 0x00,
                              0xC8, 0xC2, 0x00, 0x00, 0xC8, 0x42});
    PortModeInformationMessage message;
    ASSERT_OK(decode(decodePortModeInformation, data, message));
    ASSERT_ENUM(type, message.type);
    TEST_ASSERT_EQUAL_FLOAT(-100.0f, message.range.min);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, message.range.max);
    modeInformation(message).f32(message.range.min).f32(message.range.max).assertEquals(data);
    assertRejectsShorter(decodePortModeInformation, data, 14);
  }
}

// 11 bytes; "DEG" is the example given for a symbol
static void test_mode_information_symbol() {
  const Bytes data = bytes({0x0B, 0x00, 0x44, 0x01, 0x02, 0x04, 'D', 'E', 'G', 0x00, 0x00});
  PortModeInformationMessage message;
  ASSERT_OK(decode(decodePortModeInformation, data, message));
  TEST_ASSERT_EQUAL_STRING("DEG", message.symbol);
  modeInformation(message).text(message.symbol).u8(0).u8(0).assertEquals(data);
  assertRejectsShorter(decodePortModeInformation, data, 7);
  ASSERT_STATUS(DecodeStatus::InvalidValue,
                decode(decodePortModeInformation,
                       bytes({0x0C, 0, 0x44, 1, 2, 0x04, 'A', 'B', 'C', 'D', 'E', 'F'}), message));
}

// 8 bytes
static void test_mode_information_mapping() {
  const Bytes data = bytes({0x08, 0x00, 0x44, 0x01, 0x02, 0x05, 0x90, 0x08});
  PortModeInformationMessage message;
  ASSERT_OK(decode(decodePortModeInformation, data, message));
  TEST_ASSERT_TRUE(hasFlag(message.inputMapping, ModeMapping::Absolute));
  TEST_ASSERT_TRUE(hasFlag(message.inputMapping, ModeMapping::NullValue));
  TEST_ASSERT_TRUE(hasFlag(message.outputMapping, ModeMapping::Relative));
  TEST_ASSERT_FALSE(hasFlag(message.outputMapping, ModeMapping::Absolute));
  modeInformation(message).u8(message.inputMapping).u8(message.outputMapping).assertEquals(data);
  assertRejectsShorter(decodePortModeInformation, data, 8);
}

// 7 bytes
static void test_mode_information_motor_bias() {
  const Bytes data = bytes({0x07, 0x00, 0x44, 0x00, 0x00, 0x07, 0x14});
  PortModeInformationMessage message;
  ASSERT_OK(decode(decodePortModeInformation, data, message));
  TEST_ASSERT_EQUAL_UINT8(20, message.motorBias);
  modeInformation(message).u8(message.motorBias).assertEquals(data);
  assertRejectsShorter(decodePortModeInformation, data, 7);
}

// 12 bytes
static void test_mode_information_capability_bits() {
  const Bytes data =
      bytes({0x0C, 0x00, 0x44, 0x00, 0x00, 0x08, 0x05, 0x04, 0x03, 0x02, 0x01, 0x00});
  PortModeInformationMessage message;
  ASSERT_OK(decode(decodePortModeInformation, data, message));
  ASSERT_BYTES(bytes({5, 4, 3, 2, 1, 0}), message.capabilityBits, sizeof(message.capabilityBits));
  modeInformation(message)
      .raw(message.capabilityBits, sizeof(message.capabilityBits))
      .assertEquals(data);
  assertRejectsShorter(decodePortModeInformation, data, 12);
}

// 10 bytes; fields from 3.26.2.
static void test_mode_information_value_format() {
  const Bytes data = bytes({0x0A, 0x00, 0x44, 0x01, 0x02, 0x80, 0x03, 0x01, 0x05, 0x02});
  PortModeInformationMessage message;
  ASSERT_OK(decode(decodePortModeInformation, data, message));
  TEST_ASSERT_EQUAL_UINT8(3, message.valueFormat.datasetCount);
  ASSERT_ENUM(DatasetType::Bits16, message.valueFormat.datasetType);
  TEST_ASSERT_EQUAL_UINT8(5, message.valueFormat.figures);
  TEST_ASSERT_EQUAL_UINT8(2, message.valueFormat.decimals);
  TEST_ASSERT_EQUAL_UINT(6, message.valueFormat.valueSize());
  modeInformation(message)
      .u8(message.valueFormat.datasetCount)
      .u8(message.valueFormat.datasetType)
      .u8(message.valueFormat.figures)
      .u8(message.valueFormat.decimals)
      .assertEquals(data);
  assertRejectsShorter(decodePortModeInformation, data, 10);
}

static void test_value_size() {
  ValueFormat format;
  format.datasetCount = 2;
  const size_t expected[] = {2, 4, 8, 8, 0};  // 8, 16, 32 bit, float, undefined
  for (uint8_t type = 0; type < 5; ++type) {
    format.datasetType = static_cast<DatasetType>(type);
    TEST_ASSERT_EQUAL_UINT(expected[type], format.valueSize());
  }
}

// 0x06 has no format in 3.25.
static void test_mode_information_unknown_type() {
  PortModeInformationMessage message;
  ASSERT_STATUS(DecodeStatus::InvalidValue,
                decode(decodePortModeInformation, bytes({0x07, 0, 0x44, 1, 2, 0x06, 0}), message));
}

// --- 3.26. Port Value (Single) -------------------------------------------------------------

static void test_port_value() {
  PortValueMessage message;
  int8_t i8;
  int16_t i16;
  int32_t i32;
  float f32;

  // 5 bytes for 8 bit
  const Bytes value8 = bytes({0x05, 0x00, 0x45, 0x00, 0xFF});
  ASSERT_OK(decode(decodePortValue, value8, message));
  TEST_ASSERT_EQUAL_UINT8(0, message.portId);
  TEST_ASSERT_EQUAL_UINT(1, message.value.size);
  TEST_ASSERT_TRUE(message.value.getInt8(0, i8));
  TEST_ASSERT_EQUAL_INT8(-1, i8);
  TEST_ASSERT_FALSE(message.value.getInt16(0, i16));
  TEST_ASSERT_FALSE(message.value.getInt8(1, i8));
  TEST_ASSERT_FALSE(message.value.getInt8(SIZE_MAX, i8));

  // 6 bytes for 16 bit
  const Bytes value16 = bytes({0x06, 0x00, 0x45, 0x3C, 0xFE, 0xFF});
  ASSERT_OK(decode(decodePortValue, value16, message));
  TEST_ASSERT_EQUAL_HEX8(0x3C, message.portId);
  TEST_ASSERT_TRUE(message.value.getInt16(0, i16));
  TEST_ASSERT_EQUAL_INT16(-2, i16);
  Rebuild(MessageType::PortValueSingle).u8(message.portId).u16(i16).assertEquals(value16);

  // 8 bytes for 32 bit and float; 1.0 = 0x3F800000
  const Bytes value32 = bytes({0x08, 0x00, 0x45, 0x01, 0x00, 0x00, 0x80, 0x3F});
  ASSERT_OK(decode(decodePortValue, value32, message));
  TEST_ASSERT_TRUE(message.value.getInt32(0, i32));
  TEST_ASSERT_EQUAL_HEX32(0x3F800000, i32);
  TEST_ASSERT_TRUE(message.value.getFloat(0, f32));
  TEST_ASSERT_EQUAL_FLOAT(1.0f, f32);

  assertRejectsShorter(decodePortValue, value8, 5);
  assertRejectsWrongType(decodePortValue, value8);
}

// 3.26.: "3 port values - 2 FLOATs and 1 UInt16: Header + 2 * (1 + 4) + 1 * (1 + 2) = 16 Bytes"
static void test_port_value_multiple_ports_example() {
  const Bytes data = bytes({0x10, 0x00, 0x45, 0x01, 0x00, 0x00, 0x80, 0x3F, 0x02, 0x00, 0x00, 0x80,
                            0xBF, 0x03, 0x34, 0x12});
  MessageView view;
  ASSERT_OK(parseMessage(data.data(), data.size(), view));
  PortValueReader reader(view);
  PortValueMessage value;
  uint8_t portId = 0;
  float f32 = 0;
  uint16_t u16 = 0;

  TEST_ASSERT_TRUE(reader.peekPort(portId));
  TEST_ASSERT_EQUAL_UINT8(1, portId);
  TEST_ASSERT_TRUE(reader.next(4, value));
  TEST_ASSERT_EQUAL_UINT8(1, value.portId);
  TEST_ASSERT_TRUE(value.value.getFloat(0, f32));
  TEST_ASSERT_EQUAL_FLOAT(1.0f, f32);

  TEST_ASSERT_TRUE(reader.next(4, value));
  TEST_ASSERT_EQUAL_UINT8(2, value.portId);
  TEST_ASSERT_TRUE(value.value.getFloat(0, f32));
  TEST_ASSERT_EQUAL_FLOAT(-1.0f, f32);

  TEST_ASSERT_FALSE(reader.next(0, value));
  TEST_ASSERT_FALSE(reader.next(3, value));
  TEST_ASSERT_TRUE(reader.next(2, value));
  TEST_ASSERT_EQUAL_UINT8(3, value.portId);
  TEST_ASSERT_TRUE(value.value.getUInt16(0, u16));
  TEST_ASSERT_EQUAL_HEX16(0x1234, u16);

  TEST_ASSERT_FALSE(reader.peekPort(portId));
  TEST_ASSERT_FALSE(reader.next(1, value));

  view.type = MessageType::PortValueCombined;
  TEST_ASSERT_FALSE(PortValueReader(view).peekPort(portId));
}

// --- 3.28. Port Input Format (Single): 10 bytes --------------------------------------------

static void test_port_input_format() {
  const Bytes data = bytes({0x0A, 0x00, 0x47, 0x01, 0x08, 0x05, 0x00, 0x00, 0x00, 0x01});
  PortInputFormatMessage message;
  ASSERT_OK(decode(decodePortInputFormat, data, message));
  TEST_ASSERT_EQUAL_UINT8(1, message.portId);
  TEST_ASSERT_EQUAL_UINT8(8, message.mode);
  TEST_ASSERT_EQUAL_UINT32(5, message.deltaInterval);
  TEST_ASSERT_TRUE(message.notify);
  Rebuild(MessageType::PortInputFormatSingle)
      .u8(message.portId)
      .u8(message.mode)
      .u32(message.deltaInterval)
      .u8(message.notify)
      .assertEquals(data);
  assertRejectsShorter(decodePortInputFormat, data, 10);
  assertRejectsWrongType(decodePortInputFormat, data);
}

// --- 3.38. Port Output Command Feedback: 5 bytes + 2 per additional port -------------------

static void test_port_feedback() {
  const Bytes data = bytes({0x05, 0x00, 0x82, 0x00, 0x0A});
  PortFeedbackMessage message;
  ASSERT_OK(decode(decodePortFeedback, data, message));
  TEST_ASSERT_EQUAL_UINT(1, message.count());
  TEST_ASSERT_EQUAL_UINT8(0, message.at(0).portId);
  TEST_ASSERT_TRUE(message.at(0).has(PortFeedbackFlag::Completed));
  TEST_ASSERT_TRUE(message.at(0).has(PortFeedbackFlag::Idle));
  TEST_ASSERT_FALSE(message.at(0).has(PortFeedbackFlag::InProgress));
  TEST_ASSERT_FALSE(message.at(0).has(PortFeedbackFlag::Discarded));
  TEST_ASSERT_FALSE(message.at(0).has(PortFeedbackFlag::BusyFull));
  assertRejectsShorter(decodePortFeedback, data, 5);
  assertRejectsWrongType(decodePortFeedback, data);
}

static void test_port_feedback_multiple_ports() {
  const Bytes data = bytes({0x09, 0x00, 0x82, 0x00, 0x01, 0x01, 0x04, 0x10, 0x10});
  PortFeedbackMessage message;
  ASSERT_OK(decode(decodePortFeedback, data, message));
  TEST_ASSERT_EQUAL_UINT(3, message.count());
  TEST_ASSERT_TRUE(message.at(1).has(PortFeedbackFlag::Discarded));
  TEST_ASSERT_EQUAL_HEX8(0x10, message.at(2).portId);
  TEST_ASSERT_TRUE(message.at(2).has(PortFeedbackFlag::BusyFull));
  Rebuild rebuild(MessageType::PortOutputCommandFeedback);
  for (size_t i = 0; i < message.count(); ++i) {
    rebuild.u8(message.at(i).portId).u8(message.at(i).flags);
  }
  rebuild.assertEquals(data);

  ASSERT_STATUS(DecodeStatus::Truncated,
                decode(decodePortFeedback, bytes({0x06, 0, 0x82, 0x00, 0x01, 0x01}), message));
}

// --- All decoders --------------------------------------------------------------------------

// Later protocol versions may append fields to fixed-size messages.
static void test_additional_bytes_are_ignored() {
  HubActionMessage action;
  ASSERT_OK(decode(decodeHubAction, bytes({0x05, 0x00, 0x02, 0x30, 0x99}), action));
  ASSERT_ENUM(HubAction::WillSwitchOff, action.action);
}

template <typename Message>
static void decodeOnly(DecodeStatus (*decoder)(const MessageView&, Message&),
                       const MessageView& view) {
  Message out;
  decoder(view, out);
}

// Random content for every decoder. Its purpose is to let the sanitizers (environment
// native_sanitize) find reads outside of the message.
static void test_random_input() {
  uint32_t random = 1;
  const auto next = [&random]() {
    random = random * 1664525u + 1013904223u;
    return static_cast<uint8_t>(random >> 24);
  };
  const uint8_t types[] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x43, 0x44, 0x45, 0x47, 0x82};
  for (int i = 0; i < 100000; ++i) {
    Bytes data(3 + next() % 24);
    for (uint8_t& value : data) value = next();
    data[0] = static_cast<uint8_t>(data.size());
    data[2] = types[next() % sizeof(types)];
    // Small values at the positions that select the format reach more of the decoders.
    for (size_t p = 3; p < 6 && p < data.size(); ++p) {
      if (next() % 2 == 0) data[p] %= 9;
    }
    MessageView view;
    ASSERT_OK(parseMessage(data.data(), data.size(), view));
    decodeOnly(decodeHubProperty, view);
    decodeOnly(decodeHubAction, view);
    decodeOnly(decodeHubAlert, view);
    decodeOnly(decodeAttachedIo, view);
    decodeOnly(decodeGenericError, view);
    decodeOnly(decodePortInformation, view);
    decodeOnly(decodePortModeInformation, view);
    decodeOnly(decodePortValue, view);
    decodeOnly(decodePortInputFormat, view);
    decodeOnly(decodePortFeedback, view);
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_hub_property_version_example);
  RUN_TEST(test_hub_property_manufacturer_name_example);
  RUN_TEST(test_hub_property_value_types);
  RUN_TEST(test_hub_action);
  RUN_TEST(test_hub_alert);
  RUN_TEST(test_attached_io);
  RUN_TEST(test_detached_io);
  RUN_TEST(test_attached_virtual_io);
  RUN_TEST(test_attached_io_unknown_values);
  RUN_TEST(test_generic_error);
  RUN_TEST(test_port_information_mode_info);
  RUN_TEST(test_port_information_combinations_example);
  RUN_TEST(test_port_information_combination_count);
  RUN_TEST(test_mode_information_name);
  RUN_TEST(test_mode_information_ranges);
  RUN_TEST(test_mode_information_symbol);
  RUN_TEST(test_mode_information_mapping);
  RUN_TEST(test_mode_information_motor_bias);
  RUN_TEST(test_mode_information_capability_bits);
  RUN_TEST(test_mode_information_value_format);
  RUN_TEST(test_value_size);
  RUN_TEST(test_mode_information_unknown_type);
  RUN_TEST(test_port_value);
  RUN_TEST(test_port_value_multiple_ports_example);
  RUN_TEST(test_port_input_format);
  RUN_TEST(test_port_feedback);
  RUN_TEST(test_port_feedback_multiple_ports);
  RUN_TEST(test_additional_bytes_are_ignored);
  RUN_TEST(test_random_input);
  return UNITY_END();
}
