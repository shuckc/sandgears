// ESP32-C3 SuperMini as an AVR ISP programmer (STK500v1 protocol, the same one
// ArduinoISP speaks). avrdude talks to it with:  -c stk500v1 -P /dev/ttyACM0
//
// Built for programming the 3D printer board's ATmega1284P (5 V) through its
// J3 header. The C3 is a 3.3 V part. Wiring that worked on this board:
//
//   C3 GPIO4 ----------------- J3.5 SCK    direct wire (see below)
//   C3 GPIO6 ----------------- J3.6 MOSI   direct wire
//   C3 GPIO7 --1k------------- J3.7 RESET
//   C3 GPIO5 --+--1k---------- J3.3 MISO
//              +--2k-- GND              (divider: 5 V -> 3.3 V; 2 x 1k is fine)
//   C3 GND ------------------- J3.8 GND
//   jumper   J3.7 -- J3.8               holds the target in reset throughout
//
// Board quirks found the hard way:
//  - RESET has a stiff 1k pull-up, so the C3 can't pull it low through 1k
//    (it only gets to ~2.6 V). The J3.7-J3.8 jumper holds it low instead.
//  - SCK/MOSI/MISO each carry ~11k down / ~15k up (SD card level shifting).
//    Through 1k, the C3's 3.3 V high only reached ~3.1 V, too close to the
//    ATmega's 3.0 V threshold, so SCK and MOSI are wired direct.
//  - Direct SCK/MOSI are only safe while the jumper holds the target in reset:
//    a running target drives them at 5 V. Jumper on before connecting them;
//    disconnect them before removing the jumper.
//
// SPI is bit-banged slowly (~80 kHz). RESET is open-drain (pulled low or
// released, never driven high). All pins go back to inputs when not
// programming. Extra debug commands: '!' pulse RESET 2 s, '@' hold RESET low
// until the next byte, '?' report the raw programming-enable reply.

#include <Arduino.h>

static const int PIN_SCK = 4;
static const int PIN_MISO = 5;
static const int PIN_MOSI = 6;
static const int PIN_RESET = 7;
static const int PIN_LED = 8;      // SuperMini onboard LED, active low

static const uint32_t HALF_BIT_US = 6;

// STK500v1 constants
#define STK_OK 0x10
#define STK_FAILED 0x11
#define STK_UNKNOWN 0x12
#define STK_INSYNC 0x14
#define STK_NOSYNC 0x15
#define CRC_EOP 0x20

static uint8_t buff[512];
static uint32_t here;              // word address, set by LOAD_ADDRESS
static uint16_t pagesize = 256;    // bytes, set by SET_DEVICE
static uint16_t eepromsize = 4096;
static bool pmode = false;

static uint8_t getch() {
  while (!Serial.available()) delay(0);
  return Serial.read();
}

static void fill(int n) {
  for (int i = 0; i < n; i++) buff[i] = getch();
}

static uint8_t spi_byte(uint8_t out) {
  uint8_t in = 0;
  for (int i = 7; i >= 0; i--) {
    digitalWrite(PIN_MOSI, (out >> i) & 1);
    delayMicroseconds(HALF_BIT_US);
    digitalWrite(PIN_SCK, HIGH);
    delayMicroseconds(HALF_BIT_US);
    in = (in << 1) | (digitalRead(PIN_MISO) ? 1 : 0);
    digitalWrite(PIN_SCK, LOW);
  }
  return in;
}

static uint8_t spi_transaction(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  spi_byte(a);
  spi_byte(b);
  spi_byte(c);
  return spi_byte(d);
}

static void empty_reply() {
  if (getch() == CRC_EOP) {
    Serial.write(STK_INSYNC);
    Serial.write(STK_OK);
  } else {
    Serial.write(STK_NOSYNC);
  }
}

static void breply(uint8_t b) {
  if (getch() == CRC_EOP) {
    Serial.write(STK_INSYNC);
    Serial.write(b);
    Serial.write(STK_OK);
  } else {
    Serial.write(STK_NOSYNC);
  }
}

static void get_version(uint8_t c) {
  switch (c) {
    case 0x80: breply(2); break;    // hardware version
    case 0x81: breply(1); break;    // software major
    case 0x82: breply(18); break;   // software minor
    case 0x93: breply('S'); break;  // serial programmer
    default: breply(0);
  }
}

static void set_parameters() {
  pagesize = (buff[12] << 8) | buff[13];
  eepromsize = (buff[14] << 8) | buff[15];
  if (pagesize == 0 || pagesize > sizeof(buff)) pagesize = 256;
}

static void release_pins() {
  pinMode(PIN_SCK, INPUT);
  pinMode(PIN_MOSI, INPUT);
  pinMode(PIN_RESET, INPUT);   // board's own pull-up takes RESET high
  digitalWrite(PIN_LED, HIGH);
}

static void start_pmode() {
  // Datasheet sequence: SCK low, pulse RESET, then hold RESET low and send
  // Programming Enable. If the echo isn't 0x53, nudge SCK and retry.
  digitalWrite(PIN_SCK, LOW);
  digitalWrite(PIN_MOSI, LOW);
  digitalWrite(PIN_RESET, LOW);
  pinMode(PIN_SCK, OUTPUT);
  pinMode(PIN_MOSI, OUTPUT);
  // RESET is open-drain: we only ever pull it low (OUTPUT LOW) or let go
  // (INPUT) and leave the board's own pull-up to raise it, so the C3 never
  // drives 3.3 V against the board's 5 V pull-up.
  pinMode(PIN_RESET, OUTPUT);
  delay(20);
  pinMode(PIN_RESET, INPUT);
  delayMicroseconds(200);
  pinMode(PIN_RESET, OUTPUT);
  delay(50);
  for (int tries = 0; tries < 32; tries++) {
    spi_byte(0xAC);
    spi_byte(0x53);
    uint8_t echo = spi_byte(0x00);
    spi_byte(0x00);
    if (echo == 0x53) break;
    digitalWrite(PIN_SCK, HIGH);
    delayMicroseconds(HALF_BIT_US * 2);
    digitalWrite(PIN_SCK, LOW);
    delay(20);
  }
  digitalWrite(PIN_LED, LOW);
  pmode = true;
}

static void end_pmode() {
  release_pins();
  pmode = false;
}

static void universal() {
  fill(4);
  breply(spi_transaction(buff[0], buff[1], buff[2], buff[3]));
}

static uint32_t current_page() {
  return here & ~((uint32_t)(pagesize / 2) - 1);
}

static void commit(uint32_t addr) {
  spi_transaction(0x4C, (addr >> 8) & 0xFF, addr & 0xFF, 0);
  delay(30);
}

static uint8_t write_flash_pages(int length) {
  int x = 0;
  uint32_t page = current_page();
  while (x < length) {
    if (page != current_page()) {
      commit(page);
      page = current_page();
    }
    spi_transaction(0x40, (here >> 8) & 0xFF, here & 0xFF, buff[x++]);
    spi_transaction(0x48, (here >> 8) & 0xFF, here & 0xFF, buff[x++]);
    here++;
  }
  commit(page);
  return STK_OK;
}

static uint8_t write_eeprom(int length) {
  uint32_t start = here * 2;
  if (length > (int)eepromsize) return STK_FAILED;
  for (int x = 0; x < length; x++) {
    uint32_t addr = start + x;
    spi_transaction(0xC0, (addr >> 8) & 0xFF, addr & 0xFF, buff[x]);
    delay(10);
  }
  return STK_OK;
}

static void program_page() {
  int length = getch() << 8;
  length |= getch();
  uint8_t memtype = getch();
  if (length > (int)sizeof(buff)) {
    Serial.write(STK_FAILED);
    return;
  }
  fill(length);
  if (getch() != CRC_EOP) {
    Serial.write(STK_NOSYNC);
    return;
  }
  Serial.write(STK_INSYNC);
  if (memtype == 'F') Serial.write(write_flash_pages(length));
  else if (memtype == 'E') Serial.write(write_eeprom(length));
  else Serial.write(STK_FAILED);
}

static void read_page() {
  int length = getch() << 8;
  length |= getch();
  uint8_t memtype = getch();
  if (getch() != CRC_EOP) {
    Serial.write(STK_NOSYNC);
    return;
  }
  Serial.write(STK_INSYNC);
  if (memtype == 'F') {
    for (int x = 0; x < length; x += 2) {
      Serial.write(spi_transaction(0x20, (here >> 8) & 0xFF, here & 0xFF, 0));
      Serial.write(spi_transaction(0x28, (here >> 8) & 0xFF, here & 0xFF, 0));
      here++;
    }
  } else if (memtype == 'E') {
    uint32_t start = here * 2;
    for (int x = 0; x < length; x++) {
      uint32_t addr = start + x;
      Serial.write(spi_transaction(0xA0, (addr >> 8) & 0xFF, addr & 0xFF, 0xFF));
    }
  } else {
    Serial.write(STK_FAILED);
    return;
  }
  Serial.write(STK_OK);
}

static void read_signature() {
  if (getch() != CRC_EOP) {
    Serial.write(STK_NOSYNC);
    return;
  }
  Serial.write(STK_INSYNC);
  for (uint8_t i = 0; i < 3; i++) Serial.write(spi_transaction(0x30, 0x00, i, 0x00));
  Serial.write(STK_OK);
}

void setup() {
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_MISO, INPUT);
  release_pins();
  Serial.begin(115200);
}

void loop() {
  uint8_t ch = getch();
  switch (ch) {
    case '0': empty_reply(); break;                     // get sync
    case '1':                                           // sign on
      if (getch() == CRC_EOP) {
        Serial.write(STK_INSYNC);
        Serial.print("AVR ISP");
        Serial.write(STK_OK);
      } else {
        Serial.write(STK_NOSYNC);
      }
      break;
    case 'A': get_version(getch()); break;
    case 'B': fill(20); set_parameters(); empty_reply(); break;
    case 'E': fill(5); empty_reply(); break;
    case 'P': if (!pmode) start_pmode(); empty_reply(); break;
    case 'U': here = getch(); here |= getch() << 8; empty_reply(); break;
    case 0x60: getch(); getch(); empty_reply(); break;  // prog flash (unused)
    case 0x61: getch(); empty_reply(); break;           // prog data (unused)
    case 0x64: program_page(); break;
    case 0x74: read_page(); break;
    case 'V': universal(); break;
    case 'Q': end_pmode(); empty_reply(); break;
    case 0x75: read_signature(); break;
    case CRC_EOP: Serial.write(STK_NOSYNC); break;
    // --- Debug commands (not STK500), for checking the wiring by hand ---
    case '!': {  // hold RESET low for 2 s, then release
      Serial.printf("RESET low (MISO=%d)\n", digitalRead(PIN_MISO));
      digitalWrite(PIN_RESET, LOW);
      pinMode(PIN_RESET, OUTPUT);
      delay(2000);
      Serial.printf("still low (MISO=%d), releasing\n", digitalRead(PIN_MISO));
      pinMode(PIN_RESET, INPUT);
      delay(5);
      Serial.printf("released, RESET reads %d\n", digitalRead(PIN_RESET));
      break;
    }
    case '@': {  // hold RESET low until any further byte arrives
      digitalWrite(PIN_RESET, LOW);
      pinMode(PIN_RESET, OUTPUT);
      Serial.println("RESET held low until next byte");
      getch();
      pinMode(PIN_RESET, INPUT);
      Serial.println("RESET released");
      break;
    }
    case '?': {  // enter programming mode and report raw bytes
      digitalWrite(PIN_SCK, LOW);
      digitalWrite(PIN_MOSI, LOW);
      digitalWrite(PIN_RESET, LOW);
      pinMode(PIN_SCK, OUTPUT);
      pinMode(PIN_MOSI, OUTPUT);
      pinMode(PIN_RESET, OUTPUT);
      delay(50);
      for (int t = 0; t < 4; t++) {
        uint8_t r[4];
        r[0] = spi_byte(0xAC); r[1] = spi_byte(0x53); r[2] = spi_byte(0); r[3] = spi_byte(0);
        Serial.printf("prog-enable reply: %02X %02X %02X %02X (want xx xx 53 xx)\n", r[0], r[1], r[2], r[3]);
        if (r[2] == 0x53) break;
        digitalWrite(PIN_SCK, HIGH); delayMicroseconds(20); digitalWrite(PIN_SCK, LOW); delay(20);
      }
      Serial.printf("signature: %02X %02X %02X\n",
                    spi_transaction(0x30, 0, 0, 0), spi_transaction(0x30, 0, 1, 0), spi_transaction(0x30, 0, 2, 0));
      Serial.printf("MISO idle=%d\n", digitalRead(PIN_MISO));
      release_pins();
      break;
    }
    default:
      if (getch() == CRC_EOP) Serial.write(STK_UNKNOWN);
      else Serial.write(STK_NOSYNC);
  }
}
