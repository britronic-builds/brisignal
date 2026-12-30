#include <transport/FakeTransport.h>

#include <string>

#include "../support/TestSupport.h"

using namespace lwp3;

namespace {

BleAddress address(uint8_t last) {
  BleAddress result;
  result.bytes[0] = 0x90;
  result.bytes[5] = last;
  return result;
}

const Bytes kHubData = {0x97, 0x03, 0x00, 0x41, 0x06, 0x00, 0x41, 0x00};

// Records all events as one line of text.
struct Recorder final : TransportListener {
  std::string log;
  Bytes lastNotification;
  Transport* disconnectOnNotification = nullptr;

  void onScanResult(const ScanResult& result) override {
    ManufacturerData data;
    TEST_ASSERT_TRUE(
        parseManufacturerData(result.manufacturerData, result.manufacturerDataSize, data));
    log += std::string("found ") + result.name + " " + hubKindName(data.kind) + "; ";
  }
  void onScanEnded() override { log += "scan ended; "; }
  void onConnectionStateChanged(ConnectionId connection, ConnectionState state) override {
    log += std::to_string(connection) +
           (state == ConnectionState::Connected ? " connected; " : " disconnected; ");
  }
  void onNotification(ConnectionId connection, const uint8_t* data, size_t size) override {
    log += std::to_string(connection) + " notified; ";
    lastNotification.assign(data, data + size);
    if (disconnectOnNotification != nullptr) disconnectOnNotification->disconnect(connection);
  }

  std::string take() {
    std::string result;
    result.swap(log);
    return result;
  }
};

FakeTransport* transport;
Recorder* recorder;

ConnectionId connectHub() {
  transport->addDevice(address(1), "Train", kHubData);
  const ConnectionId id = transport->connect(address(1));
  transport->update();
  recorder->take();
  return id;
}

#define ASSERT_LOG(expected) TEST_ASSERT_EQUAL_STRING(expected, recorder->take().c_str())

}  // namespace

void setUp() {
  transport = new FakeTransport();
  recorder = new Recorder();
  transport->setListener(recorder);
  TEST_ASSERT_TRUE(transport->begin());
}
void tearDown() {
  delete transport;
  delete recorder;
}

static void test_scan() {
  transport->addDevice(address(1), "Train", kHubData);
  TEST_ASSERT_TRUE(transport->startScan(5000));
  TEST_ASSERT_FALSE(transport->startScan(5000));
  TEST_ASSERT_TRUE(transport->isScanning());
  TEST_ASSERT_EQUAL_UINT32(5000, transport->scanDuration());
  ASSERT_LOG("");  // events are only delivered by update()
  transport->update();
  ASSERT_LOG("found Train 2 Port Hub; ");
  transport->expireScan();
  TEST_ASSERT_FALSE(transport->isScanning());
  transport->update();
  ASSERT_LOG("scan ended; ");
}

static void test_connect_write_and_notify() {
  transport->addDevice(address(1), "Train", kHubData);
  const ConnectionId id = transport->connect(address(1));
  ASSERT_ENUM(ConnectionState::Connecting, transport->connectionState(id));

  uint8_t message[kSmallMessageCapacity];
  const size_t size = encodeHubAction(HubAction::SwitchOff, message, sizeof(message));
  TEST_ASSERT_FALSE(transport->write(id, message, size));

  transport->update();
  ASSERT_LOG("0 connected; ");
  TEST_ASSERT_TRUE(transport->write(id, message, size));
  TEST_ASSERT_EQUAL_UINT(1, transport->writes().size());
  TEST_ASSERT_EQUAL_UINT8(id, transport->writes()[0].connection);
  ASSERT_BYTES(bytes({0x04, 0x00, 0x02, 0x01}), transport->writes()[0].data.data(),
               transport->writes()[0].data.size());

  transport->setWriteFails(true);
  TEST_ASSERT_FALSE(transport->write(id, message, size));
  TEST_ASSERT_EQUAL_UINT(1, transport->writes().size());

  const Bytes notification = bytes({0x04, 0x00, 0x02, 0x30});
  transport->notify(id, notification);
  ASSERT_LOG("");
  transport->update();
  ASSERT_LOG("0 notified; ");
  ASSERT_BYTES(notification, recorder->lastNotification.data(), recorder->lastNotification.size());
}

static void test_two_connections() {
  transport->addDevice(address(1), "Train", kHubData);
  transport->addDevice(address(2), "Crane", kHubData);
  transport->connect(address(1));
  const ConnectionId second = transport->connect(address(2));
  transport->update();
  ASSERT_LOG("0 connected; 1 connected; ");
  transport->notify(second, bytes({0x04, 0x00, 0x02, 0x30}));
  transport->dropConnection(0);
  transport->update();
  ASSERT_LOG("1 notified; 0 disconnected; ");
  ASSERT_ENUM(ConnectionState::Connected, transport->connectionState(second));
}

static void test_failed_connection_attempt() {
  const ConnectionId id = transport->connect(address(9));
  TEST_ASSERT_NOT_EQUAL(kInvalidConnection, id);
  transport->update();
  ASSERT_LOG("0 disconnected; ");
}

static void test_lost_connection_delivers_earlier_notifications() {
  const ConnectionId id = connectHub();
  transport->notify(id, bytes({0x04, 0x00, 0x02, 0x30}));
  transport->dropConnection(id);
  transport->notify(id, bytes({0x04, 0x00, 0x02, 0x31}));
  transport->update();
  ASSERT_LOG("0 notified; 0 disconnected; ");
}

static void test_disconnect_is_reported_once() {
  const ConnectionId id = connectHub();
  transport->dropConnection(id);
  transport->disconnect(id);
  transport->disconnect(id);
  uint8_t byte = 0;
  TEST_ASSERT_FALSE(transport->write(id, &byte, 1));
  transport->update();
  ASSERT_LOG("0 disconnected; ");
}

static void test_disconnect_while_connecting() {
  transport->addDevice(address(1), "Train", kHubData);
  transport->disconnect(transport->connect(address(1)));
  transport->update();
  ASSERT_LOG("0 disconnected; ");
}

static void test_disconnect_from_callback() {
  const ConnectionId id = connectHub();
  recorder->disconnectOnNotification = transport;
  transport->notify(id, bytes({0x04, 0x00, 0x02, 0x30}));
  transport->notify(id, bytes({0x04, 0x00, 0x02, 0x30}));
  transport->update();
  ASSERT_LOG("0 notified; ");
  transport->update();
  ASSERT_LOG("0 disconnected; ");
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_scan);
  RUN_TEST(test_connect_write_and_notify);
  RUN_TEST(test_two_connections);
  RUN_TEST(test_failed_connection_attempt);
  RUN_TEST(test_lost_connection_delivers_earlier_notifications);
  RUN_TEST(test_disconnect_is_reported_once);
  RUN_TEST(test_disconnect_while_connecting);
  RUN_TEST(test_disconnect_from_callback);
  return UNITY_END();
}
