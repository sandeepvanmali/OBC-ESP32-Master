# Single-slave SPI READ test

This one-shot diagnostic uses the same diagram and `fpgaslave` chip as the working STATUS project. The test sketch calls the original `spiReadStatus()` and `spiReadPayload()` functions through the unchanged ESP32 bus driver from `d57b066`. Its build uses Arduino-ESP32 3.3.12 for `esp32:esp32:esp32`, with 1 MHz SPI, mode 0, MSB first, and a configured 50 µs response wait.

## Run in the existing Wokwi project

1. Stop the working single-slave STATUS simulation. Keep the existing `fpgaslave` files and diagram. Copies are provided here if you need to restore them.
2. In the ESP32 editor press **F1 → Upload Firmware and Start Simulation…** and select **`firmware-spi-read-app.bin`** from this directory. It is an application-only file. Keep the existing diagram’s automatic firmware offset selection. Start a fresh simulation so the chip initializes channel 2 to 528 bytes.
3. Read the Serial Monitor. The test runs once at boot and stops issuing SPI transactions after its summary. Restart the simulation to repeat the test with a fresh virtual FPGA. No capture-start handshake is needed.
4. Stop the simulation to download the analyzer VCD. The analyzer filename remains `obc-spi-status.vcd` because the tested diagram is copied byte-for-byte.

## Expected bus trace

Each row is one CS-low window. The command and response have separate CS assertions, with the response wait between them. The complete READ header and all 528 payload bytes share a single CS assertion.

| Transaction | MOSI | MISO |
|---|---|---|
| Initial STATUS command | `20` | `00` |
| Initial STATUS response | `00 00 00` | `20 02 10` |
| READ command | `24 02 10` | `00 00 00` |
| READ response | 531 zero bytes | `20 02 10 22 23 20 21 26 27 24 25 …` |
| Final STATUS command | `20` | `00` |
| Final STATUS response | `00 00 00` | `20 00 00` |

The READ frame is a three-byte header followed by 528 payload bytes. Every payload byte is compared with the virtual FPGA generator at its zero-based read position. The final STATUS verifies the FPGA consumed the entire response.

## Expected serial output

```text
SPI READ test: FPGA 0, channel 2
Initial STATUS attempt 1/3: OK
STATUS before READ: 528 bytes
READ: 528 bytes received
Payload mismatches: 0
STATUS after READ: 0 bytes
PASS: all 528 payload bytes verified, remaining occupancy 0
```

## Startup diagnosis

Only a failed initial STATUS transaction is retried, up to three attempts total. Each failed attempt prints `Initial STATUS attempt N/3: failed` and adds a command/response pair if both windows were clocked. A valid but unexpected occupancy fails immediately. The destructive READ and final STATUS run at most once.

The older four-slave trace shows first replies `0C 00 00`, `6C 00 00`, `8C 00 00` and `EC 00 00` (invalid ACK), followed by successful retries. The single-slave failure message alone cannot identify its cause. To investigate, compare the first MOSI `20` and next MISO `20 02 10` on SCLK rising edges under CS0 with any retries. Save the trace and serial log. The [115200 Wokwi run](../Evidence/115200/read.csv) succeeded on the first STATUS attempt. It verified 528 bytes and zero remaining. This run did not exercise the retry path.

## Rebuild from the repository root

Use an Arduino CLI installation with the ESP32 3.3.12 core. The temporary sketch below uses the current branch sources so the production sketch stays untouched. Upload the application output `SPI_READ_Test.ino.bin`.

```sh
stage="$PWD/.build/spi-read-rebuild"
sketch="$stage/SPI_READ_Test"
mkdir -p "$sketch/src"
cp Wokwi/SPI_READ_Test/SPI_READ_Test.ino "$sketch/"
cp -R Arduino/ESP32_SPI_MASTER/src/. "$sketch/src/"
printf '#include "capture_log.h"\nCaptureLog OBC_LOG;\n' > "$sketch/src/read_test_log.cpp"
arduino-cli compile --fqbn esp32:esp32:esp32 --build-path "$stage/build" "$sketch"
```
