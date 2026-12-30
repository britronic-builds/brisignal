// SPDX-License-Identifier: GPL-3.0-only
//
// A connected hub or remote control: properties, attached devices and the command queue.
#pragma once

#include <functional>

#include "../transport/Transport.h"
#include "Port.h"

namespace lwp3 {

enum class HubState : uint8_t {
  Disconnected,
  Connecting,    // the BLE connection is being established
  Initializing,  // connected, reading name, kind, firmware version and battery level
  Ready,
  Closing,  // disconnect() was called
};

// Hubs are owned by HubManager. All callbacks are called from HubManager::update().
class Hub {
 public:
  static constexpr size_t kMaxPorts = 16;
  static constexpr size_t kCommandQueueSize = 16;
  // Largest message that send() accepts: one write with the smallest BLE packet size.
  static constexpr size_t kMaxCommandSize = kSmallMessageCapacity;
  // Time the hub has to answer a command.
  static constexpr uint32_t kCommandTimeoutMs = 2000;

  using PortCallback = std::function<void(Port& port)>;
  using PropertyCallback = std::function<void(Hub& hub, const HubPropertyMessage& property)>;
  using ActionCallback = std::function<void(Hub& hub, const HubActionMessage& action)>;
  using AlertCallback = std::function<void(Hub& hub, const HubAlertMessage& alert)>;
  using ErrorCallback = std::function<void(Hub& hub, const GenericErrorMessage& error)>;
  using ButtonCallback = std::function<void(Hub& hub, bool pressed)>;
  using BatteryLevelCallback = std::function<void(Hub& hub, int percent)>;

  Hub() = default;
  Hub(const Hub&) = delete;
  Hub& operator=(const Hub&) = delete;

  HubState state() const { return state_; }
  bool isReady() const { return state_ == HubState::Ready; }
  const BleAddress& address() const { return address_; }

  // Known once the hub is ready, unless it did not answer. Kept up to date afterwards.
  HubKind kind() const { return kind_; }
  const char* name() const { return name_; }
  // false if unknown
  bool firmwareVersion(Version& out) const;
  // Percent, or -1 if unknown. The hub is asked once while connecting; use onBatteryLevel() or
  // requestProperty(HubProperty::BatteryVoltage) for new values.
  int batteryLevel() const { return batteryLevel_; }
  // The green button. Only known after onButton() or requestProperty(HubProperty::Button).
  bool isButtonPressed() const { return buttonPressed_; }

  // Set the callback, which is called when the value changes, and tell the hub to send updates,
  // or to stop that with nullptr. Return false if this command could not be queued.
  bool onButton(ButtonCallback callback);
  bool onBatteryLevel(BatteryLevelCallback callback);

  // Changes the name that is stored in the hub, 1 to kMaxHubNameLength characters. It is read
  // back afterwards: name() returns the new name when `callback` is called.
  bool setName(const char* name, CommandCallback callback = nullptr);
  // The hub closes the connection and switches itself off.
  bool switchOff(CommandCallback callback = nullptr) {
    return sendAction(HubAction::SwitchOff, std::move(callback));
  }

  // --- Attached devices -------------------------------------------------------------------

  size_t portCount() const;
  // `index` counts the attached devices from 0; nullptr if there are fewer.
  Port* portAt(size_t index);
  // nullptr if no device is attached to the port.
  Port* port(uint8_t portId);
  // The first device of this type, or nullptr.
  Port* findPort(IoType type);

  // Called for every attached device. Devices that are already attached when the callback is
  // set in HubManager::onConnected are reported right after that.
  void onDeviceAttached(PortCallback callback) { onDeviceAttached_ = std::move(callback); }
  // The port is still valid during the callback, but refuses commands. Its queued commands were
  // cancelled before with CommandStatus::Detached. Only called for devices that were reported by
  // onDeviceAttached, and not when the connection is closed.
  void onDeviceDetached(PortCallback callback) { onDeviceDetached_ = std::move(callback); }

  // --- Commands, see Port for the return value and callback --------------------------------

  // 3.4. Hub Properties
  bool requestProperty(HubProperty property, CommandCallback callback = nullptr);
  bool enablePropertyUpdates(HubProperty property, bool enable, CommandCallback callback = nullptr);
  void onProperty(PropertyCallback callback) { onProperty_ = std::move(callback); }

  // 3.5. Hub Actions
  bool sendAction(HubAction action, CommandCallback callback = nullptr);
  void onAction(ActionCallback callback) { onAction_ = std::move(callback); }

  // 3.6. Hub Alerts
  bool requestAlert(HubAlert alert, CommandCallback callback = nullptr);
  bool enableAlertUpdates(HubAlert alert, bool enable, CommandCallback callback = nullptr);
  void onAlert(AlertCallback callback) { onAlert_ = std::move(callback); }

  // Sends a complete message, e.g. from one of the encoders, without waiting for an answer.
  bool send(const uint8_t* message, size_t size, CommandCallback callback = nullptr);

  size_t queuedCommands() const { return queueCount_; }

  // 3.8. Called for every generic error message, also if it belongs to a command.
  void onError(ErrorCallback callback) { onError_ = std::move(callback); }

  // Closes the connection. The end is reported by the callbacks of HubManager. Commands that
  // are still queued are not sent.
  void disconnect();

 private:
  friend class HubManager;
  friend class Port;

  // The message that completes a command: its type and the first bytes of its payload.
  struct Expectation {
    MessageType type{};
    uint8_t keySize = 0;  // 0: the command is complete once it is sent
    uint8_t key[3] = {};
  };

  struct Command {
    uint8_t message[kMaxCommandSize];
    uint8_t size = 0;
    Expectation expected;
    // Only useful if the preceding selection of the mode succeeded.
    bool needsMode = false;
    CommandCallback callback;
  };

  // Called by the owner after sending a message, for debug output.
  using SentCallback = std::function<void(Hub& hub, const uint8_t* data, size_t size)>;

  void open(Transport& transport, ConnectionId connection, const BleAddress& address);
  void setAdvertisedData(HubKind kind, const char* name);
  void onLinkUp();
  void onMessage(const uint8_t* data, size_t size);
  void update(uint32_t now, const SentCallback& onSent);
  void announcePorts();
  // Completes all commands and resets everything, so that the object can be used again.
  void close();
  void reset();

  bool enqueue(const uint8_t* message, size_t size, const Expectation& expected,
               CommandCallback callback);
  bool push(const uint8_t* message, size_t size, const Expectation& expected,
            CommandCallback callback);
  bool pushPropertyRequest(HubProperty property, CommandCallback callback);
  void initialize(HubProperty property);
  bool matches(const Expectation& expected, const MessageView& view) const;
  // Replaces a waiting output command without callback for the same port and mode, if no other
  // command for this port follows it. Moves `callback` only if it returns true.
  bool replaceOutputCommand(uint8_t portId, const uint8_t* message, size_t size,
                            CommandCallback& callback);
  void completeCommand(const CommandResult& result);
  // Completes a command without sending it. `index` counts from the first one in the queue.
  void cancelCommand(size_t index, const CommandResult& result);
  void cancelPortCommands(uint8_t portId);
  // Completes the commands that rely on a mode that could not be selected.
  void cancelModeCommands(uint8_t portId, const CommandResult& result);

  void handleProperty(const MessageView& view);
  void handleAttachedIo(const MessageView& view);
  void handleReply(const MessageView& view);
  void attach(const AttachedIoMessage& io);
  void detach(Port& port);

  Transport* transport_ = nullptr;
  ConnectionId connection_ = kInvalidConnection;
  HubState state_ = HubState::Disconnected;
  BleAddress address_;
  HubKind kind_{};
  char name_[kMaxHubNameLength + 1] = {};
  bool hasFirmwareVersion_ = false;
  Version firmwareVersion_;
  int batteryLevel_ = -1;
  bool buttonPressed_ = false;
  uint8_t pendingInit_ = 0;

  Port ports_[kMaxPorts];

  Command queue_[kCommandQueueSize];
  size_t queueHead_ = 0;
  size_t queueCount_ = 0;
  bool headStarted_ = false;  // the time of the first command is running
  bool headSent_ = false;
  uint32_t headStartedAt_ = 0;

  PortCallback onDeviceAttached_;
  PortCallback onDeviceDetached_;
  PropertyCallback onProperty_;
  ActionCallback onAction_;
  AlertCallback onAlert_;
  ErrorCallback onError_;
  ButtonCallback onButton_;
  BatteryLevelCallback onBatteryLevel_;
};

}  // namespace lwp3
