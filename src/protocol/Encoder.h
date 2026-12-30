// SPDX-License-Identifier: GPL-3.0-only
//
// Encoders for messages sent to a hub.
//
// All encoders write one complete message, including the common header, to `out` and return
// its size. They return 0 and send nothing useful if the message does not fit into
// `capacity` or if an argument is outside the range the protocol allows.
#pragma once

#include "Message.h"

namespace lwp3 {

// Large enough for every fixed-size message below and for a hub name.
constexpr size_t kSmallMessageCapacity = 20;

// 3.4. Hub Properties [0x01]. The payload is only used with HubPropertyOperation::Set
// (and Update, which is sent by hubs).
size_t encodeHubProperty(HubProperty property, HubPropertyOperation operation,
                         const uint8_t* payload, size_t payloadSize, uint8_t* out, size_t capacity);

inline size_t encodeHubProperty(HubProperty property, HubPropertyOperation operation, uint8_t* out,
                                size_t capacity) {
  return encodeHubProperty(property, operation, nullptr, 0, out, capacity);
}

// 3.4.5. Sets the advertising name, 1 to kMaxHubNameLength characters.
size_t encodeSetHubName(const char* name, uint8_t* out, size_t capacity);

// 3.5. Hub Actions [0x02]
size_t encodeHubAction(HubAction action, uint8_t* out, size_t capacity);

// 3.6. Hub Alerts [0x03], downstream operations only
size_t encodeHubAlert(HubAlert alert, HubAlertOperation operation, uint8_t* out, size_t capacity);

// 3.20. Port Information Request [0x21]
size_t encodePortInformationRequest(uint8_t portId, PortInformationType type, uint8_t* out,
                                    size_t capacity);

// 3.21. Port Mode Information Request [0x22]
size_t encodePortModeInformationRequest(uint8_t portId, uint8_t mode, ModeInformationType type,
                                        uint8_t* out, size_t capacity);

// 3.22. Port Input Format Setup (Single) [0x41]. `deltaInterval` is the change that triggers
// a value update; the documentation advises against 0 because of the limited bandwidth.
size_t encodePortInputFormatSetup(uint8_t portId, uint8_t mode, uint32_t deltaInterval, bool notify,
                                  uint8_t* out, size_t capacity);

// 3.34. Port Output Command [0x81], sub command WriteDirectModeData [0x51]
size_t encodeWriteDirectModeData(uint8_t portId, Startup startup, Completion completion,
                                 uint8_t mode, const uint8_t* data, size_t dataSize, uint8_t* out,
                                 size_t capacity);

// 3.32.1. StartPower(Power), encoded through WriteDirectModeData (6.1.).
// `power` is -100..100 percent, kPowerFloat or kPowerBrake.
size_t encodeStartPower(uint8_t portId, Startup startup, Completion completion, int8_t power,
                        uint8_t* out, size_t capacity);

}  // namespace lwp3
