// Encodes and decodes messages without a hub: prints the bytes of a motor command and the
// content of a received port value. Needs no hardware besides the ESP32 board.
#include <BriSignal.h>

void setup() {
  Serial.begin(115200);

  uint8_t message[lwp3::kSmallMessageCapacity];
  const uint8_t port = 0;  // with a real hub, taken from its Hub Attached I/O messages
  const size_t size =
      lwp3::encodeStartPower(port, lwp3::Startup::ExecuteImmediately,
                             lwp3::Completion::CommandFeedback, 50, message, sizeof(message));
  Serial.print("StartPower 50 %:");
  for (size_t i = 0; i < size; ++i) Serial.printf(" %02X", message[i]);
  Serial.println();

  const uint8_t received[] = {0x05, 0x00, 0x45, 0x01, 0x2A};
  lwp3::MessageView view;
  lwp3::PortValueMessage value;
  uint8_t number;
  if (lwp3::parseMessage(received, sizeof(received), view) == lwp3::DecodeStatus::Ok &&
      lwp3::decodePortValue(view, value) == lwp3::DecodeStatus::Ok &&
      value.value.getUInt8(0, number)) {
    Serial.printf("Port %u has the value %u\n", value.portId, number);
  }
}

void loop() {}
