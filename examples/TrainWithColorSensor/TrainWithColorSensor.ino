// A train that reacts to coloured tiles between the rails. Needs the colour and distance sensor
// 88007 at the same hub, looking down: green = go, yellow = slowly, red = stop for five seconds.
//
// The library has not been tested with a real sensor yet.
#include <BriSignal.h>

constexpr int kFast = 60;  // percent
constexpr int kSlow = 30;
constexpr uint32_t kStopTimeMs = 5000;

lwp3::HubManager hubs;
lwp3::BasicMotor* motor = nullptr;  // only valid while the devices are attached
lwp3::RgbLight* light = nullptr;
bool waiting = false;
uint32_t stoppedAt = 0;

void drive(int power) {
  if (motor != nullptr) motor->setPower(power);
}

void onColor(lwp3::ColorDistanceSensor& sensor, lwp3::Color color) {
  Serial.printf("Colour %u, distance %d mm\n", static_cast<unsigned>(color), sensor.distance());
  switch (color) {
    case lwp3::Color::Green:
      waiting = false;
      drive(kFast);
      break;
    case lwp3::Color::Yellow:
      waiting = false;
      drive(kSlow);
      break;
    case lwp3::Color::Red:
      waiting = true;
      stoppedAt = millis();
      if (motor != nullptr) motor->brake();
      break;
    default:
      return;  // the track
  }
  if (light != nullptr) light->setColor(color);
}

void onConnected(lwp3::Hub& hub) {
  Serial.printf("Connected to \"%s\"\n", hub.name());
  hub.onDeviceAttached([](lwp3::Port& port) {
    if (auto* attached = port.as<lwp3::BasicMotor>()) {
      motor = attached;
      drive(kSlow);
    }
    if (auto* attached = port.as<lwp3::RgbLight>()) light = attached;
    if (auto* sensor = port.as<lwp3::ColorDistanceSensor>()) sensor->onColor(onColor);
  });
  hub.onDeviceDetached([](lwp3::Port& port) {
    if (motor != nullptr && &motor->port() == &port) motor = nullptr;
    // Without the sensor nothing would stop the train.
    if (port.as<lwp3::ColorDistanceSensor>() != nullptr) {
      waiting = false;
      drive(0);
    }
  });
}

void setup() {
  Serial.begin(115200);
  hubs.onDiscovered([](const lwp3::Advertisement& adv) {
    if (adv.kind != lwp3::HubKind::TwoPortHub) return;
    if (hubs.connect(adv) != nullptr) hubs.stopScan();
  });
  hubs.onConnected(onConnected);
  hubs.onConnectFailed([](lwp3::Hub&) { hubs.startScan(0); });
  hubs.onDisconnected([](lwp3::Hub&) {
    motor = nullptr;
    light = nullptr;
    waiting = false;
  });
  if (!hubs.begin()) {
    Serial.println("Bluetooth could not be started");
    return;
  }
  Serial.println("Press the green button of the hub");
  hubs.startScan(0);
}

void loop() {
  hubs.update();
  if (waiting && millis() - stoppedAt >= kStopTimeMs) {
    waiting = false;
    drive(kSlow);
  }
}
