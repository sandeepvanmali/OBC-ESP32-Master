# Classic ESP32 OBC mirror handover

Use a classic ESP32 development board with an onboard USB-to-UART bridge, such as an ESP32-DevKitC V4 with a WROOM module. The firmware builds with Arduino-ESP32 3.3.12 and uses UART0 at 921600 baud, 8N1. It requires no PSRAM. The repository ships in `Diagnostic` mode for the one-FPGA check. Switch to `Capture` for the normal four-slave scheduler.

## 1. Verify the board and wire it

Cross-check the ESP32 board marking and schematic, the FPGA connector and I/O bank voltage, and the programmed FPGA slave addresses. The table is a **provisional GPIO map** verified against the DevKitC V4 header layout. The guide’s board and FPGA connector still need verification. Edit `src/board_config.h` if the board exposes or reserves different pins. [Espressif DevKitC V4 header reference](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html)

| ESP32 header label | Signal | FPGA connection |
|---|---|---|
| GND | Common ground | FPGA GND |
| IO18 | SCLK, ESP32 output | SPI SCLK input on each connected FPGA |
| IO23 | MOSI, ESP32 output | SPI MOSI input on each connected FPGA |
| IO19 | MISO, ESP32 input | SPI MISO output from the selected FPGA |
| IO25 | CS for address 0, active low | FPGA address 0 CS input |
| IO26 | CS for address 1, active low | FPGA address 1 CS input |
| IO27 | CS for address 2, active low | FPGA address 2 CS input |
| IO32 | CS for address 3, active low | FPGA address 3 CS input |

Wire with power off. Power the ESP32 through its USB bridge and power the FPGA through its board’s supported supply. Connect the grounds and use compatible 3.3 V logic or the level translation required by the FPGA board. For the one-FPGA demo, connect only its CS. Before tying four MISO outputs together, confirm each FPGA releases MISO when its CS is high. Keep SPI leads short and keep GPIO1/GPIO3 available for UART0.

## 2. Build and program

Run from the repository root. If the ESP32 core is missing, install the verified version using Espressif’s board index:

```sh
ESP32_INDEX=https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index --additional-urls "$ESP32_INDEX"
arduino-cli core install esp32:esp32@3.3.12 --additional-urls "$ESP32_INDEX"
```

Then identify the bridge. Use the confirmed FQBN and flash settings if the guide’s board differs from the generic classic ESP32 target.

```sh
arduino-cli core list
arduino-cli board list
FQBN=esp32:esp32:esp32
PORT=/dev/cu.YOUR_BRIDGE
```

For each phase below, edit `OPERATING_MODE` as specified, compile again, and upload that build after authorization. Close the receiver and any monitor before uploading. Substitute the actual bridge device, such as a macOS `/dev/cu.*`, Linux `/dev/ttyUSB*`, or Windows COM port. If auto-reset fails, use the board’s documented BOOT/EN procedure.

```sh
arduino-cli compile --fqbn "$FQBN" \
  --build-path "$PWD/.build/esp32" Arduino/ESP32_SPI_MASTER
arduino-cli upload --fqbn "$FQBN" --port "$PORT" \
  --input-dir "$PWD/.build/esp32" Arduino/ESP32_SPI_MASTER
```

## 3. Demonstrate one FPGA

1. Keep `OPERATING_MODE` set to `Diagnostic`, `SPI_CLOCK_HZ` at 1 MHz and `RESPONSE_WAIT_US` at 50 µs. Set `DIAGNOSTIC_SLAVE` to the FPGA’s programmed address and `DIAGNOSTIC_CHANNEL` to an active channel. Defaults are address 0 and channel 2, both zero-based. Compile and program with the commands above.
2. Open the monitor and use the bench source to vary the amount of data queued on that FPGA channel.

   ```sh
   arduino-cli monitor --port "$PORT" --config baudrate=921600
   ```

3. Verify that the displayed occupancy matches the data queued on the FPGA. On a logic analyzer, expect only the selected CS to assert, SPI mode 0, MSB first, and a one-byte STATUS request followed by a separate CS assertion for the three-byte response after the response wait. This diagnostic polls STATUS once per second. It does not consume the FPGA payload. A repeated `STATUS failed` calls for checking FPGA address, channel, ground, pin order and MISO before proceeding.
4. Close the monitor and stop the data source before rewiring.

## 4. Demonstrate four-slave capture

1. With power off, wire all four independently addressed FPGA slaves using the table. Give the FPGA FIFOs a known starting state using the bench setup. Set `OPERATING_MODE` to `Capture`, leave SPI at 1 MHz and the response delay at 50 µs, then compile and program again. Before opening the receiver, a monitor can show heap statistics and `Waiting for OBC START 1`. Close it afterward.
2. Start the receiver before starting the FPGA data source. The example idle timeout allows 20 seconds to begin generating data.

   ```sh
   python3 -m venv .build/receiver-venv
   .build/receiver-venv/bin/python -m pip install --no-cache-dir pyserial==3.5
   .build/receiver-venv/bin/python OBC_HOST_PC/serial_receiver.py \
     --port "$PORT" --baud 921600 --idle-timeout 20 --output OBC_HOST_PC/captures
   ```

3. Inject known, distinct payload bytes on the four FPGA addresses. Keep the initial aggregate data rate well below the UART line ceiling of 92,160 wire bytes/s. On a cleared channel, send 128 bytes and verify a READ on the first qualifying poll. On another cleared channel, send 127 bytes and leave its occupancy unchanged. Verify on the trace that the master reads it on the third consecutive equal valid poll. Check that READ has separate request and response CS assertions, with CS held throughout the response header and complete payload and zero MOSI bytes during readback.
4. Stop generating data and allow the remaining records to drain. Let the receiver’s idle timeout finish the session or use Ctrl+C after the expected records arrive. Compare the generated files with the known source payloads byte for byte. The receiver writes sixteen `S1_CH1.bin` through `S4_CH4.bin` files and `transfer_log.csv`. File names and CSV addresses are one-based. Check the CSV for expected packed headers, per-channel offsets and lengths.
5. Reset the ESP32 before a new session after disconnect, a partial record, or a stopped capture. If the start marker times out, verify Capture mode, bridge baud, and startup logs, then reset and retry. A capture already armed before a reset or disconnect cannot resume from an arbitrary offset. Qualify higher SPI clocks separately after the 1 MHz demonstration passes. The 20 MHz target requires measurement.

The receiver clears startup output, sends the start command and waits for the session marker before parsing binary records. Firmware application logs are muted after this marker. The receiver sends a best-effort stop byte on exit. UART acceptance covers bytes queued locally. A cable disconnect or stalled host can lose records, and the unchanged format has no integrity field or mid-stream resynchronization marker.

## Memory and desktop checks

The firmware allocates a 65,538-byte FIFO and 65,535-byte capture scratch in internal byte-addressable RAM. Both must succeed before capture can arm. The UART worker requests a 4,096-byte stack, and the tested Arduino core configures an 8,192-byte loop task stack. SPI staging uses 128 static bytes, and the UART worker stages 256 static bytes. Before issuing a READ, the producer checks that the FIFO can hold its entire payload and three-byte header. The worker holds each record in the FIFO through partial or zero-byte writes until the local UART has accepted the whole record. A queue-space timeout or transport error stops capture.

Startup reports free, largest contiguous, and minimum free internal heap before and after capture setup. An allocation or worker creation failure leaves capture unarmed and reports the failing step. Reset after correcting the issue. The firmware adds one FreeRTOS tick between capture cycles and waits up to 1,200 ms for FIFO space at the default baud. If you lower the baud substantially, revisit this wait. Runtime memory and transport margins need physical verification.

Run `bash OBC_PC_TEST/run_esp32_regressions.sh` from the repository root. The suite verifies the baseline and migrated FSM and scheduler, complete payloads and residual flushing, ring wraparound, UART write offsets, error retention, and receiver fragmentation and truncation handling.
