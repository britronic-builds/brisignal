// SPDX-License-Identifier: GPL-3.0-only
#ifdef ARDUINO

#include "NimbleTransport.h"

#include <Arduino.h>
#include <NimBLEDevice.h>

#include <algorithm>
#include <atomic>

#include "../protocol/Constants.h"

#if defined(LWP3_MAX_HUBS) && NIMBLE_MAX_CONNECTIONS < LWP3_MAX_HUBS
#error "LWP3_MAX_HUBS exceeds the connections of NimBLE. See 'Number of connections' in README.md"
#endif

namespace lwp3 {

namespace {

constexpr size_t kSlots = NIMBLE_MAX_CONNECTIONS;
constexpr uint32_t kConnectTimeoutMs = 5000;

// LWP messages from hubs have at most 21 bytes (3.24.), apart from long texts.
constexpr size_t kMaxNotificationSize = 64;
constexpr size_t kMaxNameSize = 32;
constexpr size_t kMaxManufacturerDataSize = 16;

// Every connection causes at most two events that must not be lost, a scan one.
constexpr size_t kReservedEvents = 2 * kSlots + 4;
constexpr size_t kEventQueueSize = 40 + kReservedEvents;

constexpr uint32_t kSetupTaskStackSize = 5120;
constexpr UBaseType_t kSetupTaskPriority = 2;

struct Event {
  enum Type : uint8_t { Scan, ScanEnded, Connected, Disconnected, Notification };
  struct ScanData {
    BleAddress address;
    int8_t rssi;
    uint8_t manufacturerDataSize;
    uint8_t manufacturerData[kMaxManufacturerDataSize];
    char name[kMaxNameSize];
  };

  Event() {}  // leaves the content of the union uninitialised

  Type type = Scan;
  uint8_t slot = 0;
  uint8_t size = 0;  // of the notification
  union {
    ScanData scan;
    uint8_t data[kMaxNotificationSize];
  };
};

enum class Phase : uint8_t { Idle, Linking, Linked };

struct Slot {
  // Used by the caller of the transport only.
  bool used = false;  // from connect() until the Disconnected event is delivered
  ConnectionState state = ConnectionState::Disconnected;
  BleAddress address;

  // Written by the setup task before the slot becomes Connected.
  NimBLEClient* client = nullptr;
  NimBLERemoteCharacteristic* characteristic = nullptr;

  std::atomic<Phase> phase{Phase::Idle};
  std::atomic<bool> cancelled{false};
  std::atomic<bool> linkClosed{false};
  // The setup task and the BLE connection both use the slot. The last one to finish queues the
  // Disconnected event, so that no late event can affect the next connection of this slot.
  std::atomic<uint8_t> users{0};
};

Slot slots[kSlots];
QueueHandle_t events = nullptr;
QueueHandle_t requests = nullptr;  // slot numbers for the setup task
std::atomic<uint32_t> dropped{0};

// For events that may get lost if the application does not call update() in time.
bool postOptional(const Event& event) {
  return uxQueueSpacesAvailable(events) > kReservedEvents &&
         xQueueSend(events, &event, 0) == pdTRUE;
}

void postControl(Event::Type type, uint8_t slot) {
  Event event;
  event.type = type;
  event.slot = slot;
  xQueueSend(events, &event, 0);  // the reserve keeps room for it
}

void releaseSlot(uint8_t slot) {
  if (slots[slot].users.fetch_sub(1) == 1) postControl(Event::Disconnected, slot);
}

// There is no BLE connection, or no longer.
void closeLink(uint8_t slot) {
  if (!slots[slot].linkClosed.exchange(true)) releaseSlot(slot);
}

// --- Callbacks in the BLE task --------------------------------------------------------------

class ScanCallbacks final : public NimBLEScanCallbacks {
 public:
  void onResult(const NimBLEAdvertisedDevice* device) override {
    static const NimBLEUUID service(kServiceUuid);
    if (!device->isAdvertisingService(service)) return;

    Event event;
    event.type = Event::Scan;
    event.scan = Event::ScanData();
    const NimBLEAddress& address = device->getAddress();
    for (size_t i = 0; i < sizeof(event.scan.address.bytes); ++i) {
      event.scan.address.bytes[i] = address.getVal()[sizeof(event.scan.address.bytes) - 1 - i];
    }
    event.scan.address.type = address.getType();
    event.scan.rssi = device->getRSSI();
    const std::string data = device->getManufacturerData();
    event.scan.manufacturerDataSize =
        static_cast<uint8_t>(std::min(data.size(), kMaxManufacturerDataSize));
    memcpy(event.scan.manufacturerData, data.data(), event.scan.manufacturerDataSize);
    const std::string name = device->getName();
    memcpy(event.scan.name, name.data(), std::min(name.size(), kMaxNameSize - 1));
    postOptional(event);  // the device advertises again
  }

  // Not called after NimBLEScan::stop().
  void onScanEnd(const NimBLEScanResults&, int) override { postControl(Event::ScanEnded, 0); }
};

class ClientCallbacks final : public NimBLEClientCallbacks {
 public:
  void onDisconnect(NimBLEClient* client, int) override {
    for (uint8_t i = 0; i < kSlots; ++i) {
      if (slots[i].client == client) closeLink(i);
    }
  }
};

ScanCallbacks scanCallbacks;
ClientCallbacks clientCallbacks;

void postNotification(uint8_t slot, const uint8_t* data, size_t size) {
  if (size > kMaxNotificationSize) {
    ++dropped;
    return;
  }
  Event event;
  event.type = Event::Notification;
  event.slot = slot;
  event.size = static_cast<uint8_t>(size);
  memcpy(event.data, data, size);
  if (!postOptional(event)) ++dropped;
}

// --- Setup task -----------------------------------------------------------------------------

NimBLEAddress toNimble(const BleAddress& address) {
  uint8_t bytes[sizeof(address.bytes)];
  for (size_t i = 0; i < sizeof(bytes); ++i) bytes[i] = address.bytes[sizeof(bytes) - 1 - i];
  ble_addr_t result;
  result.type = address.type;
  memcpy(result.val, bytes, sizeof(bytes));
  return NimBLEAddress(result);
}

bool link(Slot& slot) {
  if (slot.client == nullptr) {
    slot.client = NimBLEDevice::createClient();
    if (slot.client == nullptr) return false;
    slot.client->setClientCallbacks(&clientCallbacks, false);
    slot.client->setConnectTimeout(kConnectTimeoutMs);
  }
  // NimBLE reports the end of the previous connection shortly before the client is released.
  for (int i = 0; i < 100 && slot.client->getConnHandle() != BLE_HS_CONN_HANDLE_NONE; ++i) {
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  slot.phase = Phase::Linking;
  return !slot.cancelled && slot.client->connect(toNimble(slot.address));
}

bool subscribe(uint8_t index) {
  Slot& slot = slots[index];
  // 3.: the LWP service has a single characteristic.
  NimBLERemoteService* service = slot.client->getService(NimBLEUUID(kServiceUuid));
  if (service == nullptr) return false;
  NimBLERemoteCharacteristic* characteristic =
      service->getCharacteristic(NimBLEUUID(kCharacteristicUuid));
  if (characteristic == nullptr || !characteristic->canNotify()) return false;
  slot.characteristic = characteristic;
  return characteristic->subscribe(
      true, [index](NimBLERemoteCharacteristic*, uint8_t* data, size_t size, bool) {
        postNotification(index, data, size);
      });
}

void setUp(uint8_t index) {
  Slot& slot = slots[index];
  if (!link(slot)) {
    slot.phase = Phase::Idle;
    closeLink(index);
    return;
  }
  slot.phase = Phase::Linked;
  if (!slot.cancelled && subscribe(index) && !slot.cancelled) {
    postControl(Event::Connected, index);
    return;
  }
  // onDisconnect() closes the link, or has already done so if the connection was lost.
  if (!slot.client->disconnect()) closeLink(index);
}

void setupTask(void*) {
  uint8_t index;
  for (;;) {
    if (xQueueReceive(requests, &index, portMAX_DELAY) != pdTRUE) continue;
    setUp(index);
    releaseSlot(index);  // the slot must not be used after this
  }
}

}  // namespace

// --- NimbleTransport ------------------------------------------------------------------------

NimbleTransport& NimbleTransport::instance() {
  static NimbleTransport transport;
  return transport;
}

size_t NimbleTransport::maxConnections() { return kSlots; }

uint32_t NimbleTransport::droppedNotifications() const { return dropped; }

bool NimbleTransport::begin() {
  if (started_) return true;
  if (!NimBLEDevice::init("")) return false;
  if (events == nullptr) events = xQueueCreate(kEventQueueSize, sizeof(Event));
  if (requests == nullptr) requests = xQueueCreate(kSlots, sizeof(uint8_t));
  if (events == nullptr || requests == nullptr) return false;
  if (xTaskCreate(setupTask, "lwp3", kSetupTaskStackSize, nullptr, kSetupTaskPriority, nullptr) !=
      pdPASS) {
    return false;
  }
  NimBLEScan* scan = NimBLEDevice::getScan();
  // Repeated reports are needed to notice the button of a hub.
  scan->setScanCallbacks(&scanCallbacks, true);
  scan->setMaxResults(0);  // report only, do not store
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(50);  // leaves time for existing connections
  started_ = true;
  return true;
}

void NimbleTransport::update() {
  if (!started_) return;

  // Events that arrive meanwhile are left for the next call, so that this one ends.
  UBaseType_t count = uxQueueMessagesWaiting(events);
  Event event;
  while (count-- > 0 && xQueueReceive(events, &event, 0) == pdTRUE) {
    Slot& slot = slots[event.slot];
    switch (event.type) {
      case Event::Scan: {
        if (!scanning_ || listener_ == nullptr) break;
        ScanResult result;
        result.address = event.scan.address;
        result.rssi = event.scan.rssi;
        result.name = event.scan.name;
        result.manufacturerData = event.scan.manufacturerData;
        result.manufacturerDataSize = event.scan.manufacturerDataSize;
        listener_->onScanResult(result);
        break;
      }
      case Event::ScanEnded:
        // Ignored if stopScan() was called in the meantime, which reports the end itself.
        if (!scanning_) break;
        scanning_ = false;
        if (listener_ != nullptr) listener_->onScanEnded();
        break;
      case Event::Notification:
      case Event::Connected:
        // Hubs send the first notifications before the setup task has finished. They prove that
        // the connection is usable.
        if (slot.used && slot.state == ConnectionState::Connecting) {
          slot.state = ConnectionState::Connected;
          if (listener_ != nullptr) {
            listener_->onConnectionStateChanged(event.slot, ConnectionState::Connected);
          }
        }
        if (event.type == Event::Notification && slot.state == ConnectionState::Connected &&
            listener_ != nullptr) {
          listener_->onNotification(event.slot, event.data, event.size);
        }
        break;
      case Event::Disconnected:
        if (!slot.used) break;
        slot.state = ConnectionState::Disconnected;
        slot.used = false;
        if (listener_ != nullptr) {
          listener_->onConnectionStateChanged(event.slot, ConnectionState::Disconnected);
        }
        break;
    }
  }

  if (scanEndPending_) {
    scanEndPending_ = false;
    if (listener_ != nullptr) listener_->onScanEnded();
  }
}

bool NimbleTransport::startScan(uint32_t durationMs) {
  if (!started_ || scanning_ || scanEndPending_) return false;
  scanning_ = NimBLEDevice::getScan()->start(durationMs);
  return scanning_;
}

void NimbleTransport::stopScan() {
  if (!scanning_) return;
  NimBLEDevice::getScan()->stop();
  scanning_ = false;
  scanEndPending_ = true;
}

ConnectionId NimbleTransport::connect(const BleAddress& address) {
  if (!started_) return kInvalidConnection;
  for (uint8_t i = 0; i < kSlots; ++i) {
    Slot& slot = slots[i];
    if (slot.used) continue;
    stopScan();
    slot.used = true;
    slot.state = ConnectionState::Connecting;
    slot.address = address;
    slot.cancelled = false;
    slot.linkClosed = false;
    slot.users = 2;
    slot.phase = Phase::Idle;
    if (xQueueSend(requests, &i, 0) != pdTRUE) {
      slot.used = false;
      slot.state = ConnectionState::Disconnected;
      return kInvalidConnection;
    }
    return i;
  }
  return kInvalidConnection;
}

void NimbleTransport::disconnect(ConnectionId connection) {
  if (connectionState(connection) == ConnectionState::Disconnected) return;
  Slot& slot = slots[connection];
  slot.state = ConnectionState::Disconnected;
  // The setup task checks this flag before each step, so an attempt that was not started yet
  // ends by itself.
  slot.cancelled = true;
  const Phase phase = slot.phase;
  if (phase == Phase::Linking) {
    slot.client->cancelConnect();
  } else if (phase == Phase::Linked) {
    // Reported by onDisconnect(), unless the BLE stack refuses.
    if (!slot.client->disconnect()) closeLink(connection);
  }
}

ConnectionState NimbleTransport::connectionState(ConnectionId connection) const {
  return connection < kSlots ? slots[connection].state : ConnectionState::Disconnected;
}

bool NimbleTransport::write(ConnectionId connection, const uint8_t* data, size_t size) {
  if (connectionState(connection) != ConnectionState::Connected) return false;
  const Slot& slot = slots[connection];
  // A longer message would be sent as a blocking write with response.
  if (size + 3 > slot.client->getMTU()) return false;
  return slot.characteristic->writeValue(data, size, false);
}

}  // namespace lwp3

#endif  // ARDUINO
