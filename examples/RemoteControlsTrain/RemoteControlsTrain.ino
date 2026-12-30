// Drives a train with the remote control 88010. Left side: plus and minus change the speed, the
// red button stops. Right side: plus and minus change the colour of the lights, red = off.
//
// Press the green buttons of the train hub and the remote control in any order.
#include <BriSignal.h>

constexpr int kPowerStep = 10;  // percent

lwp3::HubManager hubs;
lwp3::Hub* train = nullptr;   // while it is connected
lwp3::Hub* remote = nullptr;  // while it is connected
int power = 0;
int color = static_cast<int>(lwp3::Color::Green);

void applyPower() {
  lwp3::Port* port = train != nullptr ? train->findPort(lwp3::IoType::TrainMotor) : nullptr;
  if (port != nullptr) port->as<lwp3::BasicMotor>()->setPower(power);
  Serial.printf("Power %d %%\n", power);
}

void applyColor() {
  for (lwp3::Hub* hub : {train, remote}) {
    lwp3::Port* port = hub != nullptr ? hub->findPort(lwp3::IoType::RgbLight) : nullptr;
    if (port != nullptr) port->as<lwp3::RgbLight>()->setColor(static_cast<lwp3::Color>(color));
  }
}

void onButton(lwp3::RemoteButtons& buttons, lwp3::RemoteButton button) {
  int change = 0;
  switch (button) {
    case lwp3::RemoteButton::Plus:
      change = 1;
      break;
    case lwp3::RemoteButton::Minus:
      change = -1;
      break;
    case lwp3::RemoteButton::Stop:
      break;
    case lwp3::RemoteButton::Released:
      return;
  }
  if (buttons.side() == lwp3::RemoteSide::Left) {
    power = change == 0 ? 0 : constrain(power + change * kPowerStep, -100, 100);
    applyPower();
  } else {
    constexpr int kLastColor = static_cast<int>(lwp3::Color::White);
    color = change == 0 ? 0 : constrain(color + change, 1, kLastColor);  // 0 = off
    applyColor();
  }
}

void onDeviceAttached(lwp3::Port& port) {
  // Both sides have to be activated, otherwise the remote control sends nothing.
  if (auto* buttons = port.as<lwp3::RemoteButtons>()) buttons->onButton(onButton);
  if (auto* light = port.as<lwp3::RgbLight>()) light->setColor(static_cast<lwp3::Color>(color));
}

// The hub or remote control that is still missing.
bool isWanted(lwp3::HubKind kind) {
  return (kind == lwp3::HubKind::TwoPortHub && train == nullptr) ||
         (kind == lwp3::HubKind::Handset && remote == nullptr);
}

void setup() {
  Serial.begin(115200);
  hubs.onDiscovered([](const lwp3::Advertisement& adv) {
    if (isWanted(adv.kind)) hubs.connect(adv);
  });
  hubs.onConnected([](lwp3::Hub& hub) {
    Serial.printf("Connected to \"%s\", battery %d %%\n", hub.name(), hub.batteryLevel());
    lwp3::Hub*& slot = hub.kind() == lwp3::HubKind::Handset ? remote : train;
    if (slot != nullptr) {  // two devices of the same kind were found at once
      hub.disconnect();
      return;
    }
    slot = &hub;
    hub.onDeviceAttached(onDeviceAttached);
    if (train != nullptr && remote != nullptr) hubs.stopScan();
  });
  hubs.onConnectFailed([](lwp3::Hub&) { hubs.startScan(0); });
  hubs.onDisconnected([](lwp3::Hub& hub) {
    // The library searches for the lost device and connects again.
    if (&hub == train) {
      train = nullptr;
      power = 0;
    }
    if (&hub == remote) {
      remote = nullptr;
      power = 0;
      applyPower();  // nobody could stop the train any more
    }
  });
  if (!hubs.begin()) {
    Serial.println("Bluetooth could not be started");
    return;
  }
  Serial.println("Press the green buttons of the train hub and the remote control");
  hubs.startScan(0);
}

void loop() { hubs.update(); }
