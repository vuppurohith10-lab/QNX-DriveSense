#include <Arduino.h>
#include <BluetoothSerial.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

// =====================================================
// TFT GPIO CONFIGURATION
// =====================================================

#define TFT_CS    5
#define TFT_RST   4
#define TFT_DC    2
#define TFT_SCK   18
#define TFT_MOSI  23

// =====================================================
// HC-05 BLUETOOTH CONFIGURATION
// =====================================================

uint8_t hc05Address[] = {
  0x20, 0x26, 0x01,
  0x01, 0x0D, 0xB2
};

BluetoothSerial SerialBT;

Adafruit_ST7735 tft(
  TFT_CS,
  TFT_DC,
  TFT_RST
);

// =====================================================
// GUI COLORS - RGB565
// =====================================================

#define C_BG        0x0863
#define C_HEADER    0x1107
#define C_PANEL     0x1106
#define C_BORDER    0x320B

#define C_CYAN      0x56DF
#define C_GREEN     0x37F2
#define C_YELLOW    0xFDE7
#define C_RED       0xFA8A
#define C_WHITE     0xFFFF
#define C_MUTED     0x9D79

#define C_GREEN_BG  0x11E5
#define C_YELLOW_BG 0x3982
#define C_RED_BG    0x48C4

// =====================================================
// RECEIVE BUFFER AND CONNECTION STATE
// =====================================================

String rxBuffer;
String lastMessage;

String previousSign;
String previousScreen;
String previousFooter;

bool overflow = false;
bool btConnected = false;
bool staleShown = false;

unsigned long lastRx = 0;
unsigned long lastRetry = 0;

const unsigned long RETRY_MS = 5000;
const unsigned long STALE_MS = 2000;

const size_t MAX_PACKET = 512;

// =====================================================
// CENTER TEXT HELPER
// =====================================================

void centerText(
  const String &text,
  int16_t y,
  uint8_t size,
  uint16_t color
) {

  int16_t availableWidth = tft.width() - 16;

  while (
    size > 1 &&
    text.length() * 6 * size > availableWidth
  ) {
    size--;
  }

  String visible = text;

  int maxChars = availableWidth / (6 * size);

  if (visible.length() > maxChars) {
    visible = visible.substring(0, maxChars - 3)
              + "...";
  }

  int16_t textWidth =
    visible.length() * 6 * size;

  int16_t x =
    (tft.width() - textWidth) / 2;

  tft.setTextSize(size);
  tft.setTextColor(color);
  tft.setTextWrap(false);

  tft.setCursor(x, y);
  tft.print(visible);
}

// =====================================================
// DRAW STATIC GUI
// =====================================================

void drawGUI() {

  tft.fillScreen(C_BG);
  tft.setTextWrap(false);

  // Main header
  tft.fillRect(
    0, 0,
    tft.width(), 22,
    C_HEADER
  );

  centerText(
    "QNX V2V",
    3,
    2,
    C_CYAN
  );

  tft.drawFastHLine(
    0, 22,
    tft.width(),
    C_BORDER
  );

  // ML detection heading
  centerText(
    "ML DETECTION",
    28,
    1,
    C_MUTED
  );

  // Footer separator
  tft.drawFastHLine(
    0,
    tft.height() - 17,
    tft.width(),
    C_BORDER
  );

  previousSign = "";
  previousScreen = "";
  previousFooter = "";
}

// =====================================================
// BLUETOOTH CONNECTION FOOTER
// =====================================================

void showFooter(
  const String &status,
  uint16_t color,
  const String &extra = "",
  uint16_t extraColor = C_GREEN
) {

  String key =
    status + "|" +
    extra + "|" +
    String(color) + "|" +
    String(extraColor);

  if (key == previousFooter) {
    return;
  }

  previousFooter = key;

  int16_t y = tft.height() - 16;

  tft.fillRect(
    0, y,
    tft.width(), 16,
    C_HEADER
  );

  // Connection indicator
  tft.fillCircle(
    8, y + 7,
    3,
    color
  );

  tft.setCursor(16, y + 4);
  tft.setTextSize(1);
  tft.setTextColor(color);

  tft.print(status);

  // Optional LIVE / STALE indicator
  if (extra.length() > 0) {

    int16_t x =
      tft.width() - 4 -
      extra.length() * 6;

    int16_t statusEnd =
      16 + status.length() * 6;

    if (x > statusEnd + 3) {

      tft.setCursor(x, y + 4);
      tft.setTextColor(extraColor);
      tft.print(extra);
    }
  }
}

// =====================================================
// CLEAR DETECTION AREA
// =====================================================

void clearDetection() {

  tft.fillRect(
    0, 39,
    tft.width(),
    tft.height() - 57,
    C_BG
  );
}

// =====================================================
// EXTRACT ONLY SIGN FIELD
// =====================================================

String extractField(
  const String &message,
  const String &key
) {

  int start = 0;

  while (start < (int)message.length()) {

    int end = message.indexOf(';', start);

    if (end < 0) {
      end = message.length();
    }

    String field =
      message.substring(start, end);

    field.trim();

    int separator = field.indexOf(':');

    if (separator < 0) {
      separator = field.indexOf('=');
    }

    if (separator >= 0) {

      String fieldKey =
        field.substring(0, separator);

      fieldKey.trim();

      if (fieldKey.equalsIgnoreCase(key)) {

        String value =
          field.substring(separator + 1);

        value.trim();

        return value;
      }
    }

    start = end + 1;
  }

  return "";
}

// =====================================================
// FORMAT SIGN FOR DISPLAY
// =====================================================

String formatSign(String sign) {

  sign.trim();
  sign.toUpperCase();

  sign.replace("_", " ");
  sign.replace("-", " ");

  return sign;
}

// =====================================================
// DRAW WARNING TRIANGLE
// =====================================================

void drawWarningIcon(uint16_t color) {

  int16_t cx = tft.width() / 2;

  tft.drawTriangle(
    cx, 41,
    cx - 19, 72,
    cx + 19, 72,
    color
  );

  tft.drawTriangle(
    cx, 43,
    cx - 17, 71,
    cx + 17, 71,
    color
  );

  tft.fillRoundRect(
    cx - 1, 51,
    3, 11,
    1, color
  );

  tft.fillCircle(
    cx, 66,
    1, color
  );
}

// =====================================================
// DRAW SPEED BUMP ICON
// =====================================================

void drawSpeedBumpIcon() {

  int16_t cx = tft.width() / 2;

  // Warning triangle
  tft.drawTriangle(
    cx, 41,
    cx - 20, 73,
    cx + 20, 73,
    C_YELLOW
  );

  tft.drawTriangle(
    cx, 43,
    cx - 18, 72,
    cx + 18, 72,
    C_YELLOW
  );

  // Road line
  tft.drawFastHLine(
    cx - 12, 67,
    24, C_YELLOW
  );

  // Speed bump shape
  tft.drawLine(
    cx - 9, 67,
    cx - 5, 61,
    C_YELLOW
  );

  tft.drawLine(
    cx - 5, 61,
    cx + 5, 61,
    C_YELLOW
  );

  tft.drawLine(
    cx + 5, 61,
    cx + 9, 67,
    C_YELLOW
  );
}

// =====================================================
// DRAW STOP SIGN ICON
// =====================================================

void drawStopIcon() {

  int16_t cx = tft.width() / 2;
  int16_t cy = 57;

  tft.fillCircle(
    cx, cy,
    15, C_RED
  );

  tft.drawCircle(
    cx, cy,
    15, C_WHITE
  );

  tft.fillRoundRect(
    cx - 10, cy - 2,
    20, 5,
    1, C_WHITE
  );
}

// =====================================================
// DRAW CHECK ICON
// =====================================================

void drawCheckIcon() {

  int16_t cx = tft.width() / 2;
  int16_t cy = 57;

  tft.drawCircle(
    cx, cy,
    15, C_GREEN
  );

  tft.drawLine(
    cx - 8, cy,
    cx - 2, cy + 6,
    C_GREEN
  );

  tft.drawLine(
    cx - 2, cy + 6,
    cx + 9, cy - 7,
    C_GREEN
  );

  tft.drawLine(
    cx - 8, cy + 1,
    cx - 2, cy + 7,
    C_GREEN
  );

  tft.drawLine(
    cx - 2, cy + 7,
    cx + 9, cy - 6,
    C_GREEN
  );
}

// =====================================================
// DRAW WAITING ICON
// =====================================================

void drawWaitingIcon(uint16_t color) {

  int16_t cx = tft.width() / 2;
  int16_t cy = 57;

  tft.drawCircle(
    cx, cy,
    14, color
  );

  tft.drawFastVLine(
    cx, cy - 9,
    10, color
  );

  tft.drawLine(
    cx, cy,
    cx + 7, cy + 5,
    color
  );
}

// =====================================================
// DRAW DISCONNECTED ICON
// =====================================================

void drawDisconnectedIcon() {

  int16_t cx = tft.width() / 2;
  int16_t cy = 57;

  tft.drawCircle(
    cx, cy,
    15, C_RED
  );

  tft.drawLine(
    cx - 7, cy - 7,
    cx + 7, cy + 7,
    C_RED
  );

  tft.drawLine(
    cx + 7, cy - 7,
    cx - 7, cy + 7,
    C_RED
  );
}

// =====================================================
// DRAW HIGHLIGHTED DETECTION BOX
// =====================================================

void drawResultBox(
  const String &text,
  uint16_t foreground,
  uint16_t background
) {

  int16_t y = 79;
  int16_t height = 28;

  tft.fillRoundRect(
    4, y,
    tft.width() - 8,
    height,
    5,
    background
  );

  tft.drawRoundRect(
    4, y,
    tft.width() - 8,
    height,
    5,
    foreground
  );

  uint8_t size = 2;

  if (text.length() * 12 > tft.width() - 16) {
    size = 1;
  }

  int16_t textY =
    y + (height - 8 * size) / 2;

  centerText(
    text,
    textY,
    size,
    foreground
  );
}

// =====================================================
// DISPLAY ML SIGN DETECTION
// =====================================================

void showSign(const String &rawSign) {

  String sign = formatSign(rawSign);

  // Avoid flickering when detection is unchanged
  if (
    previousScreen == "LIVE" &&
    previousSign == sign
  ) {

    showFooter(
      "BT CONNECTED",
      C_GREEN,
      "LIVE",
      C_GREEN
    );

    return;
  }

  previousScreen = "LIVE";
  previousSign = sign;

  clearDetection();

  // SPEED BUMP
  if (sign == "SPEED BUMP") {

    drawSpeedBumpIcon();

    drawResultBox(
      sign,
      C_YELLOW,
      C_YELLOW_BG
    );
  }

  // STOP SIGN
  else if (
    sign == "STOP" ||
    sign == "STOP SIGN"
  ) {

    drawStopIcon();

    drawResultBox(
      sign,
      C_RED,
      C_RED_BG
    );
  }

  // No sign detected
  else if (
    sign == "NONE" ||
    sign == "NO SIGN" ||
    sign == "NO DETECTION"
  ) {

    drawCheckIcon();

    drawResultBox(
      "NO SIGN",
      C_GREEN,
      C_GREEN_BG
    );
  }

  // Other signs
  else {

    drawWarningIcon(C_YELLOW);

    drawResultBox(
      sign,
      C_YELLOW,
      C_YELLOW_BG
    );
  }

  showFooter(
    "BT CONNECTED",
    C_GREEN,
    "LIVE",
    C_GREEN
  );
}

// =====================================================
// DISPLAY SYSTEM STATUS
// =====================================================

void showStatusScreen(
  const String &status,
  uint16_t color
) {

  if (previousScreen == status) {
    return;
  }

  previousScreen = status;
  previousSign = "";

  clearDetection();

  if (
    status == "LINK LOST" ||
    status == "BT ERROR"
  ) {

    drawDisconnectedIcon();
  }

  else if (
    status == "NO LIVE DATA" ||
    status == "NO SIGN DATA" ||
    status == "STALE SIGN"
  ) {

    drawWarningIcon(color);
  }

  else {

    drawWaitingIcon(color);
  }

  uint16_t background =
    color == C_RED
      ? C_RED_BG
      : C_YELLOW_BG;

  drawResultBox(
    status,
    color,
    background
  );
}

// =====================================================
// PROCESS RECEIVED QNX MESSAGE
// =====================================================

void showMessage(const String &msg) {

  // Extract only the ML SIGN field
  String sign = extractField(msg, "SIGN");

  // SRC is used internally to reject explicitly stale
  // detections. It is never displayed.
  String source = extractField(msg, "SRC");

  if (source.equalsIgnoreCase("STALE")) {

    showStatusScreen(
      "STALE SIGN",
      C_RED
    );

    showFooter(
      "BT CONNECTED",
      C_GREEN,
      "STALE",
      C_RED
    );

    return;
  }

  // Do not display an old sign if SIGN is missing
  if (sign.length() == 0) {

    showStatusScreen(
      "NO SIGN DATA",
      C_YELLOW
    );

    showFooter(
      "BT CONNECTED",
      C_GREEN
    );

    return;
  }

  // Display only the sign
  showSign(sign);

  // Clean Serial Monitor output
  Serial.print("ML SIGN: ");
  Serial.println(formatSign(sign));
}

// =====================================================
// CONNECT ESP32 TO HC-05
// =====================================================

void connectHC05() {

  showStatusScreen(
    "CONNECTING",
    C_YELLOW
  );

  showFooter(
    "BT CONNECTING",
    C_YELLOW
  );

  Serial.println("Connecting to HC-05...");

  Serial.printf(
    "MAC: %02X:%02X:%02X:%02X:%02X:%02X\n",
    hc05Address[0],
    hc05Address[1],
    hc05Address[2],
    hc05Address[3],
    hc05Address[4],
    hc05Address[5]
  );

  // Original Bluetooth connection
  btConnected =
    SerialBT.connect(hc05Address);

  rxBuffer = "";
  overflow = false;
  staleShown = false;

  if (btConnected) {

    Serial.println("HC-05 connected");

    lastRx = millis();

    showStatusScreen(
      "WAITING",
      C_YELLOW
    );

    showFooter(
      "BT CONNECTED",
      C_GREEN
    );
  }

  else {

    Serial.println("Connection failed");

    showStatusScreen(
      "LINK LOST",
      C_RED
    );

    showFooter(
      "BT DISCONNECTED",
      C_RED
    );
  }

  lastRetry = millis();
}

// =====================================================
// SETUP
// =====================================================

void setup() {

  Serial.begin(115200);

  rxBuffer.reserve(MAX_PACKET);
  lastMessage.reserve(MAX_PACKET);

  // Initialize SPI and TFT
  SPI.begin(
    TFT_SCK,
    -1,
    TFT_MOSI,
    TFT_CS
  );

  tft.initR(INITR_BLACKTAB);
  tft.setRotation(1);
  tft.setTextWrap(false);

  drawGUI();

  showStatusScreen(
    "STARTING",
    C_YELLOW
  );

  showFooter(
    "INITIALIZING",
    C_YELLOW
  );

  // Bluetooth master mode
  if (!SerialBT.begin("ESP32_V2V", true)) {

    showStatusScreen(
      "BT ERROR",
      C_RED
    );

    showFooter(
      "INIT FAILED",
      C_RED
    );

    Serial.println(
      "Bluetooth initialization failed"
    );

    while (true) {
      delay(1000);
    }
  }

  connectHC05();
}

// =====================================================
// MAIN LOOP
// =====================================================

void loop() {

  // ---------------------------------------------------
  // AUTOMATIC BLUETOOTH RECONNECTION
  // ---------------------------------------------------

  if (!SerialBT.connected()) {

    if (btConnected) {

      btConnected = false;

      rxBuffer = "";
      overflow = false;

      showStatusScreen(
        "LINK LOST",
        C_RED
      );

      showFooter(
        "BT DISCONNECTED",
        C_RED
      );

      Serial.println(
        "Bluetooth disconnected"
      );
    }

    if (
      millis() - lastRetry >= RETRY_MS
    ) {

      connectHC05();
    }

    delay(20);
    return;
  }

  // ---------------------------------------------------
  // ORIGINAL BLUETOOTH DATA RECEPTION
  // ---------------------------------------------------

  while (SerialBT.available()) {

    int received = SerialBT.read();

    if (received < 0) {
      break;
    }

    char c = (char)received;

    if (c == '\r') {
      continue;
    }

    // Complete QNX packet
    if (c == '\n') {

      if (
        !overflow &&
        rxBuffer.length() > 0
      ) {

        lastMessage = rxBuffer;

        lastRx = millis();
        staleShown = false;

        // Only display the ML SIGN field
        showMessage(lastMessage);
      }

      rxBuffer = "";
      overflow = false;
    }

    else {

      if (!overflow) {

        if (
          rxBuffer.length() < MAX_PACKET
        ) {

          rxBuffer += c;
        }

        else {

          overflow = true;
          rxBuffer = "";

          Serial.println(
            "RX packet too long"
          );
        }
      }
    }
  }

  // ---------------------------------------------------
  // STALE QNX DATA DETECTION
  // ---------------------------------------------------

  if (
    !staleShown &&
    millis() - lastRx > STALE_MS
  ) {

    showStatusScreen(
      "NO LIVE DATA",
      C_RED
    );

    showFooter(
      "BT CONNECTED",
      C_GREEN,
      "STALE",
      C_RED
    );

    staleShown = true;

    Serial.println("QNX data timeout");
  }

  delay(5);
}
