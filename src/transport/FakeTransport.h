// SPDX-License-Identifier: GPL-3.0-only
//
// Transport for host tests: plays back scripted events and records what is written. Not part
// of BriSignal.h; include it explicitly.
#pragma once

#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "Transport.h"

namespace lwp3 {

class FakeTransport : public Transport {
 public:
  using Bytes = std::vector<uint8_t>;

  struct Write {
    ConnectionId connection;
    Bytes data;
  };

  // --- Script -----------------------------------------------------------------------------

  // Adds a device that is reported once by every scan and that accepts connections.
  void addDevice(const BleAddress& address, const std::string& name, const Bytes& manufacturerData,
                 int8_t rssi = -50) {
    devices_.push_back({address, name, manufacturerData, rssi, true});
  }
  // Reports a device again, with new advertising data, if a scan is running.
  void advertise(size_t device, const Bytes& manufacturerData) {
    devices_[device].manufacturerData = manufacturerData;
    push({Event::Scan, kInvalidConnection, manufacturerData, device});
  }
  // A device that is switched off is not reported and cannot be connected. Switching it on
  // reports it if a scan is running.
  void setSwitchedOn(size_t device, bool on) {
    const bool report = on && !devices_[device].on;
    devices_[device].on = on;
    if (report) advertise(device, Bytes(devices_[device].manufacturerData));
  }
  // Ends a running scan as if its duration had elapsed.
  void expireScan() { stopScan(); }
  // Queues a notification from the hub.
  void notify(ConnectionId connection, const Bytes& data) {
    push({Event::Notification, connection, data, 0});
  }
  // Queues the loss of a connection, e.g. because the hub was switched off. Notifications
  // queued before are still delivered.
  void dropConnection(ConnectionId connection) { push({Event::Lost, connection, {}, 0}); }
  // Leaves connection attempts pending until dropConnection() or disconnect().
  void setConnectHangs(bool hangs) { connectHangs_ = hangs; }
  // Makes connect() fail as if all connections of the BLE stack were in use.
  void setConnectRefused(bool refused) { connectRefused_ = refused; }
  // Makes write() fail as if the BLE stack had no free buffer.
  void setWriteFails(bool fails) { writeFails_ = fails; }

  // --- Record -----------------------------------------------------------------------------

  const std::vector<Write>& writes() const { return writes_; }
  void clearWrites() { writes_.clear(); }
  uint32_t scanDuration() const { return scanDuration_; }

  // --- Transport --------------------------------------------------------------------------

  bool begin() override { return true; }

  // Delivers the events queued before this call. Events that a callback causes follow with
  // the next call, as with a real BLE stack.
  void update() override {
    std::deque<Event> events;
    events.swap(events_);
    for (const Event& event : events) deliver(event);
  }

  void setListener(TransportListener* listener) override { listener_ = listener; }

  bool startScan(uint32_t durationMs) override {
    if (scanning_) return false;
    scanning_ = true;
    scanDuration_ = durationMs;
    for (size_t i = 0; i < devices_.size(); ++i) {
      if (devices_[i].on) push({Event::Scan, kInvalidConnection, devices_[i].manufacturerData, i});
    }
    return true;
  }

  void stopScan() override {
    if (!scanning_) return;
    scanning_ = false;
    push({Event::ScanEnded, kInvalidConnection, {}, 0});
  }

  bool isScanning() const override { return scanning_; }

  // Attempts to connect to an address without a device fail with the next update().
  ConnectionId connect(const BleAddress& address) override {
    if (connectRefused_ || connections_.size() >= kInvalidConnection) return kInvalidConnection;
    stopScan();
    const auto id = static_cast<ConnectionId>(connections_.size());
    connections_.push_back(ConnectionState::Connecting);
    bool known = false;
    for (const Device& device : devices_) {
      known = known || (device.on && device.address == address);
    }
    if (!connectHangs_) push({known ? Event::Connected : Event::Lost, id, {}, 0});
    return id;
  }

  void disconnect(ConnectionId connection) override {
    if (connectionState(connection) == ConnectionState::Disconnected) return;
    connections_[connection] = ConnectionState::Disconnected;
    push({Event::Disconnected, connection, {}, 0});
  }

  ConnectionState connectionState(ConnectionId connection) const override {
    return connection < connections_.size() ? connections_[connection]
                                            : ConnectionState::Disconnected;
  }

  bool write(ConnectionId connection, const uint8_t* data, size_t size) override {
    if (writeFails_ || connectionState(connection) != ConnectionState::Connected) return false;
    writes_.push_back({connection, Bytes(data, data + size)});
    return true;
  }

 private:
  struct Device {
    BleAddress address;
    std::string name;
    Bytes manufacturerData;
    int8_t rssi;
    bool on = true;
  };

  struct Event {
    enum Type { Scan, ScanEnded, Connected, Disconnected, Lost, Notification };
    Type type;
    ConnectionId connection;
    Bytes data;
    size_t device;
  };

  void push(Event event) { events_.push_back(std::move(event)); }

  void deliver(const Event& event) {
    switch (event.type) {
      case Event::Scan: {
        if (!scanning_ || listener_ == nullptr) return;
        const Device& device = devices_[event.device];
        ScanResult result;
        result.address = device.address;
        result.rssi = device.rssi;
        result.name = device.name.c_str();
        result.manufacturerData = event.data.data();
        result.manufacturerDataSize = event.data.size();
        listener_->onScanResult(result);
        return;
      }
      case Event::ScanEnded:
        if (listener_ != nullptr) listener_->onScanEnded();
        return;
      case Event::Connected:
        // Cancelled by disconnect() in the meantime.
        if (connectionState(event.connection) != ConnectionState::Connecting) return;
        connections_[event.connection] = ConnectionState::Connected;
        if (listener_ != nullptr) {
          listener_->onConnectionStateChanged(event.connection, ConnectionState::Connected);
        }
        return;
      case Event::Lost:
        // Already closed by disconnect(), which reports the event itself.
        if (connectionState(event.connection) == ConnectionState::Disconnected) return;
        connections_[event.connection] = ConnectionState::Disconnected;
        [[fallthrough]];
      case Event::Disconnected:
        if (listener_ != nullptr) {
          listener_->onConnectionStateChanged(event.connection, ConnectionState::Disconnected);
        }
        return;
      case Event::Notification:
        if (connectionState(event.connection) != ConnectionState::Connected) return;
        if (listener_ != nullptr) {
          listener_->onNotification(event.connection, event.data.data(), event.data.size());
        }
        return;
    }
  }

  TransportListener* listener_ = nullptr;
  std::vector<Device> devices_;
  std::vector<ConnectionState> connections_;
  std::vector<Write> writes_;
  std::deque<Event> events_;
  bool scanning_ = false;
  bool writeFails_ = false;
  bool connectHangs_ = false;
  bool connectRefused_ = false;
  uint32_t scanDuration_ = 0;
};

}  // namespace lwp3
