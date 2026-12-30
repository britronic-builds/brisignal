// SPDX-License-Identifier: GPL-3.0-only
#include "Advertising.h"

namespace lwp3 {

bool parseManufacturerData(const uint8_t* data, size_t size, ManufacturerData& out) {
  // 2.1. The Manufacturer Data: length 9 = data type + manufacturer ID + 6 fields
  if (data == nullptr || size < 8) return false;
  if (readUInt16(data) != kManufacturerId) return false;
  out.buttonPressed = data[2] != 0;
  out.kind = static_cast<HubKind>(data[3]);
  out.capabilities = data[4];
  out.lastNetworkId = data[5];
  out.status = data[6];
  out.option = data[7];
  return true;
}

const char* hubKindName(HubKind kind) {
  switch (kind) {
    case HubKind::WeDoHub:
      return "WeDo Hub";
    case HubKind::DuploTrain:
      return "Duplo Train";
    case HubKind::BoostHub:
      return "Boost Hub";
    case HubKind::TwoPortHub:
      return "2 Port Hub";
    case HubKind::Handset:
      return "2 Port Handset";
    case HubKind::Mario:
      return "LEGO Mario";
    case HubKind::Luigi:
      return "LEGO Luigi";
    case HubKind::Peach:
      return "LEGO Peach";
    case HubKind::TechnicHub:
      return "Technic Hub";
    case HubKind::SpikePrime:
      return "SPIKE Prime";
    case HubKind::Mindstorms:
      return "MINDSTORMS";
    case HubKind::SpikeEssential:
      return "SPIKE Essential";
    case HubKind::TechnicMoveHub:
      return "Technic Move Hub";
  }
  return nullptr;
}

}  // namespace lwp3
