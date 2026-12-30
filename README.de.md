# BriSignal

[English](README.md) | **Deutsch**

Bibliothek für Arduino und PlatformIO, mit der ein ESP32 LEGO® Powered Up über Bluetooth
Low Energy (BLE) steuert: Züge, Hubs, Motoren, Lichter, Sensoren und die Fernbedienung.

BriSignal spricht das LEGO Wireless Protocol 3 (LWP3) und baut auf NimBLE-Arduino 2.x auf. Die
Bibliothek findet Hubs, verbindet sich mit mehreren gleichzeitig, erkennt die angeschlossenen
Geräte und verbindet sich nach einem Abbruch von selbst wieder.

Die englische Fassung ist die Hauptfassung. Die übrige Dokumentation gibt es nur auf
Englisch.

**Stand:** frühe Entwicklung. Verbinden, Geräteerkennung, rohe Befehle und Werte wurden mit einem
echten 2 Port Hub (88009), Zugmotor (88011) und einer Fernbedienung (88010) an einem M5Stack Core2
getestet, ebenso die Klassen für diese Geräte und das automatische Wiederverbinden. Der Farb- und
Abstandssensor (88007) und das LED-Licht (88005) standen nicht zur Verfügung; sie sind nach anderen
Quellen umgesetzt. Siehe `CHANGELOG.md` für den Funktionsumfang, [`docs/design.md`](docs/design.md)
für den Entwurf und [`docs/self-test.md`](docs/self-test.md) für den Test mit echten Geräten.

LEGO® ist eine Marke der LEGO Gruppe, die dieses Projekt weder sponsert noch autorisiert oder
unterstützt.

## Installation

Die Bibliothek braucht einen ESP32 mit Bluetooth LE, den Arduino-Core 3.x und
[NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) 2.6.1 oder neuer.

**PlatformIO** – in `platformio.ini` eintragen. NimBLE-Arduino wird automatisch installiert:

```ini
[env:my_board]
; Contains the Arduino core 3.3.12. Versions with the Arduino core 2.x do not work.
platform = platformio/espressif32@8.0.0
framework = arduino
board = esp32dev
lib_deps = https://github.com/britronic-builds/brisignal.git
```

**Arduino IDE**

1. *Werkzeuge → Board → Boardverwalter…*: *esp32 by Espressif Systems* in Version 3.x installieren.
2. *Werkzeuge → Bibliotheken verwalten…*: *NimBLE-Arduino* in Version 2.6.1 oder neuer
   installieren. Das Beispiel *SelfTest* braucht zusätzlich *M5Unified*.
3. Dieses Repository als ZIP-Datei herunterladen und *Sketch → Bibliothek einbinden →
   .ZIP-Bibliothek hinzufügen…* wählen.
4. Die Beispiele stehen unter *Datei → Beispiele → BriSignal*.

## Verwendung

```cpp
#include <BriSignal.h>

lwp3::HubManager hubs;

void setup() {
  hubs.onDiscovered([](const lwp3::Advertisement& adv) {
    if (adv.kind == lwp3::HubKind::TwoPortHub) hubs.connect(adv);
  });
  hubs.onConnected([](lwp3::Hub& hub) {
    // hub.name(), hub.batteryLevel(), hub.firmwareVersion(…)
    hub.onDeviceAttached([](lwp3::Port& port) {
      // nullptr if another device is attached to this port
      if (auto* motor = port.as<lwp3::BasicMotor>()) motor->setPower(50);  // percent
    });
  });
  hubs.begin();
  hubs.startScan(10000);  // milliseconds, does not block
}

void loop() { hubs.update(); }
```

- **Nichts blockiert**, außer `begin()`, während der Bluetooth-Stack startet. `update()` treibt
  alles an und muss oft aufgerufen werden, mindestens alle paar Millisekunden.
- **Callbacks** werden nur aus `update()` heraus aufgerufen und brauchen deshalb keine Sperren.
  Alle anderen Methoden der Bibliothek müssen aus demselben Task aufgerufen werden.
- **Portnummern** unterscheiden sich von Hub zu Hub. Verwende `onDeviceAttached` oder
  `hub.findPort(type)` statt fester Nummern.
- **Befehle** geben `false` zurück, wenn sie nicht eingereiht werden können. Ein optionaler
  Callback meldet das Ergebnis: angenommen, verworfen, vom Hub abgelehnt, keine Antwort, Gerät
  entfernt oder Verbindung getrennt.
- **Lebensdauer:** Ein `Hub&` ist gültig, bis `onDisconnected` zurückkehrt, ein `Port&` und sein
  Geräteobjekt, bis `onDeviceDetached` oder `onDisconnected` zurückkehrt.
- **Wiederverbinden:** Ein Hub, dessen Verbindung verloren geht, zum Beispiel weil er
  ausgeschaltet wurde, wird gesucht und wieder verbunden. `onConnected` wird wie bei einem neuen
  Hub aufgerufen, möglicherweise mit einem anderen `Hub`-Objekt. Die Callbacks des Hubs wurden
  beim Ende der Verbindung entfernt, setze sie deshalb in `onConnected`. Die Suche pausiert
  zwischen den Scans bis zu 15 Sekunden. Nach `hub.disconnect()` startet sie nicht;
  `hubs.setAutoReconnect(false)` schaltet sie ab.
- `connect()` unterbricht einen Scan, bis die Verbindung steht. Danach läuft der Scan für den Rest
  seiner Dauer weiter.

### Geräte

`port.as<T>()` liefert die typisierte Schnittstelle eines Geräts oder `nullptr`, wenn das Gerät
von einem anderen Typ ist. Alle Befehle nehmen als letztes Argument einen optionalen
`CommandCallback` und geben `false` zurück, wenn sie nicht eingereiht werden konnten.

**`BasicMotor`** – Zugmotor 88011 und andere Motoren ohne Drehsensor

| Methode | Zweck |
|---|---|
| `setPower(percent)` | -100 bis 100, negativ = rückwärts. Größere Werte werden begrenzt |
| `stop()` | Leistung aus, rollt aus |
| `brake()` | Bremst aktiv |
| `power()` | Zuletzt angeforderte Leistung |

**`Light`** – LED-Licht 88005 (nicht mit einem echten getestet)

| Methode | Zweck |
|---|---|
| `setBrightness(percent)` | 0 bis 100 |
| `brightness()` | Zuletzt angeforderte Helligkeit |

**`RgbLight`** – Licht des Hubs oder der Fernbedienung

| Methode | Zweck |
|---|---|
| `setColor(Color::Green)` | Eine der zehn Farben des Protokolls |
| `setRgb(red, green, blue)` | Jeweils 0 bis 255 |
| `off()` | Licht aus |

**`ColorDistanceSensor`** – Farb- und Abstandssensor 88007 (nicht mit einem echten getestet)

| Methode | Zweck |
|---|---|
| `onColor([](ColorDistanceSensor&, Color) {…})` | Wird aufgerufen, wenn sich die Farbe ändert, `Color::None` = keine |
| `onDistance([](ColorDistanceSensor&, int millimeters) {…})` | Wird aufgerufen, wenn sich der Abstand ändert |
| `color()`, `distance()` | Letzte Werte, -1 = Abstand noch nicht bekannt |

**`RemoteButtons`** – eine Seite der Fernbedienung 88010, die zwei dieser Geräte hat

| Methode | Zweck |
|---|---|
| `onButton([](RemoteButtons&, RemoteButton) {…})` | `Plus`, `Minus` oder `Stop` beim Drücken, danach `Released`. Laut Legoino muss er für beide Seiten gesetzt werden |
| `side()` | `RemoteSide::Left` oder `Right`, mit den Plus-Tasten oben |
| `button()` | Die gerade gedrückte Taste |

**`VoltageSensor`** – Batteriespannung des Hubs oder der Fernbedienung

| Methode | Zweck |
|---|---|
| `onVoltage([](VoltageSensor&, int millivolts) {…})` | Wird aufgerufen, wenn sich die Spannung ändert |
| `millivolts()` | Letzter Wert, -1 = noch nicht bekannt |

**`Hub`** – der Hub oder die Fernbedienung selbst

| Methode | Zweck |
|---|---|
| `name()`, `setName("Train")` | Im Hub gespeicherter Name, 1 bis 14 Zeichen |
| `kind()`, `address()`, `firmwareVersion(…)` | Identifikation |
| `batteryLevel()`, `onBatteryLevel([](Hub&, int percent) {…})` | Batterie in Prozent |
| `onButton([](Hub&, bool pressed) {…})`, `isButtonPressed()` | Die grüne Taste |
| `switchOff()` | Schaltet den Hub aus |
| `disconnect()` | Beendet die Verbindung, der Hub wird danach nicht gesucht |
| `port(id)`, `portAt(index)`, `findPort(type)` | Angeschlossene Geräte |

**`HubManager`** – alle Hubs

| Methode | Zweck |
|---|---|
| `begin()`, `update()` | Aus `setup()` und `loop()` aufzurufen |
| `startScan(ms)`, `stopScan()`, `onDiscovered(…)`, `onScanEnded(…)` | Suche nach neuen Geräten |
| `connect(advertisement)` | Verbindet mit einem Gerät |
| `onConnected(…)`, `onConnectFailed(…)`, `onDisconnected(…)` | Zustand der Verbindungen |
| `setAutoReconnect(enable)`, `isReconnecting(address)`, `forget(address)` | Suche nach verlorenen Hubs |
| `hubAt(index)`, `hubCount()` | Verbundene Hubs |

### Andere Geräte

Geräte ohne eigene Klasse, zum Beispiel die des DUPLO-Zugs oder Motoren mit Drehsensor, werden mit
den Methoden von `Port` verwendet. Werte eines Sensors werden mit `setInputFormat()` abonniert:

```cpp
port.onValue([](lwp3::Port& port, const lwp3::ByteView& value) {
  uint16_t raw;
  if (value.getUInt16(0, raw)) Serial.println(raw);
});
port.setInputFormat(0, 10, true);  // mode, smallest change, notify
```

`port.writeDirectModeData(mode, data, size)` schreibt in einen Modus eines Geräts. Für
wiederholte Verwendung leite eine Klasse von `lwp3::Device` ab, siehe `src/devices/BasicMotor.h`.

### Beispiele

| Beispiel | Zweck |
|---|---|
| `TrainBasic` | Fährt einen Zug vorwärts und rückwärts, wechselt das Licht, nutzt die Taste des Hubs |
| `RemoteControlsTrain` | Fährt einen Zug mit der Fernbedienung |
| `TrainWithColorSensor` | Zug, der auf farbige Fliesen reagiert |
| `TwoTrains` | Zwei Züge mit unterschiedlichem Tempo |
| `ScanAndList` | Listet alle LEGO-Geräte in Reichweite auf |
| `RawMotor` | Lässt einen Motor zwei Sekunden laufen, mit rohen Port-Befehlen |
| `Sniffer` | Gibt alle Nachrichten als Bytes und dekodiert aus und fragt jedes Gerät nach seinen Modi |
| `SelfTest` | Prüft die Bibliothek mit Zug-Hub, Motor und Fernbedienung, für den M5Stack Core2 |
| `CodecDemo` | Kodiert und dekodiert Nachrichten ohne Hub |

### Anzahl der Verbindungen

`HubManager` verwaltet bis zu vier Hubs (`LWP3_MAX_HUBS`), NimBLE-Arduino ist aber standardmäßig
für **drei** Verbindungen eingestellt. Für eine vierte muss auch NimBLE eingestellt werden. Wenn
du `LWP3_MAX_HUBS` selbst definierst, schlägt der Build fehl, falls NimBLE weniger Verbindungen
erlaubt.

**PlatformIO** – [`scripts/nimble_connections.h`](scripts/nimble_connections.h) ins eigene
Projekt kopieren und ergänzen:

```ini
build_flags =
    -DLWP3_MAX_HUBS=4
    -include scripts/nimble_connections.h
```

Auf dem ursprünglichen ESP32 genügt statt der zweiten Zeile
`-DCONFIG_BT_NIMBLE_MAX_CONNECTIONS=4`. Auf dem ESP32-S3 und anderen Chips, für die der
Arduino-Core diesen Wert setzt, hat das keine Wirkung.

**Arduino IDE** – die Kommentarzeichen vor dieser Zeile am Anfang von
`libraries/NimBLE-Arduino/src/nimconfig.h` entfernen und die Zahl ändern. Nach einem Update von
NimBLE-Arduino muss das wiederholt werden:

```cpp
#define CONFIG_BT_NIMBLE_MAX_CONNECTIONS 4
```

## Nachrichten kodieren und dekodieren

`src/protocol/` ist reines C++17 ohne Abhängigkeit von Arduino oder Bluetooth und reserviert
keinen Speicher. Encoder schreiben eine vollständige Nachricht in einen Puffer und geben ihre
Größe zurück, oder 0, wenn ein Argument ungültig oder der Puffer zu klein ist:

```cpp
#include <BriSignal.h>

uint8_t message[lwp3::kSmallMessageCapacity];
size_t size = lwp3::encodeStartPower(port, lwp3::Startup::ExecuteImmediately,
                                     lwp3::Completion::CommandFeedback, 50,
                                     message, sizeof(message));
```

Empfangene Bytes werden in zwei Schritten gelesen, erst der gemeinsame Kopf, dann der Inhalt:

```cpp
void onMessage(const uint8_t* data, size_t size) {
  lwp3::MessageView view;
  if (lwp3::parseMessage(data, size, view) != lwp3::DecodeStatus::Ok) return;

  lwp3::AttachedIoMessage io;
  if (view.type == lwp3::MessageType::HubAttachedIo &&
      lwp3::decodeAttachedIo(view, io) == lwp3::DecodeStatus::Ok) {
    // io.portId, io.event, io.ioType
  }
}
```

| Nachricht | Encoder | Decoder |
|---|---|---|
| Hub Properties | `encodeHubProperty`, `encodeSetHubName` | `decodeHubProperty` |
| Hub Actions | `encodeHubAction` | `decodeHubAction` |
| Hub Alerts | `encodeHubAlert` | `decodeHubAlert` |
| Hub Attached I/O | | `decodeAttachedIo` |
| Generic Error | | `decodeGenericError` |
| Port Information | `encodePortInformationRequest` | `decodePortInformation` |
| Port Mode Information | `encodePortModeInformationRequest` | `decodePortModeInformation` |
| Port Input Format | `encodePortInputFormatSetup` | `decodePortInputFormat` |
| Port Value | | `decodePortValue`, `PortValueReader` |
| Port Output Command | `encodeWriteDirectModeData`, `encodeStartPower` | `decodePortFeedback` |
| Advertising data | | `parseManufacturerData` |

`encodeMessage` und `parseMessage` behandeln den Kopf jeder anderen Nachricht. `formatMessage`
macht aus einer Nachricht Text für Protokolle. `HubManager::onRawMessage` reicht alle Nachrichten
der Hubs weiter.

## Entwicklung

Benötigt [PlatformIO](https://platformio.org) Core 6.1.18 oder neuer und clang-format 18.

```sh
pio test -e native            # Host-Tests
pio test -e native_sanitize   # Host-Tests mit Sanitizern (Linux, macOS)
pio run                       # baut CodecDemo für esp32dev, m5stack-core2, m5stack-cores3
PLATFORMIO_SRC_DIR=examples/SelfTest pio run -e m5stack-core2 -t upload -t monitor
```

## Quellen und Dank

Die Protokollkonstanten stammen aus der offiziellen
[Dokumentation des LEGO Wireless Protocol](https://lego.github.io/lego-ble-wireless-protocol-docs/)
3.1.00. Einige Werte, die dort fehlen, sind aus
[Legoino](https://github.com/corneliusmunz/legoino) von Cornelius Munz (MIT-Lizenz) übernommen,
ebenso die Werteformate des Farb- und Abstandssensors und der Fernbedienung. Die
Bluetooth-Verbindung nutzt [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino)
(Apache-Lizenz 2.0).

Lizenz: [GPL-3.0](LICENSE), mit einer Zusatzerlaubnis für die nur binär verfügbaren
Bibliotheken von Espressif, siehe [NOTICE](NOTICE).
