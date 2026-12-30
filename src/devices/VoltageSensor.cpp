// SPDX-License-Identifier: GPL-3.0-only
#include "VoltageSensor.h"

namespace lwp3 {

namespace {
// Called "VLT L" by the devices: one value of 16 bits, unit mV.
constexpr uint8_t kVoltageMode = 0x00;
constexpr uint32_t kDeltaInterval = 10;  // raw, about 25 mV
}  // namespace

bool VoltageSensor::requestRange(ModeInformationType type, bool& requested) {
  if (requested) return true;
  requested = port().requestModeInformation(
      kVoltageMode, type, [this](const CommandResult& result) { handleRange(result); });
  return requested;
}

bool VoltageSensor::onVoltage(VoltageCallback callback) {
  onVoltage_ = std::move(callback);
  return requestRange(ModeInformationType::Raw, rawRequested_) &&
         requestRange(ModeInformationType::Si, siRequested_) &&
         selectMode(kVoltageMode, kDeltaInterval, true) &&
         // 3.22.: the subscription only reports changes.
         (hasValue_ || port().requestValue());
}

void VoltageSensor::handleRange(const CommandResult& result) {
  PortModeInformationMessage info;
  if (!result.ok() || decodePortModeInformation(*result.reply, info) != DecodeStatus::Ok) {
    // The next call of onVoltage() asks again for what is missing.
    if (raw_.max <= raw_.min) rawRequested_ = false;
    if (si_.max <= si_.min) siRequested_ = false;
    return;
  }
  (info.type == ModeInformationType::Raw ? raw_ : si_) = info.range;
  evaluate();
}

void VoltageSensor::handleValue(const ByteView& value) {
  if (!isModeActive(kVoltageMode) || !value.getUInt16(0, value_)) return;
  hasValue_ = true;
  evaluate();
}

void VoltageSensor::evaluate() {
  if (!hasValue_ || raw_.max <= raw_.min || si_.max <= si_.min) return;
  // 3.25.1.: both ranges describe the same values.
  const float scale = (si_.max - si_.min) / (raw_.max - raw_.min);
  const int millivolts =
      static_cast<int>(si_.min + (static_cast<float>(value_) - raw_.min) * scale + 0.5f);
  if (millivolts == millivolts_) return;
  millivolts_ = millivolts;
  if (onVoltage_) onVoltage_(*this, millivolts);
}

}  // namespace lwp3
