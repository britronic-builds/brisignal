// SPDX-License-Identifier: GPL-3.0-only
//
// Constants of the LEGO Wireless Protocol. Section numbers refer to the official
// documentation, version 3.1.00:
// https://lego.github.io/lego-ble-wireless-protocol-docs/
//
// Values marked "Legoino" are not listed there. They are taken from Lpf2HubConst.h of
// https://github.com/corneliusmunz/legoino, (c) 2020 Cornelius Munz, MIT License.
//
// The enums may hold values that are not listed here: decoders pass unknown types on
// unchanged, so newer hubs and devices stay usable.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace lwp3 {

// 3. LEGO Specific GATT Service
constexpr char kServiceUuid[] = "00001623-1212-efde-1623-785feabcd123";
constexpr char kCharacteristicUuid[] = "00001624-1212-efde-1623-785feabcd123";

// 2.1. The Manufacturer Data
constexpr uint16_t kManufacturerId = 0x0397;

// 3.4.5. Hub Property Payload, note [B]: MAX_NAME_SIZE
constexpr size_t kMaxHubNameLength = 14;

// 3.25.1. Port Mode Information Format
constexpr size_t kMaxModeNameLength = 11;
constexpr size_t kMaxModeSymbolLength = 5;

// 3.24.1. Port Information Format
constexpr size_t kMaxModeCombinations = 8;

// 2.2. System Type and Device Number (system type in bits 5-7, device number in bits 0-4)
enum class HubKind : uint8_t {
  WeDoHub = 0x00,
  DuploTrain = 0x20,  // 2018 and 2024 model
  BoostHub = 0x40,
  TwoPortHub = 0x41,
  Handset = 0x42,
  Mario = 0x43,
  Luigi = 0x44,
  Peach = 0x45,
  TechnicHub = 0x80,
  SpikePrime = 0x81,
  Mindstorms = 0x82,
  SpikeEssential = 0x83,
  TechnicMoveHub = 0x84,
};

// 2.3. Device Capabilities (bit field)
enum class HubCapability : uint8_t {
  CentralRole = 0x01,
  PeripheralRole = 0x02,
  Lpf2Devices = 0x04,
  RemoteController = 0x08,
};

// 2.5. Status (bit field)
enum class AdvertisingStatus : uint8_t {
  CanBePeripheral = 0x01,
  CanBeCentral = 0x02,
  RequestWindow = 0x20,
  RequestConnect = 0x40,
};

// 3.3. Message Types
enum class MessageType : uint8_t {
  HubProperties = 0x01,
  HubActions = 0x02,
  HubAlerts = 0x03,
  HubAttachedIo = 0x04,
  GenericError = 0x05,
  HwNetworkCommands = 0x08,
  FwUpdateGoIntoBootMode = 0x10,
  HubCommand = 0x18,
  InitiateBtcDiscoverable = 0x19,
  InitiateBleAdvertising = 0x1A,
  PortInformationRequest = 0x21,
  PortModeInformationRequest = 0x22,
  PortInputFormatSetupSingle = 0x41,
  PortInputFormatSetupCombined = 0x42,
  PortInformation = 0x43,
  PortModeInformation = 0x44,
  PortValueSingle = 0x45,
  PortValueCombined = 0x46,
  PortInputFormatSingle = 0x47,
  PortInputFormatCombined = 0x48,
  VirtualPortSetup = 0x61,
  PortOutputCommand = 0x81,
  PortOutputCommandFeedback = 0x82,
};

// 3.4.3. Hub Property Reference; payload formats from 3.4.5
enum class HubProperty : uint8_t {
  AdvertisingName = 0x01,              // text, 1..14 characters
  Button = 0x02,                       // uint8, 1 = pressed
  FwVersion = 0x03,                    // int32, see Version
  HwVersion = 0x04,                    // int32, see Version
  Rssi = 0x05,                         // int8
  BatteryVoltage = 0x06,               // uint8, percent
  BatteryType = 0x07,                  // uint8, see BatteryType
  ManufacturerName = 0x08,             // text
  RadioFirmwareVersion = 0x09,         // text
  LwpVersion = 0x0A,                   // uint16, see LwpVersion
  SystemTypeId = 0x0B,                 // uint8, see HubKind
  HwNetworkId = 0x0C,                  // uint8
  PrimaryMacAddress = 0x0D,            // 6 bytes, big endian
  SecondaryMacAddress = 0x0E,          // 6 bytes, big endian
  HwNetworkFamily = 0x0F,              // uint8
  BatteryChargingStatus = 0x10,        // uint8, 0 = charging, 1 = charged
  BatteryChargeVoltagePresent = 0x11,  // uint8, 1 = present
  SpeakerVolume = 0x12,                // uint8, percent
  BimVersion = 0x13,                   // uint32
  RemainingChargeTime = 0x14,          // uint32, seconds
  BatteryTemperature = 0x15,           // int16
  ChargerMaxCurrent = 0x16,            // uint16, mA
  VariantId = 0x17,                    // uint8
  BatteryVoltageMillivolts = 0x18,     // uint16
  BatteryCurrentMilliamps = 0x19,      // uint16
};

// 3.4.4. Hub Property Operation
enum class HubPropertyOperation : uint8_t {
  Set = 0x01,
  EnableUpdates = 0x02,
  DisableUpdates = 0x03,
  Reset = 0x04,
  RequestUpdate = 0x05,
  Update = 0x06,  // upstream
};

// 3.4.5. Hub Property Payload, property 0x07
enum class BatteryType : uint8_t {
  Normal = 0x00,
  Rechargeable = 0x01,
};

// 3.5.2. Action Types
enum class HubAction : uint8_t {
  // Downstream
  SwitchOff = 0x01,
  Disconnect = 0x02,
  VccPortControlOn = 0x03,
  VccPortControlOff = 0x04,
  ActivateBusyIndication = 0x05,
  ResetBusyIndication = 0x06,
  Reboot = 0x07,
  SoftReset = 0x08,
  // Upstream
  WillSwitchOff = 0x30,
  WillDisconnect = 0x31,
  WillGoIntoBootMode = 0x32,
  WillReboot = 0x34,
  WillSoftReset = 0x35,
};

// 3.6.2. Alert type
enum class HubAlert : uint8_t {
  LowVoltage = 0x01,
  HighCurrent = 0x02,
  LowSignalStrength = 0x03,
  OverPower = 0x04,
  GyroBusy = 0x05,
  BatteryFault = 0x06,
  TemperatureTooHigh = 0x07,
};

// 3.6.3. Alert Operation
enum class HubAlertOperation : uint8_t {
  EnableUpdates = 0x01,
  DisableUpdates = 0x02,
  RequestUpdate = 0x03,
  Update = 0x04,  // upstream
};

// 3.7.3. Event
enum class IoEvent : uint8_t {
  Detached = 0x00,
  Attached = 0x01,
  AttachedVirtual = 0x02,
};

// 3.7.4. IO Type ID
enum class IoType : uint16_t {
  Motor = 0x0001,
  TrainMotor = 0x0002,
  Button = 0x0005,
  Voltage = 0x0014,
  Current = 0x0015,
  PiezoTone = 0x0016,
  RgbLight = 0x0017,
  ExternalTiltSensor = 0x0022,
  MotionSensor = 0x0023,
  VisionSensor = 0x0025,  // colour and distance sensor 88007
  ExternalMotorWithTacho = 0x0026,
  InternalMotorWithTacho = 0x0027,
  InternalTilt = 0x0028,

  // Legoino
  Light = 0x0008,
  DuploTrainMotor = 0x0029,
  DuploTrainSpeaker = 0x002A,
  DuploTrainColorSensor = 0x002B,
  DuploTrainSpeedometer = 0x002C,
  RemoteButtons = 0x0037,
  RemoteRssi = 0x0038,
};

// 3.8.2. Error Codes
enum class ErrorCode : uint8_t {
  Ack = 0x01,
  Nack = 0x02,
  BufferOverflow = 0x03,
  Timeout = 0x04,
  CommandNotRecognized = 0x05,
  InvalidUse = 0x06,
  Overcurrent = 0x07,
  InternalError = 0x08,
};

// 3.20.2. Information Type
enum class PortInformationType : uint8_t {
  PortValue = 0x00,
  ModeInfo = 0x01,
  PossibleModeCombinations = 0x02,
};

// 3.21.2. Mode Information Types
enum class ModeInformationType : uint8_t {
  Name = 0x00,
  Raw = 0x01,
  Percent = 0x02,
  Si = 0x03,
  Symbol = 0x04,
  Mapping = 0x05,
  MotorBias = 0x07,
  CapabilityBits = 0x08,
  ValueFormat = 0x80,
};

// 3.24.1. Port Information Format, capabilities (bit field)
enum class PortCapability : uint8_t {
  Output = 0x01,  // seen from the hub
  Input = 0x02,   // seen from the hub
  LogicalCombinable = 0x04,
  LogicalSynchronizable = 0x08,
};

// 3.25.1. Port Mode Information Format, mapping (bit field, input and output side)
enum class ModeMapping : uint8_t {
  Discrete = 0x04,
  Relative = 0x08,
  Absolute = 0x10,
  FunctionalMapping = 0x40,
  NullValue = 0x80,
};

// 3.26.2. Value Format, dataset type
enum class DatasetType : uint8_t {
  Bits8 = 0x00,
  Bits16 = 0x01,
  Bits32 = 0x02,
  Float = 0x03,
};

// 3.31.2. Startup and Completion Information, upper nibble
enum class Startup : uint8_t {
  BufferIfNecessary = 0x00,
  ExecuteImmediately = 0x10,
};

// 3.31.2. Startup and Completion Information, lower nibble
enum class Completion : uint8_t {
  NoAction = 0x00,
  CommandFeedback = 0x01,
};

// 3.32. - 3.37. Sub commands of the Port Output Command
enum class OutputSubCommand : uint8_t {
  WriteDirect = 0x50,          // 3.33.1
  WriteDirectModeData = 0x51,  // 3.34.1
};

// 3.32.1. StartPower(Power): special values besides -100..100 percent
constexpr int8_t kPowerFloat = 0;
constexpr int8_t kPowerBrake = 127;

// 6.1. Encoding of WriteDirectModeData: mode used by StartPower
constexpr uint8_t kStartPowerMode = 0x00;

// 6.1. Encoding of WriteDirectModeData: modes of the RGB light
constexpr uint8_t kRgbLightColorMode = 0x00;
constexpr uint8_t kRgbLightRgbMode = 0x01;

// 3.38.1. Port Output Command Feedback Format (bit field)
enum class PortFeedbackFlag : uint8_t {
  InProgress = 0x01,  // buffer empty, command in progress
  Completed = 0x02,   // buffer empty, command completed
  Discarded = 0x04,   // current command(s) discarded
  Idle = 0x08,
  BusyFull = 0x10,
};

// 3.32.21. SetRgbColorNo defines the range 0..10; the names are from Legoino, as is None.
enum class Color : uint8_t {
  Black = 0,
  Pink = 1,
  Purple = 2,
  Blue = 3,
  LightBlue = 4,
  Cyan = 5,
  Green = 6,
  Yellow = 7,
  Orange = 8,
  Red = 9,
  White = 10,
  None = 255,
};

// Tests one flag of a bit field, e.g. hasFlag(info.capabilities, PortCapability::Input).
template <typename Flag>
constexpr bool hasFlag(uint8_t bits, Flag flag) {
  return (bits & static_cast<uint8_t>(flag)) != 0;
}

}  // namespace lwp3
