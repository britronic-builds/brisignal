#include "../support/HubFixture.h"

using namespace lwp3;
using namespace fixture;

namespace {

Fixture* f;

CommandCallback logResult(const char* name) {
  return [name](const CommandResult& result) {
    f->log += std::string(name) + " " + commandStatusName(result.status);
    if (result.status == CommandStatus::Error)
      f->log += std::string(" ") + errorCodeName(result.error);
    f->log += "; ";
  };
}

void receive(const Bytes& data) {
  f->transport.notify(0, data);
  f->run();
}

// A ready hub with a train motor at port 0.
Port& motorPort(Hub& hub) {
  receive(attached(0, 0x02));
  Port* port = hub.port(0);
  TEST_ASSERT_NOT_NULL(port);
  return *port;
}

const uint8_t kPower[] = {50};

void logPorts(Hub& hub) {
  hub.onDeviceAttached([](Port& port) {
    f->log += "attached " + std::to_string(port.id()) + " " + ioTypeName(port.ioType()) + "; ";
  });
  hub.onDeviceDetached([](Port& port) {
    f->log += "detached " + std::to_string(port.id()) + " " + ioTypeName(port.ioType()) + "; ";
  });
}

}  // namespace

void setUp() { f = new Fixture(); }
void tearDown() { delete f; }

// --- Ports ----------------------------------------------------------------------------------

static void test_ports_attached_before_ready_are_announced() {
  f->hubs.onConnected([](Hub& hub) {
    f->log += "connected; ";
    logPorts(hub);
  });
  Hub* hub = f->hubs.connect(address(1));
  f->run();
  f->transport.notify(0, attached(0, 0x02));
  f->transport.notify(0, attached(1, 0x25));
  f->transport.notify(0, detached(1));  // not announced yet, so this is not reported
  f->transport.notify(0, attached(50, 0x17));
  f->answerInit(0);
  ASSERT_TEXT("connected; attached 0 Train Motor; attached 50 RGB Light; ", f->take());
  TEST_ASSERT_EQUAL_UINT(2, hub->portCount());
  TEST_ASSERT_EQUAL_UINT8(0, hub->portAt(0)->id());
  TEST_ASSERT_NOT_NULL(hub->portAt(1));
  TEST_ASSERT_NULL(hub->portAt(2));
  TEST_ASSERT_EQUAL_UINT8(50, hub->findPort(IoType::RgbLight)->id());
  TEST_ASSERT_NULL(hub->findPort(IoType::VisionSensor));
  TEST_ASSERT_EQUAL_PTR(hub, &hub->port(0)->hub());
  TEST_ASSERT_EQUAL_UINT8(1, hub->port(0)->softwareRevision().majorVersion);
}

static void test_attach_and_detach() {
  Hub& hub = f->connect();
  logPorts(hub);
  receive(attached(1, 0x02));
  ASSERT_TEXT("attached 1 Train Motor; ", f->take());
  receive(attached(1, 0x02));  // repeated
  ASSERT_TEXT("", f->take());
  receive(attached(1, 0x08));  // other device without Detached
  ASSERT_TEXT("detached 1 Train Motor; attached 1 Light; ", f->take());
  receive(detached(1));
  receive(detached(1));
  ASSERT_TEXT("detached 1 Light; ", f->take());
  TEST_ASSERT_NULL(hub.port(1));
}

static void test_virtual_port() {
  Hub& hub = f->connect();
  receive(message({0x04, 0x10, 0x02, 0x02, 0x00, 0x00, 0x01}));
  Port* port = hub.port(0x10);
  TEST_ASSERT_NOT_NULL(port);
  TEST_ASSERT_TRUE(port->isVirtual());
  TEST_ASSERT_EQUAL_UINT8(0, port->portIdA());
  TEST_ASSERT_EQUAL_UINT8(1, port->portIdB());
}

static void test_too_many_ports_are_ignored() {
  Hub& hub = f->connect();
  for (size_t i = 0; i <= Hub::kMaxPorts; ++i) receive(attached(static_cast<int>(i), 0x02));
  TEST_ASSERT_EQUAL_UINT(Hub::kMaxPorts, hub.portCount());
}

static void test_subscription() {
  Port& port = motorPort(f->connect());
  port.onValue([](Port& source, const ByteView& value) {
    f->log +=
        std::to_string(source.id()) + "=" + hex(Bytes(value.data, value.data + value.size)) + "; ";
  });
  PortInputFormatMessage format;
  TEST_ASSERT_FALSE(port.inputFormat(format));
  TEST_ASSERT_TRUE(port.setInputFormat(1, 5, true, logResult("setup")));
  f->run();
  ASSERT_TEXT("0A 00 41 00 01 05 00 00 00 01", f->written());
  receive(message({0x47, 0x00, 0x01, 0x05, 0, 0, 0, 0x01}));
  ASSERT_TEXT("setup ok; ", f->take());
  TEST_ASSERT_TRUE(port.inputFormat(format));
  TEST_ASSERT_EQUAL_UINT8(1, format.mode);
  TEST_ASSERT_TRUE(format.notify);

  receive(message({0x45, 0x00, 0x34, 0x12}));
  receive(message({0x45, 0x07, 0x01}));  // port without a device
  ASSERT_TEXT("0=34 12; ", f->take());

  TEST_ASSERT_TRUE(port.requestValue(logResult("value")));
  f->run();
  ASSERT_TEXT("05 00 21 00 00", f->written());
  receive(message({0x45, 0x00, 0x01, 0x00}));
  ASSERT_TEXT("0=01 00; value ok; ", f->take());
}

static void test_mode_information() {
  Port& port = motorPort(f->connect());
  TEST_ASSERT_TRUE(
      port.requestModeInformation(0, ModeInformationType::Name, [](const CommandResult& result) {
        PortModeInformationMessage info;
        TEST_ASSERT_NOT_NULL(result.reply);
        ASSERT_OK(decodePortModeInformation(*result.reply, info));
        f->log += info.name;
      }));
  TEST_ASSERT_TRUE(port.requestInformation(PortInformationType::ModeInfo, logResult(" info")));
  f->run();
  ASSERT_TEXT("06 00 22 00 00 00", f->written());
  receive(message({0x44, 0x00, 0x01, 0x00, 'X'}));  // another mode
  ASSERT_TEXT("", f->take());
  receive(message({0x44, 0x00, 0x00, 0x00, 'L', 'P', 'F'}));
  ASSERT_TEXT("LPF", f->take());
  ASSERT_TEXT("05 00 21 00 01", f->written());
  receive(message({0x43, 0x00, 0x01, 0x01, 0x01, 0, 0, 0x01, 0}));
  ASSERT_TEXT(" info ok; ", f->take());
}

// --- Command queue --------------------------------------------------------------------------

static void test_one_command_at_a_time() {
  Port& port = motorPort(f->connect());
  port.onFeedback([](Port&, const PortFeedback& feedback) {
    f->log += "flags " + std::to_string(feedback.flags) + "; ";
  });
  TEST_ASSERT_TRUE(port.writeDirectModeData(0, kPower, 1, logResult("first")));
  TEST_ASSERT_TRUE(port.writeDirectModeData(0, kPower, 1, logResult("second")));
  f->run(3);
  ASSERT_TEXT("08 00 81 00 11 51 00 32", f->written());
  ASSERT_TEXT("", f->written());
  receive(message({0x82, 0x01, 0x0A}));  // another port
  ASSERT_TEXT("", f->take());
  receive(message({0x82, 0x00, 0x0A}));
  ASSERT_TEXT("flags 10; first ok; ", f->take());
  ASSERT_TEXT("08 00 81 00 11 51 00 32", f->written());
  // "in progress + discarded" means that the previous command was replaced by this one.
  receive(message({0x82, 0x01, 0x01, 0x00, 0x05}));
  ASSERT_TEXT("flags 5; second ok; ", f->take());
}

static void test_discarded_command() {
  Port& port = motorPort(f->connect());
  TEST_ASSERT_TRUE(port.writeDirectModeData(0, kPower, 1, logResult("command")));
  f->run();
  receive(message({0x82, 0x00, 0x0C}));
  ASSERT_TEXT("command discarded; ", f->take());
}

static void test_generic_error() {
  Hub& hub = f->connect();
  Port& port = motorPort(hub);
  hub.onError([](Hub&, const GenericErrorMessage& error) {
    f->log += std::string("error ") + messageTypeName(error.command) + "; ";
  });
  TEST_ASSERT_TRUE(port.writeDirectModeData(9, kPower, 1, logResult("command")));
  f->run();
  receive(message({0x05, 0x41, 0x06}));  // refers to another command
  ASSERT_TEXT("error Port Input Format Setup; ", f->take());
  receive(message({0x05, 0x81, 0x01}));  // an ACK is not the final answer
  ASSERT_TEXT("error Port Output Command; ", f->take());
  receive(message({0x05, 0x81, 0x06}));
  ASSERT_TEXT("error Port Output Command; command error invalid use; ", f->take());
  TEST_ASSERT_EQUAL_UINT(0, hub.queuedCommands());
}

static void test_timeout_continues_with_next_command() {
  Hub& hub = f->connect();
  TEST_ASSERT_TRUE(hub.requestProperty(HubProperty::Rssi, logResult("rssi")));
  TEST_ASSERT_TRUE(hub.sendAction(HubAction::ActivateBusyIndication, logResult("action")));
  f->run();
  ASSERT_TEXT("05 00 01 05 05", f->written());
  f->run(1, Hub::kCommandTimeoutMs - 1);
  ASSERT_TEXT("", f->take());
  f->run(1, 1);
  ASSERT_TEXT("04 00 02 05", f->written());
  ASSERT_TEXT("rssi timeout; action ok; ", f->take());
}

static void test_busy_ble_stack() {
  Hub& hub = f->connect();
  f->transport.setWriteFails(true);
  TEST_ASSERT_TRUE(hub.sendAction(HubAction::ActivateBusyIndication, logResult("first")));
  f->run(3);
  ASSERT_TEXT("", f->take());
  f->transport.setWriteFails(false);
  f->run();
  ASSERT_TEXT("first ok; ", f->take());
  f->transport.setWriteFails(true);
  TEST_ASSERT_TRUE(hub.sendAction(HubAction::ActivateBusyIndication, logResult("second")));
  f->run();
  f->run(1, Hub::kCommandTimeoutMs);
  ASSERT_TEXT("second timeout; ", f->take());
}

static void test_queue_is_limited() {
  Hub& hub = f->connect();
  for (size_t i = 0; i < Hub::kCommandQueueSize; ++i) {
    TEST_ASSERT_TRUE(hub.requestProperty(HubProperty::Rssi));
  }
  TEST_ASSERT_FALSE(hub.requestProperty(HubProperty::Rssi, logResult("too much")));
  f->run(static_cast<int>(Hub::kCommandQueueSize) + 1, Hub::kCommandTimeoutMs);
  TEST_ASSERT_EQUAL_UINT(0, hub.queuedCommands());
  ASSERT_TEXT("", f->take());
}

static void test_invalid_commands_are_refused() {
  Hub& hub = f->connect();
  Port& port = motorPort(hub);
  const uint8_t data[Port::kMaxModeDataSize + 1] = {};
  TEST_ASSERT_TRUE(port.writeDirectModeData(0, data, Port::kMaxModeDataSize));
  TEST_ASSERT_FALSE(port.writeDirectModeData(0, data, Port::kMaxModeDataSize + 1));
  TEST_ASSERT_FALSE(port.writeDirectModeData(0, nullptr, 1));
  TEST_ASSERT_FALSE(hub.send(data, 0));
  TEST_ASSERT_FALSE(hub.send(nullptr, 3));
  TEST_ASSERT_FALSE(hub.send(data, Hub::kMaxCommandSize + 1));
}

static void test_disconnect_during_command() {
  Hub& hub = f->connect();
  Port& port = motorPort(hub);
  // The callback of a cancelled command cannot queue another one.
  TEST_ASSERT_TRUE(port.writeDirectModeData(0, kPower, 1, [&port](const CommandResult& result) {
    f->log += std::string("sent ") + commandStatusName(result.status) + "; ";
    TEST_ASSERT_FALSE(port.requestValue());
  }));
  TEST_ASSERT_TRUE(port.requestValue(logResult("queued")));
  f->run();
  f->transport.dropConnection(0);
  f->run();
  ASSERT_TEXT("sent disconnected; queued disconnected; disconnected 1; ", f->take());
  f->run(3);
  ASSERT_TEXT("", f->take());
}

static void test_detach_cancels_commands_of_the_port() {
  Hub& hub = f->connect();
  Port& port = motorPort(hub);
  receive(attached(1, 0x02));
  logPorts(hub);
  f->run();
  f->take();
  TEST_ASSERT_TRUE(port.requestValue(logResult("sent")));
  TEST_ASSERT_TRUE(hub.requestProperty(HubProperty::Rssi, logResult("rssi")));
  // The port refuses new commands, but can still be identified.
  TEST_ASSERT_TRUE(port.writeDirectModeData(0, kPower, 1, [&port](const CommandResult& result) {
    f->log += std::string("power ") + commandStatusName(result.status) + "; ";
    TEST_ASSERT_EQUAL_UINT8(0, port.id());
    TEST_ASSERT_FALSE(port.requestValue());
  }));
  TEST_ASSERT_TRUE(hub.port(1)->requestValue(logResult("other")));
  f->run();
  ASSERT_TEXT("05 00 21 00 00", f->written());
  f->transport.notify(0, detached(0));
  f->transport.notify(0, attached(0, 0x02));
  f->run();
  ASSERT_TEXT("sent detached; power detached; detached 0 Train Motor; attached 0 Train Motor; ",
              f->take());
  ASSERT_TEXT("05 00 01 05 05", f->written());
  receive(message({0x01, 0x05, 0x06, 0xC4}));
  ASSERT_TEXT("05 00 21 01 00", f->written());
  receive(message({0x45, 0x01, 0x07}));
  ASSERT_TEXT("rssi ok; other ok; ", f->take());
  f->run(3);
  ASSERT_TEXT("", f->written());  // no power command for the replacement
}

static void test_wrong_replies_do_not_complete_a_command() {
  Port& port = motorPort(f->connect());
  TEST_ASSERT_TRUE(port.setInputFormat(1, 5, true, logResult("setup")));
  f->run();
  receive(message({0x47, 0x00, 0x01}));                    // malformed
  receive(message({0x47, 0x00, 0x00, 0x05, 0, 0, 0, 1}));  // late answer for mode 0
  ASSERT_TEXT("", f->take());
  receive(message({0x47, 0x00, 0x01, 0x05, 0, 0, 0, 1}));
  ASSERT_TEXT("setup ok; ", f->take());
}

static void test_command_from_callback() {
  Hub& hub = f->connect();
  TEST_ASSERT_TRUE(hub.requestProperty(HubProperty::Rssi, [&hub](const CommandResult&) {
    TEST_ASSERT_TRUE(hub.requestProperty(HubProperty::Button, logResult("nested")));
  }));
  f->run();
  receive(message({0x01, 0x05, 0x06, 0xC4}));
  ASSERT_TEXT("05 00 01 05 05", f->written());
  ASSERT_TEXT("05 00 01 02 05", f->written());
  receive(message({0x01, 0x02, 0x06, 0x00}));
  ASSERT_TEXT("nested ok; ", f->take());
}

static void test_disconnect_from_callbacks() {
  Hub& hub = f->connect();
  hub.onProperty([](Hub& source, const HubPropertyMessage&) { source.disconnect(); });
  TEST_ASSERT_TRUE(hub.requestProperty(HubProperty::Rssi, logResult("rssi")));
  f->run();
  f->transport.notify(0, message({0x01, 0x05, 0x06, 0xC4}));
  f->transport.notify(0, message({0x01, 0x05, 0x06, 0xC4}));
  f->run(2);
  ASSERT_TEXT("rssi disconnected; disconnected 1; ", f->take());
}

// --- Hub messages ---------------------------------------------------------------------------

static void test_properties_actions_and_alerts() {
  Hub& hub = f->connect();
  hub.onProperty([](Hub&, const HubPropertyMessage& property) {
    f->log += std::string(hubPropertyName(property.property)) + "; ";
  });
  hub.onAction([](Hub&, const HubActionMessage& action) {
    f->log += "action " + std::to_string(static_cast<int>(action.action)) + "; ";
  });
  hub.onAlert([](Hub&, const HubAlertMessage& alert) {
    f->log += std::string("alert ") + (alert.active ? "on" : "off") + "; ";
  });
  TEST_ASSERT_TRUE(hub.enablePropertyUpdates(HubProperty::BatteryVoltage, true));
  TEST_ASSERT_TRUE(hub.enableAlertUpdates(HubAlert::LowVoltage, true));
  TEST_ASSERT_TRUE(hub.requestAlert(HubAlert::LowVoltage, logResult("request")));
  f->run(3);
  ASSERT_TEXT("05 00 01 06 02", f->written());
  ASSERT_TEXT("05 00 03 01 01", f->written());
  ASSERT_TEXT("05 00 03 01 03", f->written());
  receive(message({0x03, 0x01, 0x04, 0xFF}));
  ASSERT_TEXT("alert on; request ok; ", f->take());
  receive(message({0x01, 0x06, 0x06, 0x32}));
  TEST_ASSERT_EQUAL_INT(50, hub.batteryLevel());
  receive(message({0x02, 0x30}));
  ASSERT_TEXT("battery; action 48; ", f->take());
}

static void test_invalid_messages_are_ignored() {
  Hub& hub = f->connect();
  logPorts(hub);
  receive(bytes({}));
  receive(bytes({0x0F, 0x00, 0x04, 0x00, 0x01}));
  receive(message({0x04, 0x00, 0x01, 0x02}));
  receive(message({0x01, 0x06, 0x06}));
  receive(message({0x7E, 0x01}));
  ASSERT_TEXT("", f->take());
  TEST_ASSERT_TRUE(hub.isReady());
  TEST_ASSERT_EQUAL_INT(100, hub.batteryLevel());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_ports_attached_before_ready_are_announced);
  RUN_TEST(test_attach_and_detach);
  RUN_TEST(test_virtual_port);
  RUN_TEST(test_too_many_ports_are_ignored);
  RUN_TEST(test_subscription);
  RUN_TEST(test_mode_information);
  RUN_TEST(test_one_command_at_a_time);
  RUN_TEST(test_discarded_command);
  RUN_TEST(test_generic_error);
  RUN_TEST(test_timeout_continues_with_next_command);
  RUN_TEST(test_busy_ble_stack);
  RUN_TEST(test_queue_is_limited);
  RUN_TEST(test_invalid_commands_are_refused);
  RUN_TEST(test_disconnect_during_command);
  RUN_TEST(test_detach_cancels_commands_of_the_port);
  RUN_TEST(test_wrong_replies_do_not_complete_a_command);
  RUN_TEST(test_command_from_callback);
  RUN_TEST(test_disconnect_from_callbacks);
  RUN_TEST(test_properties_actions_and_alerts);
  RUN_TEST(test_invalid_messages_are_ignored);
  return UNITY_END();
}
