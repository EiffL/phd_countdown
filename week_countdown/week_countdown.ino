/*
 * Week countdown - reconstructed from the compiled program read off a Bluno V1.8.
 *
 * Shows the weeks left until DEADLINE on two chained 8x8 RGB LED panels:
 * 8 rows x 7 weeks (up to 56 weeks), each week being 2 LEDs wide.
 *   - full weeks left: one coloured block each, from red/orange at the top left
 *                      to green at the end; blocks disappear as weeks pass
 *   - the week under way: a blue marker after the last block; 1 LED while 4-6
 *                      days of it are left, 2 LEDs for the last 0-3
 *   - after the deadline only the blue marker in the top left corner stays lit
 *
 * Names and comments are new: the originals are not stored in compiled code.
 *
 * Wiring: panels on SPI (data D11, clock D13), latch D8; DS1307 clock on I2C (A4/A5).
 * Serial/Bluetooth: 115200 baud, commands end with CR LF.
 */
#include <SPI.h>
#include <Wire.h>

// ---------------------------------------------------------------- settings
const uint8_t LATCH_PIN = 8;
const uint8_t ROWS = 8;
const uint8_t PANELS = 2;
const uint8_t COLS = 8 * PANELS;
const uint8_t PWM_STEPS = 10;        // brightness steps per refresh
const uint8_t COLOR_DIVISOR = 32;    // 0-255 colour -> 0-7 brightness
const uint16_t TIMER_START = 0xFFCF; // 49 ticks of 64 us between refreshes
const uint8_t RTC_ADDRESS = 0x68;
const unsigned long REDRAW_MS = 10000;
const uint8_t BUFFER_SIZE = 50;

struct DateTime { int second, minute, hour, weekday, day, month, year; };

DateTime deadline;
DateTime now;

// ------------------------------------------------------------- LED panels
volatile uint8_t red[ROWS][COLS], green[ROWS][COLS], blue[ROWS][COLS];

void setPixel(int row, int col, uint8_t r, uint8_t g, uint8_t b) {
  red[row][col] = r / COLOR_DIVISOR;
  green[row][col] = g / COLOR_DIVISOR;
  blue[row][col] = b / COLOR_DIVISOR;
}

// hue 0-360 (0 red, 120 green, 240 blue), saturation and value 0-100
void setPixelHSV(int row, int col, int hue, int sat, int val) {
  hue = constrain(hue, 0, 360);
  float s = constrain(sat, 0, 100) / 100.0;
  float v = constrain(val, 0, 100) / 100.0;
  float t = (hue % 120) / 120.0;
  if (hue == 360) t = 1.0;
  float fall = 1 - t;
  float white = 1 - s;
  float scale = v * 255.0;
  int down = ((1 - fall) * white + fall) * scale;
  int up = (fall * white + t) * scale;
  int low = scale * white;
  if (hue < 120)      setPixel(row, col, down, up, low);
  else if (hue < 240) setPixel(row, col, low, down, up);
  else                setPixel(row, col, up, low, down);
}

void refreshPanels() {
  for (uint8_t step = 0; step < PWM_STEPS; step++) {
    for (uint8_t row = 0; row < ROWS; row++) {
      digitalWrite(LATCH_PIN, LOW);
      for (int8_t panel = PANELS - 1; panel >= 0; panel--) {
        uint8_t r = 0, g = 0, b = 0;
        for (uint8_t i = 0; i < 8; i++) {
          uint8_t col = panel * 8 + i;
          if (step < red[row][col])   r |= 1 << i;
          if (step < green[row][col]) g |= 1 << i;
          if (step < blue[row][col])  b |= 1 << i;
        }
        SPI.transfer(b);
        SPI.transfer(g);
        SPI.transfer(r);
      }
      SPI.transfer(1 << row);
      digitalWrite(LATCH_PIN, HIGH);
    }
  }
  // Blank the panels until the next refresh
  digitalWrite(LATCH_PIN, LOW);
  for (uint8_t i = 0; i < PANELS * 3 + 1; i++) SPI.transfer(0);
  digitalWrite(LATCH_PIN, HIGH);
}

ISR(TIMER1_OVF_vect) {
  TIMSK1 &= ~_BV(TOIE1);
  refreshPanels();
  TCNT1 = TIMER_START;
  TIMSK1 |= _BV(TOIE1);
}

void beginPanels() {
  SPI.begin();
  SPI.setBitOrder(MSBFIRST);
  SPI.setClockDivider(SPI_CLOCK_DIV2);
  pinMode(LATCH_PIN, OUTPUT);
  TCCR1A = 0;                      // normal counting mode
  TCCR1B = _BV(CS12) | _BV(CS10);  // 16 MHz / 1024
  TCNT1 = TIMER_START;
  TIMSK1 |= _BV(TOIE1);
}

// ------------------------------------------------------------ DS1307 clock
uint8_t toBcd(int n) { return (n / 10) * 16 + n % 10; }
int fromBcd(uint8_t b) { return (b >> 4) * 10 + (b & 0x0F); }

void readClock(DateTime &t) {
  Wire.beginTransmission(RTC_ADDRESS);
  Wire.write((uint8_t)0);
  Wire.endTransmission();
  Wire.requestFrom(RTC_ADDRESS, (uint8_t)7);
  t.second = fromBcd(Wire.read() & 0x7F);
  t.minute = fromBcd(Wire.read() & 0x7F);
  t.hour = fromBcd(Wire.read() & 0x3F);
  t.weekday = Wire.read() & 0x07;
  t.day = fromBcd(Wire.read() & 0x3F);
  t.month = fromBcd(Wire.read() & 0x3F);
  t.year = 2000 + fromBcd(Wire.read());
}

void writeClock(const DateTime &t) {
  Wire.beginTransmission(RTC_ADDRESS);
  Wire.write((uint8_t)0);
  Wire.write(toBcd(t.second));
  Wire.write(toBcd(t.minute));
  Wire.write(toBcd(t.hour));
  Wire.write(t.weekday);
  Wire.write(toBcd(t.day));
  Wire.write(toBcd(t.month));
  Wire.write(toBcd(t.year - 2000));
  Wire.write((uint8_t)0);          // square-wave output off
  Wire.endTransmission();
}

void disableSquareWave() {
  Wire.beginTransmission(RTC_ADDRESS);
  Wire.write((uint8_t)7);
  Wire.write((uint8_t)0);
  Wire.endTransmission();
}

// ----------------------------------------------------------------- display
long julianDay(const DateTime &t) {
  long a = (14 - t.month) / 12;
  long y = t.year + 4800L - a;
  long m = t.month + 12 * a - 3;
  return t.day + (153 * m + 2) / 5 + 365 * y + y / 4 - y / 100 + y / 400 - 32045;
}

bool firstDraw;
unsigned long lastDraw;
int currentRow, currentCol;

void drawWeeks() {
  if (!firstDraw && millis() - lastDraw <= REDRAW_MS) return;

  readClock(now);
  long days = julianDay(deadline) - julianDay(now);
  long weeks = days / 7;
  long extraDays = days % 7;

  for (int row = 0; row < ROWS; row++) {
    for (int i = 0; i < 7; i++) {
      int col = 1 + 2 * i;
      long n = weeks - (7 * row + i);   // full weeks left, counted from this block
      if (n > 0) {
        int hue = max(150 - 4 * (int)n, 0);
        setPixelHSV(row, col, hue, 99, 99);
        setPixelHSV(row, col + 1, hue, 99, 99);
      } else if (n == 0) {
        currentRow = row;
        currentCol = col;
      } else {
        setPixel(row, col, 0, 0, 0);
        setPixel(row, col + 1, 0, 0, 0);
      }
    }
  }

  setPixelHSV(currentRow, currentCol, 240, 100, 100);
  if (extraDays < 4) setPixelHSV(currentRow, currentCol + 1, 240, 100, 100);
  else               setPixel(currentRow, currentCol + 1, 0, 0, 0);

  firstDraw = false;
  lastDraw = millis();
}

// ---------------------------------------------------------------- commands
char buffer[BUFFER_SIZE];
uint8_t length;

// The original only recognises these commands; neither one does anything yet.
void handleCommand() {
  Serial.write((uint8_t *)buffer, BUFFER_SIZE);   // echo the whole buffer
  if (strncmp(buffer, "BT+", 3) != 0)              Serial.println("ERROR");
  else if (strncmp(buffer + 3, "set_time", 8) == 0) Serial.println("CMD SET");
  else if (strncmp(buffer + 3, "get_time", 8) == 0) Serial.println("CMD GET");
  else                                             Serial.println("UNKNOWN");
}

// -------------------------------------------------------------------- main
void setup() {
  deadline = {0, 0, 10, 2, 1, 9, 2015};  // Tuesday 1 September 2015, 10:00

  Serial.begin(115200);
  Wire.begin();
  beginPanels();

  readClock(now);
  if (now.year < 2014) {                  // clock lost its time: set a default
    DateTime fallback = {1, 15, 9, 3, 8, 10, 2014};
    writeClock(fallback);
  }
  disableSquareWave();

  firstDraw = true;
  lastDraw = millis();
}

void loop() {
  drawWeeks();
  if (Serial.available() > 0) {
    buffer[length++] = Serial.read();
    if (length >= 2 && buffer[length - 2] == '\r' && buffer[length - 1] == '\n') {
      handleCommand();
      length = 0;
    }
    if (length >= BUFFER_SIZE) length = 0;
  }
}
