#include "flash_ops.h"
#include "patch_data.h"

uint8_t sectorBuffer[4096];
const uint32_t TARGET_SECTOR = 0x3000;

void decode_protection(uint8_t s1, uint8_t s2) {
  Serial.println("\n--- Lock Status Decoder ---");
  Serial.println("Reg | Bit | Name | State | Description");
  Serial.println("----|-----|------|-------|------------");
  Serial.printf("SR1 |  7  | SRP0 |   %d   | %s\n", (s1>>7)&1, (s1>>7)&1 ? "LOCKED" : "Unlocked");
  Serial.printf("SR1 | 4-2 | BP2-0|  %01X   | %s\n", (s1>>2)&7, (s1>>2)&7 ? "PROTECTED" : "Writable");
  Serial.printf("SR1 |  1  | WEL  |   %d   | %s\n", (s1>>1)&1, (s1>>1)&1 ? "Write Enabled" : "Write Prohibited");
  Serial.printf("SR2 |  6  | CMP  |   %d   | %s\n", (s2>>6)&1, (s2>>6)&1 ? "Complement On" : "Normal");
  Serial.printf("SR2 |  0  | SRP1 |   %d   | %s\n", (s2>>0)&1, (s2>>0)&1 ? "Soft Lock" : "Unlocked");
  Serial.println("------------------------------------");
}

bool userConfirm(String message) {
  Serial.print(message);
  Serial.println(" (Type 'YES')");
  while (true) {
    if (Serial.available() > 0) {
      String input = Serial.readStringUntil('\n');
      input.trim();
      return (input == "YES");
    }
  }
}

void setup() {
  flash_hold_wp_disable();
  Serial.begin(115200);
  while (!Serial) { delay(10); }  // Wait for monitor
  
  flash_init();

  Serial.println("\n==========================================");
  Serial.println("      NEXDOCK SCALER PATCHER v1.2         ");
  Serial.println("==========================================\n");

  uint8_t mid, t, c;
  read_id_standard(&mid, &t, &c);
  Serial.printf("[ OK ] Chip Detected. Manufacturer: 0x%02X\n", mid);

  decode_protection(read_sr1(), read_sr2());

  Serial.println("\n--- PRE-PATCH SNAPSHOT (Sector 0x3000) ---");
  uint8_t preSnap[16];
  read_range(TARGET_SECTOR, preSnap, 16);
  print_hex_snapshot(TARGET_SECTOR, preSnap, 16);

  if (userConfirm("\nUnlock and update Scaler?")) {
    
    Serial.println("\n[1/5] Clearing Protection Registers...");
    clear_all_protection();
    
    Serial.println("[2/5] Backing up Sector 3...");
    read_range(TARGET_SECTOR, sectorBuffer, 4096);
    
    Serial.println("[3/5] Applying Hex Patch to Buffer...");
    memcpy(&sectorBuffer[0x13], NEW_PAYLOAD, sizeof(NEW_PAYLOAD));

    Serial.println("[4/5] Erasing Flash Sector...");
    erase_sector(TARGET_SECTOR);
    
    Serial.println("[5/5] Programming 16 Pages...");
    for (int i = 0; i < 16; i++) {
      write_page(TARGET_SECTOR + (i * 256), &sectorBuffer[i * 256], 256);
      Serial.print(".");
    }

    Serial.println("\n\n--- PERFORMING FULL SECTOR VERIFICATION ---");
    int mismatches = 0;
    for (int i = 0; i < 4096; i++) {
      uint8_t val;
      read_range(TARGET_SECTOR + i, &val, 1);
      if (val != sectorBuffer[i]) mismatches++;
    }

    if (mismatches == 0) {
      Serial.println("\n[ SUCCESS ] FULL 4KB SECTOR VERIFIED.");
    } else {
      Serial.printf("\n[ FAILED ] %d byte mismatches found.\n", mismatches);
    }

    Serial.println("\n[6/7] Re-enabling Protection Registers...");
    restore_protection(); 
    
    Serial.println("[7/7] Performing Software Reset...");
    software_reset();

    // Verify the data AFTER the reset to ensure persistence
    Serial.println("\n--- FINAL POST-RESET VERIFICATION ---");
    mismatches = 0;
    for (int i = 0; i < 4096; i++) {
      uint8_t val;
      read_range(TARGET_SECTOR + i, &val, 1);
      if (val != sectorBuffer[i]) {
        mismatches++;
      }
    }

    if (mismatches == 0) {
      Serial.println("\n[ SUCCESS ] Data verified and persistent after reset.");
    } else {
      Serial.printf("\n[ FAILED ] %d mismatches found after reset.\n", mismatches);
      Serial.println("Check if non-volatile bits were correctly updated.");
    }

    // Final check of the protection state
    decode_protection(read_sr1(), read_sr2());

    // Final Snapshot of the actual patch area
    Serial.println("\n--- PATCH PREVIEW (0x3010) ---");
    uint8_t postSnap[16];
    read_range(TARGET_SECTOR + 0x10, postSnap, 16);
    print_hex_snapshot(TARGET_SECTOR + 0x10, postSnap, 16);

    if (userConfirm("\nDump entire 4KB sector for verification?")) {
      dump_full_sector(TARGET_SECTOR);
    }
  }
}

void loop() {}