# ESP32 Master • No CRC • 115200 baud

**Physical board test** — Extract the ZIP and open [ESP32_SPI_MASTER.ino](Arduino/ESP32_SPI_MASTER/ESP32_SPI_MASTER.ino) with the entire `src` folder beside it. Use Arduino-ESP32 3.3.12 and the correct classic ESP32 board and port. See [wiring and upload steps](Arduino/ESP32_SPI_MASTER/README.md).

In [board_config.h](Arduino/ESP32_SPI_MASTER/src/board_config.h), select `OperatingMode::Simulation` for an ESP32 alone, `Diagnostic` (default) for a responding FPGA at address 0 channel 2, or `Capture` for all four slaves. Recompile after changing modes. Monitor at 115200 baud, 8N1.

## Slave framing without CRC16

The FPGA slave and ESP32 use separate command and response CS windows at 1 MHz, mode 0, MSB first with a 50 µs wait. For example, if address 0, channel 2 has 528 bytes queued, expect these transactions.

| Command | MOSI | MISO response |
|---|---|---|
| STATUS | `20` | `20 02 10` |
| READ | `24 02 10` | `20 02 10` followed by exactly 528 payload bytes |
| STATUS | `20` | `20 00 00` |

SPI READ and binary UART records contain a packed response byte, a two-byte big-endian length and the payload. There is no CRC trailer. ACK, address and length checks remain enabled. Confirm physical FPGA firmware matches this format before testing. This distribution excludes the GIGA reference and its CRC reliability tests, which remain on the original branches.

UART0 at 115200 8N1 carries at most 11,520 wire bytes/s including headers. A full 65,538-byte FIFO takes about 5.69 seconds at line rate. The space wait scales from 1.2 to 9.6 seconds to preserve the original margin. A slower worker can still time out. Sustained 16,000 B/s exceeds the UART ceiling.

SPI is configured for 1 MHz, mode 0, MSB first with a 50 µs response delay. The original 20 MHz and 90% utilization targets remain unverified on ESP32 hardware.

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
