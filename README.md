# NexDock Hardware — Scaler SPI flash tools

This repository contains an Arduino-based flasher for the **NexDock 14** (and related docks that use the same RealTek scaler setup): an external **Raspberry Pi Pico** (RP2040) drives the scaler’s **SPI NOR flash**, reads a sector that holds **EDID-related data**, and writes a patched copy. The sketch runs on the Pico only; the dock’s flash is updated in-circuit or on the bench, depending on how you wire it.

---

## Background

The **NexDock 14** uses a **RealTek** display scaler (e.g. **RTD2555T** family). Part of the configuration the host sees—including timing that affects how the panel is driven—comes from data stored in that scaler’s **SPI flash** (not from a separate EEPROM only). The stock configuration effectively advertises **1920×1200 progressive at 60 Hz**. In practice, at **1200 lines** the **RTD2555T cannot sustain a clean 60 Hz** within the **maximum pixel clock** it can push, which shows up as **reduced visual clarity** (softness, filtering, or scaler stress) rather than as a simple “unsupported mode” failure.

This project patches the stored data so the preferred detailed timing is **1920×1200 @ 50 Hz** instead of **60 Hz**. **50 Hz** keeps the **pixel clock** inside a range the IC can handle **without** those clarity issues, while **50 vs 60 Hz** is usually **not very noticeable** for general productivity and media on a laptop-dock use case—especially compared with the quality gain from staying within what the scaler can do well.

**Important:** Only use this on hardware and flash dumps that match your revision. Wrong images or wrong sectors can brick or misconfigure the dock.

---

## Repository layout

| Path | Description |
|------|-------------|
| **`NexDockFlasher/`** | Arduino sketch (`NexDockFlasher.ino`) plus headers. **`flash_ops.h`** — SPI pin map, flash commands, erase/program/read helpers. **`patch_data.h`** — binary payload written into the sector buffer (EDID-style block) and optional verify constants for future use. |
| **`NexDock 2514 Scaler Flash (Early Board - Serial Num 30)/`** | Reference notes from a known-good dump: chip ID (`original_flash.info.txt` reports **ZB25VQ16**, JEDEC manufacturer **0x5E**), status registers, and capture metadata. |

The flasher targets **sector base address `0x3000`** (4096 bytes). It backs up that sector, merges `NEW_PAYLOAD` at offset **`0x13`** within the sector, erases the sector, programs 16 × 256-byte pages, verifies, restores flash protection bits, and issues a software reset on the flash.

---

## Prerequisites

- **Raspberry Pi Pico** (or compatible RP2040 board with the same GPIO wiring).
- **Arduino IDE 2.x** (or **arduino-cli**) with the **Raspberry Pi Pico / RP2040** board package — the common choice is **Earle Philhower’s “arduino-pico”** core, which provides `Serial`, `SPI` remapping (`SPI.setRX` / `setTX` / `setSCK`), and `Serial.printf` as used in this project.
- USB cable for the Pico.
- Wiring to the scaler’s **3.3 V** SPI flash (see below). Use short wires and a **common ground** between Pico and the flash / dock electronics.

---

## Load and build the Arduino project

1. **Open the sketch**  
   In Arduino IDE: *File → Open* and select `NexDockFlasher/NexDockFlasher.ino`. The IDE will treat `NexDockFlasher` as a sketch folder and pick up `flash_ops.h` and `patch_data.h` automatically.

2. **Select the board**  
   *Tools → Board* → choose **Raspberry Pi Pico** (or your exact RP2040 board) from the Pico package you installed.

3. **USB stack**  
   If your core offers a *USB stack* option, use the default that matches how you use Serial over USB (usually **USB CDC** for a normal USB upload + Serial Monitor).

4. **Compile**  
   *Sketch → Verify/Compile* and fix any missing board package / wrong board errors.

5. **Upload**  
   Put the Pico in **BOOTSEL** mode (hold **BOOTSEL**, plug in USB, release), or use **Upload** if the core supports auto-reset. The IDE flashes a UF2/firmware image to the Pico.

6. **Serial Monitor**  
   Open the Serial Monitor at **115200 baud**. The sketch waits for USB Serial in `setup()` (`while (!Serial)`), so the monitor must be connected before the main flow runs reliably on some setups.

---

## Pins: Pico ↔ SPI flash

Pin numbers in the code are **RP2040 GPIO numbers** (Arduino-Pico “digital” pins match these on a stock Pico).

Defined in `flash_ops.h`:

| Signal | Pico GPIO | Typical flash pin name (8-pin SOIC) |
|--------|-----------|-------------------------------------|
| **SCK** | **2** | CLK / SCK |
| **MOSI** (controller out) | **3** | SI / DI / IO0 |
| **MISO** (controller in) | **4** | SO / DO / IO1 |
| **CS#** | **5** | CS# |
| **WP#** | **10** | WP# (pulled high in firmware to allow writes) |
| **HOLD# / RESET#** | **11** | HOLD# (pulled high so the device is not held) |

Also connect:

- **GND** — Pico GND ↔ flash GND (and consistent return with the dock if the flash is in-circuit).
- **VCC** — Flash must be **3.3 V** only. Do **not** power the whole dock from the Pico unless you understand the current and isolation; often the flash is accessed **with the dock powered** and the Pico only provides SPI + ground reference — follow safe practice for your revision.

Optional quick reference for a **Raspberry Pi Pico** (USB at top): GPIO2 = physical pin **4**, GP3 = **5**, GP4 = **6**, GP5 = **7**, GP10 = **14**, GP11 = **15** (see the official Pico pinout for orientation).

---

## How to flash the SPI flash using the Pico

1. **Hardware**  
   Wire the table above. Ensure **WP#** and **HOLD#** can be driven or pulled as the sketch expects (outputs driven high during init). The MCU must be able to take **CS#** low and clock SPI **mode 0** at **1 MHz** (see `SPI.beginTransaction` in `flash_ops.h`).

2. **Isolation / risk**  
   In-circuit programming can fail or be risky if other devices drive the same SPI bus while the Pico is active. Prefer holding the scaler in reset or otherwise isolating the bus **only if** you know your board’s design; otherwise use minimal wire length and try with dock powered per community practice for your model.

3. **Firmware**  
   Build and upload `NexDockFlasher` to the Pico.

4. **Serial session**  
   Open Serial Monitor at **115200**. You should see the banner, chip ID line, protection decode, and a **16-byte snapshot** at sector `0x3000`.

5. **Confirm**  
   When prompted **`Unlock and update Scaler?`**, type exactly **`YES`** then Enter to run erase/program/verify/restore protection/reset.

6. **Optional dump**  
   If prompted **`Dump entire 4KB sector for verification?`**, type **`YES`** again for a full hex dump (large output).

If you do not confirm the first prompt, the sketch will not modify the flash (it only reads and prints until you accept).

---

## Sample serial output (flasher)

Values such as JEDEC bytes and SR1/SR2 depend on your chip and lock state; format below matches the firmware strings in `NexDockFlasher.ino` / `flash_ops.h`.

```text

==========================================
      NEXDOCK SCALER PATCHER v1.2         
==========================================

[ OK ] Chip Detected. Manufacturer: 0x5E

--- Lock Status Decoder ---
Reg | Bit | Name | State | Description
----|-----|------|-------|------------
SR1 |  7  | SRP0 |   0   | Unlocked
SR1 | 4-2 | BP2-0|  0   | Writable
SR1 |  1  | WEL  |   0   | Write Prohibited
SR2 |  6  | CMP  |   0   | Normal
SR2 |  0  | SRP1 |   0   | Unlocked
------------------------------------

--- PRE-PATCH SNAPSHOT (Sector 0x3000) ---
0x3000 | AA BB CC DD EE FF 00 11 22 33 44 55 66 77 88 99 

Unlock and update Scaler? (Type 'YES')
```

After you type `YES`, a successful run looks like:

```text

[1/5] Clearing Protection Registers...
[2/5] Backing up Sector 3...
[3/5] Applying Hex Patch to Buffer...
[4/5] Erasing Flash Sector...
[5/5] Programming 16 Pages...
................ 

--- PERFORMING FULL SECTOR VERIFICATION ---

[ SUCCESS ] FULL 4KB SECTOR VERIFIED.

[6/7] Re-enabling Protection Registers...
[7/7] Performing Software Reset...
[ OK ] Software Reset Complete.

--- FINAL POST-RESET VERIFICATION ---

[ SUCCESS ] Data verified and persistent after reset.

--- Lock Status Decoder ---
(... table repeated with updated SR1/SR2 bits ...)

--- PATCH PREVIEW (0x3010) ---
0x3010 | 00 FF FF FF FF FF FF 00 38 B8 14 25 07 06 25 

Dump entire 4KB sector for verification? (Type 'YES')
```

If verification fails, the sketch prints **`[ FAILED ]`** with a mismatch count. After a full sector dump request, you will see a grid starting with **`--- FULL SECTOR DUMP: 0x3000 ---`**, address lines, and 16 bytes per row.

---

## Disclaimer

Rewriting scaler flash can **brick** or misconfigure a dock if the image, sector address, or hardware revision does not match. Keep backups and only proceed if you accept the risk.
