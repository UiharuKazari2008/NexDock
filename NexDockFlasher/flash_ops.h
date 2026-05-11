#include <SPI.h>

const int PIN_SCK  = 2; 
const int PIN_MOSI = 3; 
const int PIN_MISO = 4; 
const int PIN_CS   = 5; 
const int PIN_WP   = 10;
const int PIN_HOLD = 11;

// Commands
#define CMD_WREN           0x06
#define CMD_VOLATILE_WREN  0x50
#define CMD_RDSR1          0x05
#define CMD_RDSR2          0x35
#define CMD_WRSR1          0x01 
#define CMD_READ           0x03
#define CMD_PAGE_PROG      0x02
#define CMD_SECTOR_ERASE   0x20
#define CMD_JEDEC_ID       0x9F
#define CMD_ALT_ID         0x90
#define CMD_ENABLE_RESET   0x66
#define CMD_RESET_DEVICE   0x99

void flash_hold_wp_disable() {
  pinMode(PIN_WP, OUTPUT);
  pinMode(PIN_HOLD, OUTPUT);
  digitalWrite(PIN_WP, HIGH);
  digitalWrite(PIN_HOLD, HIGH);
  delayMicroseconds(100);
}

void flash_init() {
  pinMode(PIN_CS, OUTPUT);
  digitalWrite(PIN_CS, HIGH);
  SPI.setRX(PIN_MISO);
  SPI.setTX(PIN_MOSI);
  SPI.setSCK(PIN_SCK);
  SPI.begin();
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
}

void software_reset() {
  // Step 1: Enable Reset
  digitalWrite(PIN_CS, LOW);
  SPI.transfer(CMD_ENABLE_RESET);
  digitalWrite(PIN_CS, HIGH);
  
  delayMicroseconds(1); // Short pause as per timing specs

  // Step 2: Reset Device
  digitalWrite(PIN_CS, LOW);
  SPI.transfer(CMD_RESET_DEVICE);
  digitalWrite(PIN_CS, HIGH);

  // Wait for tRST. The ZB25VQ16 requires time to initialize.
  // 30ms is a safe margin for most SPI flash resets.
  delay(30); 
  Serial.println("[ OK ] Software Reset Complete.");
}

uint8_t read_sr1() {
  digitalWrite(PIN_CS, LOW);
  SPI.transfer(CMD_RDSR1);
  uint8_t res = SPI.transfer(0x00);
  digitalWrite(PIN_CS, HIGH);
  return res;
}

uint8_t read_sr2() {
  digitalWrite(PIN_CS, LOW);
  SPI.transfer(CMD_RDSR2);
  uint8_t res = SPI.transfer(0x00);
  digitalWrite(PIN_CS, HIGH);
  return res;
}

void wait_ready() {
  while (read_sr1() & 0x01) delayMicroseconds(200);
}

bool write_enable() {
  digitalWrite(PIN_CS, LOW);
  SPI.transfer(CMD_WREN);
  digitalWrite(PIN_CS, HIGH);
  return (read_sr1() & 0x02);
}

void clear_all_protection() {
  if (!write_enable()) {
    Serial.println("Error: Could not enable write for status register.");
    return;
  }
  
  digitalWrite(PIN_CS, LOW);
  SPI.transfer(CMD_WRSR1); // 0x01
  SPI.transfer(0x00);      // Clear SR1: SRP0=0 and BP2-0=0 (Unprotected) [cite: 2311]
  SPI.transfer(0x00);      // Clear SR2: SRP1=0 and CMP=0 [cite: 2311]
  digitalWrite(PIN_CS, HIGH);
  wait_ready();
}

void restore_protection() {
  if (!write_enable()) {
    Serial.println("Error: Could not enable write to restore protection.");
    return;
  }

  digitalWrite(PIN_CS, LOW);
  SPI.transfer(CMD_WRSR1); // 0x01
  // SR1: SRP0=1 (bit 7), BP2-0=7 (bits 4-2) -> 10011100 (0x9C)
  SPI.transfer(0x9C);      
  SPI.transfer(0x00);      // SR2: Default state
  digitalWrite(PIN_CS, HIGH);
  wait_ready();
}

void read_id_standard(uint8_t* mid, uint8_t* t, uint8_t* c) {
  digitalWrite(PIN_CS, LOW);
  SPI.transfer(CMD_JEDEC_ID);
  *mid = SPI.transfer(0x00);
  *t   = SPI.transfer(0x00);
  *c   = SPI.transfer(0x00);
  digitalWrite(PIN_CS, HIGH);
}

void read_id_alt(uint8_t* mid, uint8_t* did) {
  digitalWrite(PIN_CS, LOW);
  SPI.transfer(CMD_ALT_ID);
  SPI.transfer(0x00); SPI.transfer(0x00); SPI.transfer(0x00);
  *mid = SPI.transfer(0x00);
  *did = SPI.transfer(0x00);
  digitalWrite(PIN_CS, HIGH);
}

void read_range(uint32_t addr, uint8_t* buf, uint32_t len) {
  digitalWrite(PIN_CS, LOW);
  SPI.transfer(CMD_READ);
  SPI.transfer((addr >> 16) & 0xFF);
  SPI.transfer((addr >> 8) & 0xFF);
  SPI.transfer(addr & 0xFF);
  for (uint32_t i = 0; i < len; i++) buf[i] = SPI.transfer(0x00);
  digitalWrite(PIN_CS, HIGH);
}

void erase_sector(uint32_t addr) {
  write_enable();
  digitalWrite(PIN_CS, LOW);
  SPI.transfer(CMD_SECTOR_ERASE);
  SPI.transfer((addr >> 16) & 0xFF);
  SPI.transfer((addr >> 8) & 0xFF);
  SPI.transfer(addr & 0xFF);
  digitalWrite(PIN_CS, HIGH);
  wait_ready();
}

void write_page(uint32_t addr, const uint8_t* buf, uint16_t len) {
  write_enable();
  digitalWrite(PIN_CS, LOW);
  SPI.transfer(CMD_PAGE_PROG);
  SPI.transfer((addr >> 16) & 0xFF);
  SPI.transfer((addr >> 8) & 0xFF);
  SPI.transfer(addr & 0xFF);
  for (uint16_t i = 0; i < len; i++) SPI.transfer(buf[i]);
  digitalWrite(PIN_CS, HIGH);
  wait_ready();
}

void print_hex_snapshot(uint32_t addr, uint8_t* buf, uint8_t len) {
  Serial.printf("0x%04X | ", addr);
  for (int i = 0; i < len; i++) Serial.printf("%02X ", buf[i]);
  Serial.println();
}

void dump_full_sector(uint32_t addr) {
  uint8_t line[16];
  Serial.printf("\n--- FULL SECTOR DUMP: 0x%04X ---\n", addr);
  Serial.println("Addr   | 00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F");
  Serial.println("-------|-----------------------------------------------");
  for (int i = 0; i < 4096; i += 16) {
    read_range(addr + i, line, 16);
    Serial.printf("0x%04X | ", addr + i);
    for (int j = 0; j < 16; j++) Serial.printf("%02X ", line[j]);
    Serial.println();
    if (i % 256 == 0) delay(10); 
  }
}