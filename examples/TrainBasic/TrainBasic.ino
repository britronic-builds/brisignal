// Drives a train forwards and backwards. The light of the hub shows what happens: green =
// forwards, blue = backwards, red = stop. The green button of the hub pauses the train.
//
// If the hub is switched off and on again, the library connects again by itself.
#include <BriSignal.h>

struct Step {
  int power;  // percent, negative = backwards
  lwp3::Color color;
  uint32_t durationMs;
};

constexpr Step kSteps[] = {
    {50, lwp3::Color::Green, 3000},
    {0, lwp3::Color::Red, 2000},
    {-50, lwp3::Color::Blue, 3000},
    {0, lwp3::Color::Red, 2000},
};
constexpr size_t kStepCount = sizeof(kSteps) / sizeof(kSteps[0]);

lwp3::HubManager hubs;
lwp3::BasicMotor* motor = nullptr;  // only valid while the motor is attached
lwp3::RgbLight* light = nullptr;
size_t step = 0;
uint32_t stepStart = 0;
bool paused = false;

void show(int power, lwp3::Color color) {
  if (motor != nullptr) motor->setPower(power);
  if (light != nullptr) light->setColor(color);
}

void startStep(size_t index) {
  step = index;
  stepStart = millis();
  show(kSteps[step].power, kSteps[step].color);
}

void onConnected(lwp3::Hub& hub) {
  Serial.printf("Connected to \"%s\", battery %d %%\n", hub.name(), hub.batteryLevel());
  hub.onDeviceAttached([](lwp3::Port& port) {
    if (auto* attached = port.as<lwp3::BasicMotor>()) motor = attached;
    if (auto* attached = port.as<lwp3::RgbLight>()) light = attached;
    if (paused) {
      show(0, lwp3::Color::Yellow);
    } else {
      startStep(0);
    }
  });
  hub.onDeviceDetached([](lwp3::Port& port) {
    if (motor != nullptr && &motor->port() == &port) motor = nullptr;
  });
  hub.onButton([](lwp3::Hub&, bool pressed) {
    if (!pressed) return;
    paused = !paused;
    if (paused) {
      show(0, lwp3::Color::Yellow);
    } else {
      startStep(0);
    }
  });
  hub.onBatteryLevel([](lwp3::Hub&, int percent) { Serial.printf("Battery %d %%\n", percent); });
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
    Serial.println("Connection lost, searching ...");
    motor = nullptr;
    light = nullptr;
    paused = false;  // the button may have been pressed to switch the hub off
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
  if (motor == nullptr || paused) return;
  if (millis() - stepStart >= kSteps[step].durationMs) startStep((step + 1) % kStepCount);
}
