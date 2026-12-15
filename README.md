# ESP32 Master • No CRC • 115200 baud

**Physical board test** — Extract the ZIP and open [ESP32_SPI_MASTER.ino](Arduino/ESP32_SPI_MASTER/ESP32_SPI_MASTER.ino) with the entire `src` folder beside it. Use Arduino-ESP32 3.3.12 and the correct classic ESP32 board and port. See [wiring and upload steps](Arduino/ESP32_SPI_MASTER/README.md).

In [board_config.h](Arduino/ESP32_SPI_MASTER/src/board_config.h), select `OperatingMode::Simulation` for an ESP32 alone, `Diagnostic` (default) for a responding FPGA at address 0 channel 2, or `Capture` for all four slaves. Recompile after changing modes. Monitor at 115200 baud, 8N1.

## Slave framing without CRC16

The [virtual FPGA slave](Wokwi/UART_Capture_Test/fpgaslave.chip.c) and ESP32 use separate command and response CS windows at 1 MHz, mode 0, MSB first with a 50 µs wait. The [recorded transaction](Wokwi/Evidence/115200/read.csv) for address 0, channel 2 uses these bytes.

| Command | MOSI | MISO response |
|---|---|---|
| STATUS | `20` | `20 02 10` |
| READ | `24 02 10` | `20 02 10` followed by exactly 528 payload bytes |
| STATUS | `20` | `20 00 00` |

SPI READ and binary UART records contain a packed response byte, a two-byte big-endian length and the payload. There is no CRC trailer. ACK, address and length checks remain enabled. Confirm physical FPGA firmware matches this format before testing. The ESP32 sources and binaries match the tested 115200 build. This distribution excludes the GIGA reference and its CRC reliability tests, which remain on the original branches.

## Run the 115200 demonstrations

**All five demonstrations ran in Wokwi on 15 December 2026.** Two independent UART recordings yielded identical streams with 12 records, 2,222 payload bytes, 36 header bytes and zero mismatches across 16 channel files. [View waveforms, results and replay commands](Wokwi/Evidence/115200/README.md). Physical testing remains pending.

Use this branch’s images. Open the [classic ESP32 template](https://wokwi.com/projects/305457271083631168). For each row, paste the adjacent `diagram.json`. For 2–5 add a C custom chip named `fpgaslave` once and replace its two tabs with the adjacent `fpgaslave.chip.c` and `fpgaslave.chip.json`. Stop between runs. Focus the ESP32 editor, press **F1 → Upload Firmware and Start Simulation…** and select the file below. Keep the supplied offsets. Use 115200 baud, 8N1.

| Demo | File from repository root | Action and expected result |
|---|---|---|
| 1 · Standalone | `Wokwi/firmware-merged.bin` | Starts automatically. Watch cycle and transfer counters. |
| 2 · STATUS | `Wokwi/SPI_Diagnostic/firmware-diagnostic-app.bin` | Starts automatically. Check repeated 528-byte reports for FPGA 0, channel 2. |
| 3 · READ | `Wokwi/SPI_READ_Test/firmware-spi-read-app.bin` | Start fresh. Check up to three initial STATUS attempts, one 528-byte READ, zero mismatches and zero remaining. Stop to save `obc-spi-status.vcd` if it fails. |
| 4 · Arbitration | `Wokwi/Four_Slave_Test/firmware-four-slave-app.bin` | Starts automatically. Expect 64 polls, 12 READs, 2,222 bytes and all channels empty. |
| 5 · Capture | `Wokwi/UART_Capture_Test/firmware-uart-capture-app.bin` | Wait for the prompt, type `OBC START 1` and press Enter once (LF). After `OBC CAPTURE 1`, allow at least one simulated second, then stop and save the UART VCD. |

Run these commands from the checkout for demo 5. Select the **new** download if the browser adds a suffix. Expect 12 records, 2,258 binary bytes, 16 channel files and zero mismatches.

```sh
pkg=Wokwi/UART_Capture_Test
mkdir -p .build
run=$(mktemp -d .build/uart115200.XXXXXX)
python3 "$pkg/decode_uart_vcd.py" "$HOME/Downloads/obc-uart-capture.vcd" "$run/capture.bin" &&
python3 "$pkg/verify_capture.py" "$run/capture.bin" "$run/receiver"
```

UART0 at 115200 8N1 carries at most 11,520 wire bytes/s including headers. A full 65,538-byte FIFO takes about 5.69 seconds at line rate. The space wait scales from 1.2 to 9.6 seconds to preserve the original margin. A slower worker can still time out. Sustained 16,000 B/s exceeds the UART ceiling.

## Historical Wokwi results on main (921600 baud)

| Package | Browser result |
|---|---|
| [Standalone ESP32](Wokwi/README.md) | The software simulation ran. The reported cycle had 9 successful transfers, 0 failures and 1,792 received bytes. The reported cumulative collection was 58,055 bytes. |
| [Single-slave STATUS](Wokwi/SPI_Diagnostic/README.md) | Slave 0, channel 2 reported 528 bytes. |
| [Single-slave READ](Wokwi/SPI_READ_Test/README.md) | All 528 bytes matched, with zero bytes left on the FPGA. |
| [Four-slave arbitration](Wokwi/Four_Slave_Test/README.md) | **64 successful STATUS polls, 12 complete READ transactions, 2,222 payload bytes, 16 empty channels.** |
| [Binary UART capture](Wokwi/UART_Capture_Test/README.md) | **12 records, 2,222 payload bytes, 36 header bytes, 2,258 binary UART bytes, 16 channel files, zero payload mismatches.** |

The [evidence folder](Wokwi/Evidence/README.md) contains the successful browser traces and UART replay verification. **Continuous traffic remains unresolved.** The attempted browser run did not establish an 8,000-byte capture. The unfinished experiment and its failed recordings are excluded from this handover.

### Continuous traffic investigation

The Stage 6 run reported 8,000 bytes generated, zero bytes read, and 8,000 bytes remaining. The latest model diagnostics reported zero STATUS requests before and after the trigger, zero READ requests and zero completed CS windows for FPGA addresses 2 and 3. Those counters describe what the model observed. They do not establish whether the ESP32 pins asserted CS in that run.

The original Stage 5 and Stage 6 diagrams use the same four chip instances, address attributes and SPI nets, including GPIO27 to FPGA 2 CS and GPIO32 to FPGA 3 CS. Stage 6 adds the shared START trigger and timer/counter setup to the chip; SPI mode, pin initialization and CS watch registration use the same pin names and API. Those original Capture firmware images were byte-for-byte identical. The saved Stage 6 UART traces do not establish both the capture handshake and later traffic trigger in one recording, and they lack CS2/CS3 traces that could distinguish missing pin transitions from missed callbacks or a browser project mismatch. The cause is unresolved and no firmware or scheduler change was made.

The SPI browser verification used **1 MHz, mode 0, MSB first**, with the configured **50 µs response delay**. **20 MHz SPI and 90% effective utilization are original design targets.** Neither was measured on ESP32 hardware. The Wokwi results do not establish physical timing, sustained throughput, or memory margins.

## Physical wiring

Use a classic ESP32 development board with a USB-to-UART bridge. Confirm the board schematic, FPGA connector, and I/O voltage before wiring. The ESP32 pins below are configurable in `Arduino/ESP32_SPI_MASTER/src/board_config.h`. [Espressif DevKitC V4 header reference](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html)

| ESP32 pin | FPGA connection |
|---|---|
| GND | Common ground |
| GPIO18 | Shared SCLK |
| GPIO23 | Shared MOSI, ESP32 to FPGA |
| GPIO19 | Shared MISO, FPGA to ESP32 |
| GPIO25 | Active-low CS for FPGA address 0 |
| GPIO26 | Active-low CS for FPGA address 1 |
| GPIO27 | Active-low CS for FPGA address 2 |
| GPIO32 | Active-low CS for FPGA address 3 |

Wire with power off. Power each board through its supported supply, verify 3.3 V logic compatibility or use appropriate level translation, and confirm each FPGA releases MISO when deselected before sharing the line. Keep UART0 GPIO1/GPIO3 available for the USB bridge.

## Build and upload with Arduino IDE

1. Install Arduino IDE and select **esp32 by Espressif Systems, version 3.3.12** in Boards Manager. If needed, add `https://espressif.github.io/arduino-esp32/package_esp32_index.json` to **Additional Boards Manager URLs** in Settings. The firmware uses the Arduino-ESP32 core and no extra Arduino libraries.
2. Open `Arduino/ESP32_SPI_MASTER/ESP32_SPI_MASTER.ino`. In **Tools → Board**, select the actual classic ESP32 board, or the generic **ESP32 Dev Module** if its settings match the board. Select the USB bridge under **Tools → Port**.
3. For the first bench run, keep `OperatingMode::Diagnostic` in `src/board_config.h` and connect only the selected FPGA. The default is address 0, channel 2. Click **Verify**, then **Upload** when authorized. Use the board’s BOOT/EN procedure if auto-reset fails. Check occupancy in Serial Monitor at **115200 baud**.
4. For four-slave capture, close Serial Monitor, wire all four FPGA links, select `OperatingMode::Capture` in a local build copy, and verify and upload that build. Keep SPI at 1 MHz and the response wait at 50 µs for bring-up. The committed configuration remains in Diagnostic mode.

## Python receiver and hardware acceptance

The live receiver requires Python 3 and **pyserial 3.5**. From the repository root on macOS or Linux, substitute the actual USB serial device:

```sh
python3 -m venv .build/receiver-venv
.build/receiver-venv/bin/python -m pip install pyserial==3.5
.build/receiver-venv/bin/python OBC_HOST_PC/serial_receiver.py \
  --port /dev/cu.YOUR_BRIDGE --baud 115200 --idle-timeout 20 \
  --output OBC_HOST_PC/captures
```

On Windows, use the environment’s `Scripts/python.exe` and the actual `COM` port. Keep Serial Monitor closed during capture so the receiver can own the port. The receiver sends `OBC START 1` plus LF and waits for the capture marker, then saves 16 channel files and a CSV. Begin injecting known FPGA data after opening the receiver. After stopping the source, let all expected bytes drain before ending the session. Reset before starting a new session if the bridge did not reset the ESP32.

For bench acceptance, confirm that only the addressed CS is low, that each request and response has a separate CS window, and that CS remains asserted through each READ header and complete payload. Test a 128-byte channel for immediate flushing and a stable 127-byte residual for flushing on the third observation. Compare output files byte-for-byte against the source. Record runtime heap and sustained throughput on the actual hardware before increasing SPI speed. [Detailed hardware handover](Arduino/ESP32_SPI_MASTER/README.md)
