// Lists all LEGO hubs and remote controls in range. Switch the devices on by pressing their
// button; they are only visible for a short time and while no other device is connected.
#include <BriSignal.h>

lwp3::HubManager hubs;

void onDiscovered(const lwp3::Advertisement& adv) {
  const uint8_t* a = adv.address.bytes;
  const char* kind = lwp3::hubKindName(adv.kind);
  Serial.printf("%02X:%02X:%02X:%02X:%02X:%02X  %4d dBm  %-16s  \"%s\"%s\n", a[0], a[1], a[2], a[3],
                a[4], a[5], adv.rssi, kind != nullptr ? kind : "unknown kind", adv.name,
                adv.buttonPressed ? "  button pressed" : "");
}

void setup() {
  Serial.begin(115200);
  hubs.onDiscovered(onDiscovered);
  hubs.onScanEnded([] {
    Serial.println("--- new scan ---");
    hubs.startScan(15000);
  });
  if (!hubs.begin()) {
    Serial.println("Bluetooth could not be started");
    return;
  }
  hubs.startScan(15000);  // milliseconds
}

void loop() { hubs.update(); }
