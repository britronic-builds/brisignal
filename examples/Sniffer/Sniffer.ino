// Connects to every hub and remote control in range and prints all messages as bytes and
// decoded. It also asks each device for its modes, so that the output describes it completely.
//
// Lines starting with "check" show both readings of values whose byte order or size the
// documentation leaves open. See "Beobachtungen" in docs/STATUS.md.
#include <BriSignal.h>

#include <math.h>

lwp3::HubManager hubs;

// --- Output ---------------------------------------------------------------------------------

// The documentation does not state the byte order of floats (3.25.1.).
void checkFloats(const lwp3::ByteView& range) {
  uint8_t swapped[8];
  for (size_t i = 0; i < 8; ++i) swapped[i] = range.data[(i / 4) * 4 + 3 - i % 4];
  Serial.printf("  check float: little endian %g..%g (used), big endian %g..%g\n",
                lwp3::readFloat(range.data), lwp3::readFloat(range.data + 4),
                lwp3::readFloat(swapped), lwp3::readFloat(swapped + 4));
}

void check(const uint8_t* data, size_t size) {
  lwp3::MessageView view;
  const lwp3::DecodeStatus status = lwp3::parseMessage(data, size, view);
  if (status != lwp3::DecodeStatus::Ok) {
    Serial.println("  check length: the library ignores this message");
    return;
  }
  const lwp3::ByteView& payload = view.payload;
  if (view.type == lwp3::MessageType::HubAlerts) {
    // 3.6. lists 5 bytes for this direction, 3.6.4. describes a status byte, i.e. 6.
    Serial.printf("  check alert: %u bytes, the library expects 6\n", static_cast<unsigned>(size));
  }
  if (view.type != lwp3::MessageType::PortModeInformation || payload.size < 5) return;
  switch (static_cast<lwp3::ModeInformationType>(payload.data[2])) {
    case lwp3::ModeInformationType::Raw:
    case lwp3::ModeInformationType::Percent:
    case lwp3::ModeInformationType::Si:
      if (payload.size >= 11) checkFloats({payload.data + 3, 8});
      break;
    case lwp3::ModeInformationType::Mapping:
      Serial.printf(
          "  check mapping: first byte %02X (used as input), second byte %02X (used as output)\n",
          payload.data[3], payload.data[4]);
      break;
    default:
      break;
  }
}

void onRawMessage(lwp3::Hub& hub, lwp3::MessageDirection direction, const uint8_t* data,
                  size_t size) {
  static char hex[3 * 64 + 1];
  static char text[200];
  lwp3::formatHex(data, size, hex, sizeof(hex));
  lwp3::formatMessage(data, size, text, sizeof(text));
  const bool received = direction == lwp3::MessageDirection::Received;
  Serial.printf("%8lu %02X%02X %c %s\n           %s\n", static_cast<unsigned long>(millis()),
                hub.address().bytes[4], hub.address().bytes[5], received ? '<' : '>', hex, text);
  if (received) check(data, size);
}

// --- Queries --------------------------------------------------------------------------------

// Asks one hub for everything the library can decode, a few commands at a time.
struct Interrogation {
  lwp3::Hub* hub = nullptr;
  size_t step = 0;
  size_t port = 0;
  int mode = -1;  // -1: general information
  size_t item = 0;
  uint8_t modeCount = 0;
  bool waiting = false;  // for the number of modes

  void start(lwp3::Hub& target) {
    *this = Interrogation();
    hub = &target;
  }

  void update() {
    while (hub != nullptr && !waiting && hub->queuedCommands() < 4) {
      if (!next()) {
        Serial.printf("--- all queries for \"%s\" are sent ---\n", hub->name());
        hub = nullptr;
      }
    }
  }

  bool next() {
    static const lwp3::HubProperty kProperties[] = {lwp3::HubProperty::Button,
                                                    lwp3::HubProperty::HwVersion,
                                                    lwp3::HubProperty::Rssi,
                                                    lwp3::HubProperty::BatteryType,
                                                    lwp3::HubProperty::ManufacturerName,
                                                    lwp3::HubProperty::RadioFirmwareVersion,
                                                    lwp3::HubProperty::LwpVersion,
                                                    lwp3::HubProperty::PrimaryMacAddress,
                                                    lwp3::HubProperty::HwNetworkFamily};
    static const lwp3::HubAlert kAlerts[] = {
        lwp3::HubAlert::LowVoltage, lwp3::HubAlert::HighCurrent, lwp3::HubAlert::LowSignalStrength,
        lwp3::HubAlert::OverPower};
    constexpr size_t kPropertyCount = sizeof(kProperties) / sizeof(kProperties[0]);
    constexpr size_t kAlertCount = sizeof(kAlerts) / sizeof(kAlerts[0]);

    if (step < kPropertyCount) return hub->requestProperty(kProperties[step++]);
    if (step < kPropertyCount + kAlertCount) {
      return hub->requestAlert(kAlerts[step++ - kPropertyCount]);
    }
    return nextPortQuery();
  }

  bool nextPortQuery() {
    static const lwp3::ModeInformationType kItems[] = {
        lwp3::ModeInformationType::Name,       lwp3::ModeInformationType::Raw,
        lwp3::ModeInformationType::Percent,    lwp3::ModeInformationType::Si,
        lwp3::ModeInformationType::Symbol,     lwp3::ModeInformationType::Mapping,
        lwp3::ModeInformationType::ValueFormat};
    constexpr size_t kItemCount = sizeof(kItems) / sizeof(kItems[0]);

    lwp3::Port* target = hub->portAt(port);
    if (target == nullptr) return false;
    if (mode < 0) {
      waiting = true;
      mode = 0;
      item = 0;
      modeCount = 0;
      return target->requestInformation(
          lwp3::PortInformationType::ModeInfo, [this](const lwp3::CommandResult& result) {
            waiting = false;
            lwp3::PortInformationMessage info;
            if (result.ok() &&
                lwp3::decodePortInformation(*result.reply, info) == lwp3::DecodeStatus::Ok) {
              modeCount = info.modeCount;
            }
          });
    }
    if (mode >= modeCount) {
      mode = -1;
      ++port;
      // Current value of the device in its default mode.
      return target->requestValue();
    }
    const bool queued =
        target->requestModeInformation(static_cast<uint8_t>(mode), kItems[item], nullptr);
    if (++item == kItemCount) {
      item = 0;
      ++mode;
    }
    return queued;
  }
};

Interrogation interrogations[lwp3::HubManager::kMaxHubs];

// --- Sketch ---------------------------------------------------------------------------------

void onConnected(lwp3::Hub& hub) {
  const char* kind = lwp3::hubKindName(hub.kind());
  Serial.printf("=== connected: %s \"%s\", battery %d %% ===\n",
                kind != nullptr ? kind : "unknown kind", hub.name(), hub.batteryLevel());
  // Values of all devices, whenever they change.
  hub.onDeviceAttached([](lwp3::Port& port) {
    // Voltage and current are noisy and would flood the output.
    const bool noisy =
        port.ioType() == lwp3::IoType::Voltage || port.ioType() == lwp3::IoType::Current;
    port.setInputFormat(0, noisy ? 20 : 1, true);
  });
  for (Interrogation& interrogation : interrogations) {
    if (interrogation.hub != nullptr) continue;
    interrogation.start(hub);
    break;
  }
}

void onDisconnected(lwp3::Hub& hub) {
  Serial.println("=== disconnected ===");
  for (Interrogation& interrogation : interrogations) {
    if (interrogation.hub == &hub) interrogation.hub = nullptr;
  }
}

void setup() {
  Serial.begin(115200);
  hubs.onRawMessage(onRawMessage);
  hubs.onDiscovered([](const lwp3::Advertisement& adv) {
    static char hex[40];
    const uint8_t* a = adv.address.bytes;
    const char* kind = lwp3::hubKindName(adv.kind);
    Serial.printf("=== found: %s \"%s\" %02X:%02X:%02X:%02X:%02X:%02X, %d dBm ===\n",
                  kind != nullptr ? kind : "unknown kind", adv.name, a[0], a[1], a[2], a[3], a[4],
                  a[5], adv.rssi);
    const uint8_t fields[] = {static_cast<uint8_t>(adv.buttonPressed),
                              static_cast<uint8_t>(adv.kind),
                              adv.data.capabilities,
                              adv.data.lastNetworkId,
                              adv.data.status,
                              adv.data.option};
    lwp3::formatHex(fields, sizeof(fields), hex, sizeof(hex));
    Serial.printf("  manufacturer data: %s\n", hex);
    hubs.connect(adv);
  });
  hubs.onConnected(onConnected);
  hubs.onConnectFailed([](lwp3::Hub&) {
    Serial.println("=== connection failed ===");
    hubs.startScan(0);  // reports the device again
  });
  hubs.onDisconnected([](lwp3::Hub& hub) {
    onDisconnected(hub);
    hubs.startScan(0);
  });
  if (!hubs.begin()) {
    Serial.println("Bluetooth could not be started");
    return;
  }
  Serial.println("Press the button of the hub or the remote control");
  hubs.startScan(0);
}

void loop() {
  hubs.update();
  for (Interrogation& interrogation : interrogations) interrogation.update();
}
