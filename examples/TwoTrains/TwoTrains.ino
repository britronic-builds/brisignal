// Drives two trains at the same time with different speeds. The trains are told apart by their
// Bluetooth address. Enter "1 40" in the serial monitor to run train 1 with 40 % power.
#include <BriSignal.h>

struct Train {
  bool known = false;
  lwp3::BleAddress address;
  lwp3::BasicMotor* motor = nullptr;  // only valid while the motor is attached
  int power = 0;                      // percent
  lwp3::Color color;
};

lwp3::HubManager hubs;
Train trains[2];

Train* findTrain(const lwp3::BleAddress& address) {
  for (Train& train : trains) {
    if (train.known && train.address == address) return &train;
  }
  return nullptr;
}

void onDiscovered(const lwp3::Advertisement& adv) {
  if (adv.kind != lwp3::HubKind::TwoPortHub) return;
  if (findTrain(adv.address) == nullptr) {
    Train* free = !trains[0].known ? &trains[0] : !trains[1].known ? &trains[1] : nullptr;
    if (free == nullptr) return;
    free->known = true;
    free->address = adv.address;
  }
  hubs.connect(adv);
}

void onConnected(lwp3::Hub& hub) {
  Train* train = findTrain(hub.address());
  if (train == nullptr) return;
  Serial.printf("Train %d is \"%s\", battery %d %%\n", static_cast<int>(train - trains) + 1,
                hub.name(), hub.batteryLevel());
  hub.onDeviceAttached([train](lwp3::Port& port) {
    if (auto* motor = port.as<lwp3::BasicMotor>()) {
      train->motor = motor;
      motor->setPower(train->power);
    }
    if (auto* light = port.as<lwp3::RgbLight>()) light->setColor(train->color);
  });
  hub.onDeviceDetached([train](lwp3::Port& port) {
    if (train->motor != nullptr && &train->motor->port() == &port) train->motor = nullptr;
  });
  if (hubs.hubCount() == 2) hubs.stopScan();
}

void readCommand() {
  static char line[16];
  static size_t length = 0;
  while (Serial.available() > 0) {
    const char c = static_cast<char>(Serial.read());
    if (c != '\n' && c != '\r') {
      if (length < sizeof(line) - 1) line[length++] = c;
      continue;
    }
    line[length] = '\0';
    length = 0;
    int number;
    int power;
    if (sscanf(line, "%d %d", &number, &power) != 2 || number < 1 || number > 2) continue;
    Train& train = trains[number - 1];
    train.power = constrain(power, -100, 100);
    if (train.motor != nullptr) train.motor->setPower(train.power);
    Serial.printf("Train %d: %d %%\n", number, train.power);
  }
}

void setup() {
  Serial.begin(115200);
  trains[0].power = 40;
  trains[0].color = lwp3::Color::Green;
  trains[1].power = 60;
  trains[1].color = lwp3::Color::Blue;
  hubs.onDiscovered(onDiscovered);
  hubs.onConnected(onConnected);
  hubs.onConnectFailed([](lwp3::Hub&) { hubs.startScan(0); });
  hubs.onDisconnected([](lwp3::Hub& hub) {
    // The library searches for the train and connects again.
    if (Train* train = findTrain(hub.address())) train->motor = nullptr;
  });
  if (!hubs.begin()) {
    Serial.println("Bluetooth could not be started");
    return;
  }
  Serial.println("Press the green buttons of both hubs");
  hubs.startScan(0);
}

void loop() {
  hubs.update();
  readCommand();
}
