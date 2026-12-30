#include "../support/HubFixture.h"

using namespace lwp3;
using namespace fixture;

namespace {
Fixture* f;
}

void setUp() { f = new Fixture(); }
void tearDown() { delete f; }

// --- Scan -----------------------------------------------------------------------------------

static void logDiscoveries() {
  f->hubs.onDiscovered([](const Advertisement& adv) {
    f->log += std::string("found ") + adv.name + " " + hubKindName(adv.kind) +
              (adv.buttonPressed ? " pressed; " : "; ");
  });
  f->hubs.onScanEnded([] { f->log += "ended; "; });
}

static void test_scan_reports_devices_once() {
  logDiscoveries();
  f->hubs.startScan(5000);
  TEST_ASSERT_TRUE(f->hubs.isScanning());
  f->run(2);
  TEST_ASSERT_EQUAL_UINT32(5000, f->transport.scanDuration());
  ASSERT_TEXT("found Train 2 Port Hub; found Handset 2 Port Handset; ", f->take());
  f->transport.advertise(0, manufacturerData(HubKind::TwoPortHub));
  f->run(2);
  ASSERT_TEXT("", f->take());
  f->transport.expireScan();
  f->run();
  ASSERT_TEXT("ended; ", f->take());
  TEST_ASSERT_FALSE(f->hubs.isScanning());
  f->run(5);
  ASSERT_TEXT("", f->take());
}

static void test_scan_reports_button() {
  logDiscoveries();
  f->hubs.startScan(0);
  f->run(2);
  f->take();
  f->transport.advertise(0, manufacturerData(HubKind::TwoPortHub, true));
  f->transport.advertise(0, manufacturerData(HubKind::TwoPortHub, true));
  f->transport.advertise(0, manufacturerData(HubKind::TwoPortHub, false));
  f->run();
  ASSERT_TEXT("found Train 2 Port Hub pressed; found Train 2 Port Hub; ", f->take());
}

static void test_scan_ignores_other_manufacturers() {
  logDiscoveries();
  f->transport.addDevice(address(9), "Other", bytes({0x4C, 0x00, 0, 0x41, 0, 0, 0, 0}));
  f->hubs.startScan(0);
  f->run(2);
  ASSERT_TEXT("found Train 2 Port Hub; found Handset 2 Port Handset; ", f->take());
}

static void test_stop_scan() {
  logDiscoveries();
  f->hubs.stopScan();
  f->run();
  ASSERT_TEXT("", f->take());
  f->hubs.startScan(0);
  f->hubs.stopScan();  // before it was started
  f->run();
  ASSERT_TEXT("ended; ", f->take());
  f->hubs.startScan(0);
  f->run();
  f->hubs.stopScan();
  f->run();
  ASSERT_TEXT("ended; ", f->take());
  TEST_ASSERT_FALSE(f->hubs.isScanning());
}

static void test_restart_scan_reports_devices_again() {
  logDiscoveries();
  f->hubs.startScan(5000);
  f->run(2);
  f->take();
  f->hubs.startScan(3000);
  f->run(3);
  TEST_ASSERT_EQUAL_UINT32(3000, f->transport.scanDuration());
  ASSERT_TEXT("found Train 2 Port Hub; found Handset 2 Port Handset; ", f->take());
}

static void test_scan_continues_after_connecting() {
  logDiscoveries();
  f->transport.setConnectHangs(true);
  f->hubs.startScan(5000);
  f->run();
  f->run(1, 1000);
  TEST_ASSERT_NOT_NULL(f->hubs.connect(address(1)));
  TEST_ASSERT_FALSE(f->transport.isScanning());
  TEST_ASSERT_TRUE(f->hubs.isScanning());
  f->run(5, 1000);
  TEST_ASSERT_FALSE(f->transport.isScanning());
  f->transport.dropConnection(0);
  f->take();
  f->run();
  ASSERT_TEXT("failed 1; ", f->take());
  TEST_ASSERT_TRUE(f->transport.isScanning());
  TEST_ASSERT_EQUAL_UINT32(4000, f->transport.scanDuration());
  f->run();
  ASSERT_TEXT("", f->take());  // no device is reported again
  f->transport.expireScan();
  f->run();
  ASSERT_TEXT("ended; ", f->take());
}

static void test_connect_from_discovery_callback() {
  f->hubs.onDiscovered([](const Advertisement& adv) {
    if (adv.kind == HubKind::TwoPortHub) f->hubs.connect(adv);
  });
  f->hubs.startScan(5000);
  f->run(3);
  f->answerInit(0);
  ASSERT_TEXT("connected 1; ", f->take());
  TEST_ASSERT_TRUE(f->transport.isScanning());
}

// --- Connections ----------------------------------------------------------------------------

static void test_connect() {
  Hub* hub = f->hubs.connect(address(1));
  TEST_ASSERT_NOT_NULL(hub);
  ASSERT_ENUM(HubState::Connecting, hub->state());
  TEST_ASSERT_EQUAL_PTR(hub, f->hubs.connect(address(1)));
  TEST_ASSERT_EQUAL_UINT(0, f->hubs.hubCount());
  f->run();
  ASSERT_ENUM(HubState::Initializing, hub->state());
  TEST_ASSERT_FALSE(hub->sendAction(HubAction::SwitchOff));
  f->answerInit(0);
  ASSERT_TEXT("connected 1; ", f->take());
  TEST_ASSERT_TRUE(hub->isReady());
  TEST_ASSERT_EQUAL_UINT(1, f->hubs.hubCount());
  TEST_ASSERT_EQUAL_PTR(hub, f->hubs.hubAt(0));
  TEST_ASSERT_NULL(f->hubs.hubAt(1));

  TEST_ASSERT_EQUAL_STRING("Train", hub->name());
  ASSERT_ENUM(HubKind::TwoPortHub, hub->kind());
  TEST_ASSERT_EQUAL_INT(100, hub->batteryLevel());
  Version version;
  TEST_ASSERT_TRUE(hub->firmwareVersion(version));
  TEST_ASSERT_EQUAL_UINT8(1, version.majorVersion);
}

static void test_hub_that_does_not_answer_becomes_ready() {
  Advertisement adv;
  adv.address = address(1);
  adv.kind = HubKind::TwoPortHub;
  strcpy(adv.name, "0123456789abcdefgh");
  Hub* hub = f->hubs.connect(adv);
  f->run(5, Hub::kCommandTimeoutMs / 2);
  ASSERT_TEXT("", f->take());
  f->run(5, Hub::kCommandTimeoutMs);
  ASSERT_TEXT("connected 1; ", f->take());
  // Advertised data is used instead.
  TEST_ASSERT_EQUAL_STRING("0123456789abcd", hub->name());
  ASSERT_ENUM(HubKind::TwoPortHub, hub->kind());
  Version version;
  TEST_ASSERT_FALSE(hub->firmwareVersion(version));
  TEST_ASSERT_EQUAL_INT(-1, hub->batteryLevel());
}

static void test_connect_failed() {
  Hub* hub = f->hubs.connect(address(9));
  f->run();
  ASSERT_TEXT("failed 9; ", f->take());
  ASSERT_ENUM(HubState::Disconnected, hub->state());
}

static void test_connection_lost_while_initializing() {
  f->hubs.connect(address(1));
  f->run(2);
  f->transport.dropConnection(0);
  f->run();
  ASSERT_TEXT("failed 1; ", f->take());
}

static void test_disconnect_while_connecting() {
  f->transport.setConnectHangs(true);
  Hub* hub = f->hubs.connect(address(1));
  hub->disconnect();
  TEST_ASSERT_NULL(f->hubs.connect(address(1)));  // still closing
  f->run();
  ASSERT_TEXT("failed 1; ", f->take());
}

static void test_disconnect() {
  Hub& hub = f->connect();
  hub.disconnect();
  hub.disconnect();
  TEST_ASSERT_FALSE(hub.sendAction(HubAction::SwitchOff));
  f->run(3);
  ASSERT_TEXT("disconnected 1; ", f->take());
}

static void test_reconnect_starts_from_scratch() {
  Hub& hub = f->connect();
  int calls = 0;
  hub.onDeviceAttached([&calls](Port&) { ++calls; });
  f->transport.notify(0, attached(0, 2));
  f->run();
  TEST_ASSERT_EQUAL_INT(1, calls);
  f->transport.dropConnection(0);
  f->run();
  ASSERT_TEXT("disconnected 1; ", f->take());

  Hub& again = f->connect(1);
  TEST_ASSERT_EQUAL_UINT(0, again.portCount());
  f->transport.notify(1, attached(0, 2));
  f->run();
  TEST_ASSERT_EQUAL_INT(1, calls);  // the callback was removed
  TEST_ASSERT_EQUAL_UINT(1, again.portCount());
}

static void test_two_hubs_are_independent() {
  Hub& train = f->connect(0, 1);
  Hub& handset = f->connect(1, 2);
  TEST_ASSERT_TRUE(&train != &handset);
  f->transport.notify(0, attached(0, 0x02));
  f->transport.notify(1, attached(0, 0x37));
  f->run();
  ASSERT_ENUM(IoType::TrainMotor, train.port(0)->ioType());
  ASSERT_ENUM(IoType::RemoteButtons, handset.port(0)->ioType());

  // Each hub has its own queue.
  TEST_ASSERT_TRUE(train.port(0)->requestValue());
  TEST_ASSERT_TRUE(handset.port(0)->requestValue());
  f->run();
  TEST_ASSERT_EQUAL_UINT8(0, f->transport.writes()[8].connection);
  TEST_ASSERT_EQUAL_UINT8(1, f->transport.writes()[9].connection);

  f->transport.dropConnection(0);
  f->run();
  ASSERT_TEXT("disconnected 1; ", f->take());
  TEST_ASSERT_TRUE(handset.isReady());
}

static void test_too_many_hubs() {
  f->transport.setConnectHangs(true);
  for (size_t i = 0; i < HubManager::kMaxHubs; ++i) {
    TEST_ASSERT_NOT_NULL(f->hubs.connect(address(static_cast<uint8_t>(10 + i))));
  }
  TEST_ASSERT_NULL(f->hubs.connect(address(99)));
}

static void test_raw_messages() {
  f->hubs.onRawMessage([](Hub& hub, MessageDirection direction, const uint8_t* data, size_t size) {
    f->log += std::to_string(hub.address().bytes[5]) +
              (direction == MessageDirection::Sent ? ">" : "<") + hex(Bytes(data, data + size)) +
              "; ";
  });
  f->hubs.connect(address(1));
  f->run();
  // Before the hub is ready, and with a wrong length.
  f->transport.notify(0, detached(1));
  f->transport.notify(0, bytes({0x09, 0x00, 0x45}));
  f->run();
  ASSERT_TEXT("1>05 00 01 01 05; 1<05 00 04 01 00; 1<09 00 45; ", f->take());
}

static void test_update_from_callback_is_ignored() {
  f->hubs.onConnected([](Hub&) {
    f->hubs.update();
    f->log += "connected; ";
  });
  f->hubs.connect(address(1));
  f->run();
  f->answerInit(0);
  ASSERT_TEXT("connected; ", f->take());
}

// --- Lost hubs ------------------------------------------------------------------------------

static void test_lost_hub_is_connected_again() {
  Hub& hub = f->connect();
  f->hubs.onDisconnected([](Hub& lost) {
    f->log += f->hubs.isReconnecting(lost.address()) ? "searching; " : "gone; ";
  });
  logDiscoveries();
  f->transport.setSwitchedOn(0, false);
  f->transport.dropConnection(0);
  f->run(3);
  ASSERT_TEXT("searching; ", f->take());
  ASSERT_ENUM(HubState::Disconnected, hub.state());
  TEST_ASSERT_TRUE(f->transport.isScanning());
  TEST_ASSERT_FALSE(f->hubs.isScanning());  // the application did not start it
  TEST_ASSERT_EQUAL_UINT32(HubManager::kReconnectScanMs, f->transport.scanDuration());
  f->hubs.stopScan();  // nor can it stop it
  f->run(2);
  TEST_ASSERT_TRUE(f->transport.isScanning());

  f->transport.setSwitchedOn(0, true);
  f->transport.advertise(0, manufacturerData(HubKind::TwoPortHub));
  f->run(2);
  f->answerInit(1);
  ASSERT_TEXT("connected 1; ", f->take());  // nothing about the scan
  TEST_ASSERT_FALSE(f->hubs.isReconnecting(address(1)));
  TEST_ASSERT_EQUAL_UINT(1, f->hubs.hubCount());
  f->run(5000);
  TEST_ASSERT_FALSE(f->transport.isScanning());
}

static void test_pauses_of_the_search_become_longer() {
  f->connect();
  f->transport.setSwitchedOn(0, false);
  f->transport.dropConnection(0);
  f->run(2);
  uint32_t last = 0;
  for (const uint32_t expected : {500, 1000, 2000, 5000, 10000, 15000, 15000}) {
    TEST_ASSERT_TRUE(f->transport.isScanning());
    f->transport.expireScan();
    f->run();
    const uint32_t start = now;
    while (!f->transport.isScanning() && now - start < 60000) f->run();
    TEST_ASSERT_UINT32_WITHIN(20, expected, now - start);
    last = expected;
  }
  TEST_ASSERT_EQUAL_UINT32(15000, last);
}

static void test_no_search_after_disconnect() {
  Hub& hub = f->connect();
  hub.disconnect();
  f->run(200);
  ASSERT_TEXT("disconnected 1; ", f->take());
  TEST_ASSERT_FALSE(f->transport.isScanning());
  TEST_ASSERT_FALSE(f->hubs.isReconnecting(address(1)));
}

static void test_reconnect_switched_off_or_forgotten() {
  f->hubs.setAutoReconnect(false);
  f->connect();
  f->transport.dropConnection(0);
  f->run(200);
  TEST_ASSERT_FALSE(f->transport.isScanning());

  f->hubs.setAutoReconnect(true);
  f->connect(1);
  f->transport.setSwitchedOn(0, false);
  f->transport.dropConnection(1);
  f->run(2);
  TEST_ASSERT_TRUE(f->transport.isScanning());
  f->hubs.forget(address(1));
  f->run(3);
  TEST_ASSERT_FALSE(f->transport.isScanning());

  // During an attempt
  f->transport.setSwitchedOn(0, true);
  f->connect(2);
  f->transport.setConnectHangs(true);
  f->transport.dropConnection(2);
  f->run(3);
  TEST_ASSERT_TRUE(ConnectionState::Connecting == f->transport.connectionState(3));
  f->take();
  f->hubs.setAutoReconnect(false);
  f->run(200);
  TEST_ASSERT_TRUE(ConnectionState::Disconnected == f->transport.connectionState(3));
  TEST_ASSERT_FALSE(f->transport.isScanning());
  ASSERT_TEXT("", f->take());
}

static void test_failed_attempts_are_not_reported() {
  f->connect();
  f->transport.setConnectHangs(true);
  f->transport.dropConnection(0);
  f->run(3);
  ASSERT_TEXT("disconnected 1; ", f->take());
  TEST_ASSERT_TRUE(ConnectionState::Connecting == f->transport.connectionState(1));
  f->transport.dropConnection(1);
  f->transport.setConnectHangs(false);
  f->run(3);
  ASSERT_TEXT("", f->take());
  TEST_ASSERT_TRUE(f->hubs.isReconnecting(address(1)));
  // Waits before the next attempt.
  f->transport.advertise(0, manufacturerData(HubKind::TwoPortHub));
  f->run(2);
  TEST_ASSERT_TRUE(ConnectionState::Disconnected == f->transport.connectionState(2));
  f->run(1, 500);
  f->transport.advertise(0, manufacturerData(HubKind::TwoPortHub));
  f->run(2);
  f->answerInit(2);
  ASSERT_TEXT("connected 1; ", f->take());
}

static void test_scan_of_the_application_finds_lost_hub() {
  logDiscoveries();
  f->hubs.startScan(0);
  f->run(2);
  f->connect();
  f->run(3);
  f->take();
  f->transport.dropConnection(0);
  f->run();
  ASSERT_TEXT("disconnected 1; ", f->take());
  // The scanner has seen this hub before and does not report it again.
  f->transport.advertise(0, manufacturerData(HubKind::TwoPortHub));
  f->run(2);
  f->answerInit(1);
  ASSERT_TEXT("connected 1; ", f->take());
  TEST_ASSERT_TRUE(f->hubs.isScanning());
}

static void test_scan_of_the_application_replaces_the_search() {
  f->connect();
  f->transport.setSwitchedOn(0, false);
  f->transport.dropConnection(0);
  f->run(3);
  logDiscoveries();
  f->hubs.startScan(3000);
  f->run(4);
  TEST_ASSERT_TRUE(f->hubs.isScanning());
  TEST_ASSERT_EQUAL_UINT32(3000, f->transport.scanDuration());
  ASSERT_TEXT("disconnected 1; found Handset 2 Port Handset; ", f->take());
  f->transport.expireScan();
  f->run();
  ASSERT_TEXT("ended; ", f->take());
  f->run(200);
  TEST_ASSERT_TRUE(f->transport.isScanning());  // the search continues
  TEST_ASSERT_FALSE(f->hubs.isScanning());
}

static void test_no_free_connection_for_lost_hub() {
  f->connect();
  f->transport.setSwitchedOn(0, false);
  f->transport.dropConnection(0);
  f->run(2);
  f->transport.setConnectRefused(true);
  f->transport.setSwitchedOn(0, true);
  f->run(4);
  // The scan was interrupted once and is left alone by the following advertisements.
  TEST_ASSERT_TRUE(f->transport.isScanning());
  for (int i = 0; i < 10; ++i) {
    f->transport.advertise(0, manufacturerData(HubKind::TwoPortHub));
    f->hubs.update();
    TEST_ASSERT_TRUE(f->transport.isScanning());
  }
  f->transport.setConnectRefused(false);
  f->run(1, 2000);
  f->transport.advertise(0, manufacturerData(HubKind::TwoPortHub));
  f->run(2);
  f->answerInit(1);
  TEST_ASSERT_EQUAL_UINT(1, f->hubs.hubCount());
}

static void test_two_lost_hubs() {
  f->connect(0, 1);
  f->connect(1, 2);
  f->transport.dropConnection(0);
  f->transport.dropConnection(1);
  // Both are found by the same search. Every request is answered with a valid property.
  size_t handled = f->transport.writes().size();
  for (int i = 0; i < 300; ++i) {
    f->run();
    for (; handled < f->transport.writes().size(); ++handled) {
      const auto write = f->transport.writes()[handled];
      f->transport.notify(write.connection, message({0x01, write.data[3], 0x06, 0x41, 0, 0, 0}));
    }
  }
  ASSERT_TEXT("disconnected 1; disconnected 2; connected 1; connected 2; ", f->take());
  f->run(3);
  TEST_ASSERT_FALSE(f->transport.isScanning());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_scan_reports_devices_once);
  RUN_TEST(test_scan_reports_button);
  RUN_TEST(test_scan_ignores_other_manufacturers);
  RUN_TEST(test_stop_scan);
  RUN_TEST(test_restart_scan_reports_devices_again);
  RUN_TEST(test_scan_continues_after_connecting);
  RUN_TEST(test_connect_from_discovery_callback);
  RUN_TEST(test_connect);
  RUN_TEST(test_hub_that_does_not_answer_becomes_ready);
  RUN_TEST(test_connect_failed);
  RUN_TEST(test_connection_lost_while_initializing);
  RUN_TEST(test_disconnect_while_connecting);
  RUN_TEST(test_disconnect);
  RUN_TEST(test_reconnect_starts_from_scratch);
  RUN_TEST(test_two_hubs_are_independent);
  RUN_TEST(test_too_many_hubs);
  RUN_TEST(test_raw_messages);
  RUN_TEST(test_update_from_callback_is_ignored);
  RUN_TEST(test_lost_hub_is_connected_again);
  RUN_TEST(test_pauses_of_the_search_become_longer);
  RUN_TEST(test_no_search_after_disconnect);
  RUN_TEST(test_reconnect_switched_off_or_forgotten);
  RUN_TEST(test_failed_attempts_are_not_reported);
  RUN_TEST(test_scan_of_the_application_finds_lost_hub);
  RUN_TEST(test_scan_of_the_application_replaces_the_search);
  RUN_TEST(test_no_free_connection_for_lost_hub);
  RUN_TEST(test_two_lost_hubs);
  return UNITY_END();
}
