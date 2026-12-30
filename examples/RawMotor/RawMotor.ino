// Connects to the first 2 Port Hub and runs a motor for two seconds, using raw port commands.
// Make sure that the train cannot fall off the table.
#include <BriSignal.h>

constexpr int8_t kPower = 50;  // percent, negative = backwards
constexpr uint32_t kRunTimeMs = 2000;

lwp3::HubManager hubs;
lwp3::Port* motor = nullptr;
uint32_t startedAt = 0;
bool running = false;

// 3.32.1. StartPower is a write to mode 0 of the motor.
void setPower(int8_t power) {
  const uint8_t data[] = {static_cast<uint8_t>(power)};
  motor->writeDirectModeData(
      lwp3::kStartPowerMode, data, sizeof(data), [power](const lwp3::CommandResult& result) {
        Serial.printf("Power %d: %s\n", power, lwp3::commandStatusName(result.status));
      });
}

void onDeviceAttached(lwp3::Port& port) {
  const char* name = lwp3::ioTypeName(port.ioType());
  Serial.printf("Port %u: %s\n", port.id(), name != nullptr ? name : "unknown device");
  const bool isMotor =
      port.ioType() == lwp3::IoType::TrainMotor || port.ioType() == lwp3::IoType::Motor;
  if (!isMotor || motor != nullptr) return;
  motor = &port;
  setPower(kPower);
  startedAt = millis();
  running = true;
}

void onDeviceDetached(lwp3::Port& port) {
  if (&port != motor) return;
  motor = nullptr;
  running = false;
}

void setup() {
  Serial.begin(115200);
  hubs.onDiscovered([](const lwp3::Advertisement& adv) {
    if (adv.kind != lwp3::HubKind::TwoPortHub) return;
    if (hubs.connect(adv) != nullptr) hubs.stopScan();
  });
  hubs.onConnected([](lwp3::Hub& hub) {
    Serial.printf("Connected to \"%s\", battery %d %%\n", hub.name(), hub.batteryLevel());
    hub.onDeviceAttached(onDeviceAttached);
    hub.onDeviceDetached(onDeviceDetached);
  });
  hubs.onConnectFailed([](lwp3::Hub&) {
    Serial.println("Connection failed");
    hubs.startScan(0);
  });
  hubs.onDisconnected([](lwp3::Hub&) {
    Serial.println("Disconnected");
    motor = nullptr;
    running = false;
    hubs.startScan(0);
  });
  if (!hubs.begin()) {
    Serial.println("Bluetooth could not be started");
    return;
  }
  Serial.println("Press the button of the hub");
  hubs.startScan(0);
}

void loop() {
  hubs.update();
  if (running && millis() - startedAt >= kRunTimeMs) {
    running = false;
    setPower(lwp3::kPowerFloat);
  }
}
