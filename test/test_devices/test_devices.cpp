// Device classes. The messages of the colour and distance sensor and the light follow Legoino;
// there is no recording of them.
#include "../support/HubFixture.h"

using namespace lwp3;
using namespace fixture;

namespace {

Fixture* f;

void receive(const Bytes& data) {
  f->transport.notify(0, data);
  f->run();
}

template <typename T>
T& device(Hub& hub, int port, int type) {
  receive(attached(port, type));
  T* result = hub.port(static_cast<uint8_t>(port))->as<T>();
  TEST_ASSERT_NOT_NULL(result);
  return *result;
}

Bytes accepted(int port) { return message({0x82, port, 0x0A}); }

// Runs, checks the command that is sent and answers it.
void expect(const char* command, const Bytes& answer) {
  f->run();
  ASSERT_TEXT(command, f->written());
  receive(answer);
}
void expectNothing() {
  f->run(2);
  ASSERT_TEXT("", f->written());
}

Bytes format(int port, int mode, int delta, bool notify) {
  return message({0x47, port, mode, delta, 0, 0, 0, notify ? 1 : 0});
}

// A device class of an application.
class Tone final : public Device {
 public:
  explicit Tone(Port& port) : Device(port) { ++alive; }
  ~Tone() override { --alive; }
  static bool supports(IoType type) { return type == IoType::PiezoTone; }
  static int alive;
};
int Tone::alive = 0;

class OtherTone final : public Device {
 public:
  explicit OtherTone(Port& port) : Device(port) {}
  static bool supports(IoType type) { return type == IoType::PiezoTone; }
};

}  // namespace

void setUp() { f = new Fixture(); }
void tearDown() { delete f; }

static void test_as_checks_the_type() {
  Hub& hub = f->connect();
  BasicMotor& motor = device<BasicMotor>(hub, 0, 0x02);
  Port& port = *hub.port(0);
  TEST_ASSERT_EQUAL_PTR(&motor, port.as<BasicMotor>());
  TEST_ASSERT_EQUAL_PTR(&port, &motor.port());
  TEST_ASSERT_NULL(port.as<Light>());
  TEST_ASSERT_NULL(port.as<RgbLight>());
  TEST_ASSERT_NULL(port.as<ColorDistanceSensor>());
  TEST_ASSERT_NULL(port.as<RemoteButtons>());
  TEST_ASSERT_NULL(port.as<VoltageSensor>());
  device<BasicMotor>(hub, 1, 0x01);  // simple motor
  receive(attached(2, 0x2A));        // unknown devices have no class, but a port
  TEST_ASSERT_NULL(hub.port(2)->as<BasicMotor>());
  const uint8_t data[] = {5};
  TEST_ASSERT_TRUE(hub.port(2)->writeDirectModeData(1, data, 1));
}

static void test_own_device_class() {
  Hub& hub = f->connect();
  device<Tone>(hub, 0, 0x16);
  TEST_ASSERT_NULL(hub.port(0)->as<OtherTone>());  // the port is used by Tone
  TEST_ASSERT_EQUAL_INT(1, Tone::alive);
  hub.onDeviceAttached([](Port&) {});
  hub.onDeviceDetached([](Port& port) {
    TEST_ASSERT_NOT_NULL(port.as<Tone>());
    TEST_ASSERT_EQUAL_INT(1, Tone::alive);
    f->log += "detached; ";
  });
  f->run();
  receive(detached(0));
  ASSERT_TEXT("detached; ", f->take());
  TEST_ASSERT_EQUAL_INT(0, Tone::alive);
  device<Tone>(hub, 0, 0x16);
  f->transport.dropConnection(0);
  f->run();
  TEST_ASSERT_EQUAL_INT(0, Tone::alive);
}

static void test_motor() {
  BasicMotor& motor = device<BasicMotor>(f->connect(), 1, 0x02);
  TEST_ASSERT_TRUE(motor.setPower(50));
  TEST_ASSERT_EQUAL_INT(50, motor.power());
  expect("08 00 81 01 11 51 00 32", accepted(1));
  motor.setPower(-1000);
  TEST_ASSERT_EQUAL_INT(-100, motor.power());
  expect("08 00 81 01 11 51 00 9C", accepted(1));
  motor.setPower(127);  // must not become "brake"
  expect("08 00 81 01 11 51 00 64", accepted(1));
  motor.brake();
  TEST_ASSERT_EQUAL_INT(0, motor.power());
  expect("08 00 81 01 11 51 00 7F", accepted(1));
  motor.stop();
  expect("08 00 81 01 11 51 00 00", accepted(1));
  expectNothing();
}

static void test_only_latest_power_is_sent() {
  Hub& hub = f->connect();
  BasicMotor& motor = device<BasicMotor>(hub, 1, 0x02);
  BasicMotor& other = device<BasicMotor>(hub, 0, 0x02);
  motor.setPower(1);
  f->run();  // is on its way, so it cannot be replaced
  for (int i = 2; i < 60; ++i) {
    TEST_ASSERT_TRUE(motor.setPower(i));
    TEST_ASSERT_TRUE(other.setPower(-i));
  }
  motor.stop([](const CommandResult& result) {
    f->log += std::string("stop ") + commandStatusName(result.status) + "; ";
  });
  TEST_ASSERT_EQUAL_UINT(3, hub.queuedCommands());
  motor.setPower(7);  // the command with the callback has to be sent
  TEST_ASSERT_EQUAL_UINT(4, hub.queuedCommands());
  expect("08 00 81 01 11 51 00 01", accepted(1));
  expect("08 00 81 01 11 51 00 00", accepted(1));
  ASSERT_TEXT("stop ok; ", f->take());
  expect("08 00 81 00 11 51 00 C5", accepted(0));
  expect("08 00 81 01 11 51 00 07", accepted(1));
  expectNothing();
}

static void test_replaced_command_gets_the_full_time() {
  BasicMotor& motor = device<BasicMotor>(f->connect(), 1, 0x02);
  f->transport.setWriteFails(true);  // the BLE stack is busy
  motor.setPower(60);
  f->run(2, 900);
  motor.stop();
  f->run(1, 900);
  f->transport.setWriteFails(false);
  expect("08 00 81 01 11 51 00 00", accepted(1));
}

static void test_motor_after_detach() {
  Hub& hub = f->connect();
  BasicMotor& motor = device<BasicMotor>(hub, 1, 0x02);
  hub.onDeviceAttached([](Port&) {});
  hub.onDeviceDetached([&motor](Port& port) {
    TEST_ASSERT_EQUAL_PTR(&motor, port.as<BasicMotor>());
    TEST_ASSERT_FALSE(motor.setPower(10));
    f->log += "detached; ";
  });
  f->run();
  receive(detached(1));
  ASSERT_TEXT("detached; ", f->take());
}

static void test_light() {
  Light& light = device<Light>(f->connect(), 1, 0x08);
  light.setBrightness(40);
  expect("08 00 81 01 11 51 00 28", accepted(1));
  light.setBrightness(101);
  TEST_ASSERT_EQUAL_INT(100, light.brightness());
  expect("08 00 81 01 11 51 00 64", accepted(1));
  light.setBrightness(-1);
  expect("08 00 81 01 11 51 00 00", accepted(1));
}

static void test_rgb_light() {
  RgbLight& light = device<RgbLight>(f->connect(), 50, 0x17);
  TEST_ASSERT_TRUE(light.setColor(Color::Red));
  expect("0A 00 41 32 00 01 00 00 00 00", format(50, 0, 1, false));
  expect("08 00 81 32 11 51 00 09", accepted(50));
  light.setColor(Color::Green);  // the mode is known
  expect("08 00 81 32 11 51 00 06", accepted(50));
  // 6.1.: "Port ID, Startup and Completion Information, 0x51, 0x01, 0x30, 0x47, 0x55"
  light.setRgb(0x30, 0x47, 0x55);
  light.off();  // both are sent, in this order, because the modes differ
  expect("0A 00 41 32 01 01 00 00 00 00", format(50, 1, 1, false));
  expect("0A 00 81 32 11 51 01 30 47 55", accepted(50));
  expect("0A 00 41 32 00 01 00 00 00 00", format(50, 0, 1, false));
  expect("08 00 81 32 11 51 00 00", accepted(50));
  TEST_ASSERT_FALSE(light.setColor(Color::None));
  TEST_ASSERT_FALSE(light.setColor(static_cast<Color>(11)));
  expectNothing();
}

static void test_rgb_light_when_mode_is_refused() {
  RgbLight& light = device<RgbLight>(f->connect(), 50, 0x17);
  const auto log = [](const char* name) {
    return [name](const CommandResult& result) {
      f->log += std::string(name) + " " + commandStatusName(result.status) + "; ";
    };
  };
  light.setColor(Color::Red, log("red"));
  light.setRgb(1, 2, 3, log("rgb"));
  light.setRgb(4, 5, 6, log("rgb"));
  light.off(log("off"));
  expect("0A 00 41 32 00 01 00 00 00 00", format(50, 0, 1, false));
  expect("08 00 81 32 11 51 00 09", accepted(50));
  // The values for this mode are not sent, but the ones after the next selection are.
  expect("0A 00 41 32 01 01 00 00 00 00", message({0x05, 0x41, 0x06}));
  ASSERT_TEXT("red ok; rgb error; rgb error; ", f->take());
  expect("0A 00 41 32 00 01 00 00 00 00", format(50, 0, 1, false));
  expect("08 00 81 32 11 51 00 00", accepted(50));
  ASSERT_TEXT("off ok; ", f->take());

  light.setRgb(1, 2, 3, log("rgb"));
  expect("0A 00 41 32 01 01 00 00 00 00", message({0x05, 0x41, 0x06}));
  expectNothing();
  light.setRgb(1, 2, 3, log("rgb"));  // tries to select the mode again
  expect("0A 00 41 32 01 01 00 00 00 00", format(50, 1, 1, false));
  expect("0A 00 81 32 11 51 01 01 02 03", accepted(50));
  ASSERT_TEXT("rgb error; rgb ok; ", f->take());
}

static void test_color_distance_sensor() {
  ColorDistanceSensor& sensor = device<ColorDistanceSensor>(f->connect(), 1, 0x25);
  ASSERT_ENUM(Color::None, sensor.color());
  TEST_ASSERT_EQUAL_INT(-1, sensor.distance());
  sensor.onColor([](ColorDistanceSensor&, Color color) {
    f->log += "color " + std::to_string(static_cast<int>(color)) + "; ";
  });
  sensor.onDistance([](ColorDistanceSensor&, int millimeters) {
    f->log += std::to_string(millimeters) + " mm; ";
  });
  receive(message({0x45, 1, 0x09, 0x03, 0xFF, 0x00}));  // not in this mode yet
  ASSERT_TEXT("", f->take());
  expect("0A 00 41 01 08 01 00 00 00 01", format(1, 8, 1, true));
  // One subscription for both. The first value is requested.
  expect("05 00 21 01 00", message({0x45, 1, 0x00, 0x05, 0xFF, 0x00}));
  ASSERT_TEXT("color 0; 107 mm; ", f->take());
  f->run();
  f->written();
  receive(message({0x45, 1, 0x00, 0x05, 0xFF, 0x00}));
  ASSERT_TEXT("", f->take());

  receive(message({0x45, 1, 0x09, 0x03, 0xFF, 0x00}));  // red, 3 inches
  ASSERT_TEXT("color 9; 56 mm; ", f->take());
  receive(message({0x45, 1, 0x09, 0x03, 0xFF, 0x00}));
  ASSERT_TEXT("", f->take());
  receive(message({0x45, 1, 0x05, 0x03, 0xFF, 0x02}));  // 3 1/2 inches
  ASSERT_TEXT("color 6; 68 mm; ", f->take());           // reported as 5, means green
  receive(message({0x45, 1, 0x01, 0x00, 0xFF, 0x0A}));  // nearer than the offset
  ASSERT_TEXT("color 2; 0 mm; ", f->take());
  receive(message({0x45, 1, 0xFF, 0x0A, 0x00, 0x00}));
  ASSERT_TEXT("color 255; 234 mm; ", f->take());
  ASSERT_ENUM(Color::None, sensor.color());
  receive(message({0x45, 1, 0x09, 0x03}));  // too short
  ASSERT_TEXT("", f->take());
}

static void test_remote_buttons() {
  Hub& hub = f->connect();
  // The order of the messages does not matter.
  RemoteButtons& right = device<RemoteButtons>(hub, 1, 0x37);
  RemoteButtons& left = device<RemoteButtons>(hub, 0, 0x37);
  const auto log = [](RemoteButtons& buttons, RemoteButton button) {
    f->log += std::string(remoteSideName(buttons.side())) + " " + remoteButtonName(button) + "; ";
  };
  TEST_ASSERT_TRUE(left.onButton(log));
  TEST_ASSERT_TRUE(right.onButton(log));
  expect("0A 00 41 00 00 01 00 00 00 01", format(0, 0, 1, true));
  expect("0A 00 41 01 00 01 00 00 00 01", format(1, 0, 1, true));
  receive(message({0x45, 0, 0x00}));  // initial value
  ASSERT_TEXT("", f->take());
  receive(message({0x45, 0, 0x01}));
  ASSERT_ENUM(RemoteButton::Plus, left.button());
  receive(message({0x45, 0, 0x01}));
  receive(message({0x45, 1, 0xFF}));
  receive(message({0x45, 0, 0x00}));
  receive(message({0x45, 0, 0x7F}));
  receive(message({0x45, 0, 0x33}));  // unknown
  ASSERT_TEXT("left plus; right minus; left released; left stop; ", f->take());
}

static void test_voltage_sensor() {
  VoltageSensor& sensor = device<VoltageSensor>(f->connect(), 60, 0x14);
  const auto log = [](VoltageSensor&, int millivolts) {
    f->log += std::to_string(millivolts) + " mV; ";
  };
  const auto range = [](int type, float max) {
    Bytes result = message({0x44, 60, 0, type, 0, 0, 0, 0, 0, 0, 0, 0});
    writeFloat(&result[10], max);
    return result;
  };
  sensor.onVoltage(log);
  expect("06 00 22 3C 00 01", range(1, 1000));
  expect("06 00 22 3C 00 03", message({0x05, 0x22, 0x06}));  // refused
  expect("0A 00 41 3C 00 0A 00 00 00 01", format(60, 0, 10, true));
  expect("05 00 21 3C 00", message({0x45, 60, 0xF4, 0x01}));
  TEST_ASSERT_EQUAL_INT(-1, sensor.millivolts());  // the scale is not known
  sensor.onVoltage(log);
  expect("06 00 22 3C 00 03", range(3, 5000));  // only what is missing
  ASSERT_TEXT("2500 mV; ", f->take());
  receive(message({0x45, 60, 0xF4, 0x01}));
  receive(message({0x45, 60, 0xE8, 0x03}));
  ASSERT_TEXT("5000 mV; ", f->take());
  expectNothing();
}

// --- Hub ------------------------------------------------------------------------------------

static void test_hub_button_and_battery() {
  Hub& hub = f->connect();
  hub.onButton([](Hub&, bool pressed) { f->log += pressed ? "pressed; " : "released; "; });
  hub.onBatteryLevel([](Hub&, int percent) { f->log += std::to_string(percent) + " %; "; });
  f->run(2);
  ASSERT_TEXT("05 00 01 02 02", f->written());
  ASSERT_TEXT("05 00 01 06 02", f->written());
  receive(message({0x01, 0x02, 0x06, 0x00}));
  receive(message({0x01, 0x02, 0x06, 0x01}));
  TEST_ASSERT_TRUE(hub.isButtonPressed());
  receive(message({0x01, 0x02, 0x06, 0x00}));
  receive(message({0x01, 0x06, 0x06, 0x64}));  // unchanged
  receive(message({0x01, 0x06, 0x06, 0x5A}));
  ASSERT_TEXT("pressed; released; 90 %; ", f->take());
  hub.onButton(nullptr);
  f->run();
  ASSERT_TEXT("05 00 01 02 03", f->written());
}

static void test_hub_name() {
  Hub& hub = f->connect();
  TEST_ASSERT_TRUE(hub.setName("Zug", [&hub](const CommandResult& result) {
    f->log += std::string(commandStatusName(result.status)) + " " + hub.name() + "; ";
  }));
  f->run();
  ASSERT_TEXT("08 00 01 01 01 5A 75 67", f->written());
  expect("05 00 01 01 05", message({0x01, 0x01, 0x06, 'Z', 'u', 'g'}));
  ASSERT_TEXT("ok Zug; ", f->take());
  TEST_ASSERT_FALSE(hub.setName(""));
  TEST_ASSERT_FALSE(hub.setName("123456789012345"));
  expectNothing();
}

static void test_switch_off() {
  TEST_ASSERT_TRUE(f->connect().switchOff());
  f->run();
  ASSERT_TEXT("04 00 02 01", f->written());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_as_checks_the_type);
  RUN_TEST(test_own_device_class);
  RUN_TEST(test_motor);
  RUN_TEST(test_only_latest_power_is_sent);
  RUN_TEST(test_replaced_command_gets_the_full_time);
  RUN_TEST(test_motor_after_detach);
  RUN_TEST(test_light);
  RUN_TEST(test_rgb_light);
  RUN_TEST(test_rgb_light_when_mode_is_refused);
  RUN_TEST(test_color_distance_sensor);
  RUN_TEST(test_remote_buttons);
  RUN_TEST(test_voltage_sensor);
  RUN_TEST(test_hub_button_and_battery);
  RUN_TEST(test_hub_name);
  RUN_TEST(test_switch_off);
  return UNITY_END();
}
