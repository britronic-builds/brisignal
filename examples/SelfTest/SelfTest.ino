// Self test of the library with real devices. Needs an M5Stack Core2, a 2 Port Hub (88009) with
// a train motor (88011) and the remote control (88010).
//
// The display shows which button has to be pressed: at the start the green buttons of the hub and
// the remote control, after about a minute the six other buttons of the remote control, one after
// the other, and then once more the green button of the hub. Everything else runs by itself.
//
// The sketch checks every step by the answers of the hub and shows PASS or FAIL on the display
// and the serial port (115200 baud). At the end it prints a report with all received bytes. Touch
// the display, or send "r", to print it again.
//
// The motor runs for two seconds in each direction: make sure that the train cannot fall off the
// table. The name of the hub is changed for a moment and then restored.
//
// Needs the library M5Unified for the display. Without a display, the serial output is complete.
#include <BriSignal.h>
#include <M5Unified.h>

#include "SelfTestRunner.h"

using selftest::Outcome;

uint32_t now() { return millis(); }

// Two columns with the steps between a title and two lines for the status. A button to press
// covers the steps.
class Screen {
 public:
  void begin() {
    if (M5.Display.width() < M5.Display.height()) M5.Display.setRotation(1);
    M5.Display.fillScreen(TFT_BLACK);
    drawTitle();
  }

  void drawStep(size_t index, const selftest::Step& step) {
    if (prompting_) return;  // drawn by endPrompt()
    const int x = index < kRows ? 0 : kColumnWidth;
    const int y = kTop + static_cast<int>(index % kRows) * kRowHeight;
    M5.Display.setFont(&fonts::DejaVu9);
    M5.Display.fillRect(x, y, kColumnWidth, kRowHeight, TFT_BLACK);
    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5.Display.drawString(step.shortName, x + 4, y + 2);
    M5.Display.setTextColor(color(step.outcome), TFT_BLACK);
    M5.Display.drawRightString(text(step.outcome), x + kColumnWidth - 8, y + 2);
    M5.Display.setFont(&fonts::Font2);
  }

  void drawStatus(const char* text, uint16_t background) {
    const int y = kStatusTop;
    const int height = M5.Display.height() - y;
    M5.Display.fillRect(0, y, M5.Display.width(), height, background);
    M5.Display.setTextColor(background == TFT_YELLOW ? TFT_BLACK : TFT_WHITE, background);
    M5.Display.setTextWrap(true);
    M5.Display.setCursor(4, y + 1);
    M5.Display.print(text);
  }

  // Shows the button in large letters and marks it in a drawing of the remote control or hub.
  void drawPrompt(const selftest::Prompt& prompt) {
    prompting_ = true;
    M5.Display.fillRect(0, 0, M5.Display.width(), kStatusTop, TFT_BLACK);
    if (prompt.kind == selftest::Prompt::Kind::HubButton) {
      drawLines("PRESS", "GREEN", "button of", "the HUB", TFT_GREEN);
      M5.Display.fillRoundRect(210, 30, 90, 140, 8, TFT_LIGHTGREY);
      M5.Display.fillCircle(255, 100, 20, TFT_GREEN);
      M5.Display.drawCircle(255, 100, 27, TFT_BLACK);
      M5.Display.drawCircle(255, 100, 28, TFT_BLACK);
      return;
    }
    const bool left = prompt.side == lwp3::RemoteSide::Left;
    const uint16_t buttonColor = prompt.button == lwp3::RemoteButton::Stop ? TFT_RED : TFT_YELLOW;
    const char* const name = prompt.button == lwp3::RemoteButton::Plus   ? "PLUS"
                             : prompt.button == lwp3::RemoteButton::Stop ? "RED"
                                                                         : "MINUS";
    char number[16];
    snprintf(number, sizeof(number), "%u of %u", prompt.number, prompt.count);
    drawLines(number, left ? "LEFT" : "RIGHT", "side", name, buttonColor);
    // The remote control as seen with the plus buttons at the top.
    constexpr int kSideX[] = {190, 262};
    for (int side = 0; side < 2; ++side) {
      const int x = kSideX[side];
      M5.Display.fillRoundRect(x, 20, 52, 160, 8, TFT_LIGHTGREY);
      for (int i = 0; i < 3; ++i) {
        const int y = 48 + 52 * i;
        const lwp3::RemoteButton button = i == 0   ? lwp3::RemoteButton::Plus
                                          : i == 1 ? lwp3::RemoteButton::Stop
                                                   : lwp3::RemoteButton::Minus;
        const bool marked = (side == 0) == left && button == prompt.button;
        M5.Display.fillCircle(x + 26, y, 20, marked ? buttonColor : TFT_DARKGREY);
        if (marked) {
          M5.Display.drawCircle(x + 26, y, 23, TFT_BLACK);
          M5.Display.drawCircle(x + 26, y, 24, TFT_BLACK);
        }
        if (i == 1) continue;
        const uint16_t sign = marked ? TFT_BLACK : TFT_WHITE;
        M5.Display.fillRect(x + 16, y - 2, 21, 5, sign);
        if (i == 0) M5.Display.fillRect(x + 24, y - 10, 5, 21, sign);
      }
    }
    M5.Display.fillCircle(252, 100, 6, TFT_DARKGREEN);  // the green button
  }

  // The caller draws the steps again.
  void endPrompt() {
    prompting_ = false;
    M5.Display.fillRect(0, 0, M5.Display.width(), kStatusTop, TFT_BLACK);
    drawTitle();
  }

  void drawResult(bool passed) {
    M5.Display.setTextColor(passed ? TFT_GREEN : TFT_RED, TFT_BLACK);
    M5.Display.drawRightString(passed ? "ALL PASSED" : "NOT PASSED", M5.Display.width() - 8, 2);
  }

 private:
  static constexpr size_t kRows = 14;
  static_assert(selftest::kStepCount <= 2 * kRows, "the steps do not fit on the display");
  static constexpr int kTop = 20;
  static constexpr int kRowHeight = 13;
  static constexpr int kColumnWidth = 160;
  static constexpr int kStatusTop = kTop + static_cast<int>(kRows) * kRowHeight + 2;

  bool prompting_ = false;

  static void drawTitle() {
    M5.Display.setFont(&fonts::Font2);
    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5.Display.drawString("LWP3 self test", 4, 2);
  }

  // Second and fourth line are the important ones.
  static void drawLines(const char* first, const char* second, const char* third,
                        const char* fourth, uint16_t color) {
    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5.Display.setFont(&fonts::FreeSansBold12pt7b);
    M5.Display.drawString(first, 8, 12);
    M5.Display.drawString(third, 8, 98);
    M5.Display.setFont(&fonts::FreeSansBold24pt7b);
    M5.Display.drawString(second, 8, 46);
    M5.Display.setTextColor(color, TFT_BLACK);
    M5.Display.drawString(fourth, 8, 132);
    M5.Display.setFont(&fonts::Font2);
  }

  static uint16_t color(Outcome outcome) {
    switch (outcome) {
      case Outcome::Pass:
        return TFT_GREEN;
      case Outcome::Fail:
        return TFT_RED;
      case Outcome::Skip:
        return TFT_ORANGE;
      case Outcome::Running:
        return TFT_CYAN;
      case Outcome::Pending:
        break;
    }
    return TFT_DARKGREY;
  }

  static const char* text(Outcome outcome) {
    if (outcome == Outcome::Pending) return "-";
    return outcome == Outcome::Running ? "..." : selftest::outcomeName(outcome);
  }
};

Screen screen;

void drawAllSteps();

class DeviceOutput final : public selftest::Output {
 public:
  void stepChanged(size_t index, const selftest::Step& step) override {
    screen.drawStep(index, step);
    if (step.outcome == Outcome::Running) return;
    Serial.printf("%2u %s  %s: %s\n", static_cast<unsigned>(index + 1),
                  selftest::outcomeName(step.outcome), step.name, step.detail);
  }
  void status(const char* text) override {
    screen.drawStatus(text, strncmp(text, "MOTOR", 5) == 0 ? TFT_YELLOW : TFT_NAVY);
    // The countdowns would fill the serial output.
    const bool countdown = strstr(text, " s)") != nullptr || strstr(text, "left") != nullptr;
    if (!countdown || millis() - lastCountdown_ >= 10000) {
      Serial.println(text);
      if (countdown) lastCountdown_ = millis();
    }
  }
  void prompt(const selftest::Prompt& prompt) override {
    if (prompt.kind == selftest::Prompt::Kind::None) {
      screen.endPrompt();
      drawAllSteps();
      return;
    }
    screen.drawPrompt(prompt);
    if (prompt.kind == selftest::Prompt::Kind::HubButton) {
      Serial.println("PRESS NOW: green button of the HUB");
    } else {
      Serial.printf(
          "PRESS NOW: remote control, %s side, %s button (%u of %u)\n",
          lwp3::remoteSideName(prompt.side),
          prompt.button == lwp3::RemoteButton::Stop ? "red" : lwp3::remoteButtonName(prompt.button),
          prompt.number, prompt.count);
    }
  }
  void reportLine(const char* text) override { Serial.println(text); }

 private:
  uint32_t lastCountdown_ = 0;
};

DeviceOutput output;
lwp3::HubManager hubs;
selftest::Runner runner(hubs, now, output);
bool started = false;
bool reported = false;

void drawAllSteps() {
  for (size_t i = 0; i < selftest::kStepCount; ++i) screen.drawStep(i, runner.step(i));
}

void printReport() {
  Serial.println();
  Serial.println("===== LWP3 SELF TEST REPORT BEGIN =====");
  Serial.printf("Sketch built %s %s, Arduino core %s, chip %s\n", __DATE__, __TIME__,
                ESP_ARDUINO_VERSION_STR, ESP.getChipModel());
  Serial.printf(
      "Notifications lost in the queue: %lu, smallest free heap: %lu bytes\n",
      static_cast<unsigned long>(lwp3::NimbleTransport::instance().droppedNotifications()),
      static_cast<unsigned long>(ESP.getMinFreeHeap()));
  runner.printReport();
  Serial.println("===== LWP3 SELF TEST REPORT END =====");
}

void setup() {
  auto config = M5.config();
  M5.begin(config);
  Serial.begin(115200);
  screen.begin();
  drawAllSteps();
  Serial.println("LWP3 self test");
  started = hubs.begin();
  if (!started) {
    Serial.println("FAIL: Bluetooth could not be started");
    screen.drawStatus("FAIL: Bluetooth could not be started", TFT_RED);
    return;
  }
  runner.start();
}

void loop() {
  if (!started) return;
  M5.update();
  hubs.update();
  runner.update();
  if (!runner.isFinished()) return;

  bool print = !reported;
  if (!reported) {
    reported = true;
    screen.drawResult(runner.isPassed());
  }
  print = print || M5.BtnA.wasClicked();
  print = print || (M5.Touch.getCount() > 0 && M5.Touch.getDetail().wasPressed());
  while (Serial.available() > 0) print = Serial.read() == 'r' || print;
  if (print) printReport();
}
