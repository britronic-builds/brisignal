// SPDX-License-Identifier: GPL-3.0-only
//
// Parser for the manufacturer data in the advertising packet of a hub (chapter 2).
#pragma once

#include "Bytes.h"
#include "Constants.h"

namespace lwp3 {

struct ManufacturerData {
  bool buttonPressed = false;
  HubKind kind{};
  uint8_t capabilities = 0;  // see HubCapability
  uint8_t lastNetworkId = 0;
  uint8_t status = 0;  // see AdvertisingStatus
  uint8_t option = 0;

  bool has(HubCapability capability) const { return hasFlag(capabilities, capability); }
  bool has(AdvertisingStatus flag) const { return hasFlag(status, flag); }
};

// `data` starts with the manufacturer ID, as delivered by BLE stacks such as NimBLE. That is
// offset 2 of the table in section 2.1.; length and data type are already removed there.
//
// Returns false, without changing `out`, if the data is too short or not from LEGO.
bool parseManufacturerData(const uint8_t* data, size_t size, ManufacturerData& out);

// English product name, or nullptr for a kind that is not listed in section 2.2.
const char* hubKindName(HubKind kind);

}  // namespace lwp3
