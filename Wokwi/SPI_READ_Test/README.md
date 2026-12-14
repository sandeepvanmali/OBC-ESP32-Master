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
STATUS before READ: 528 bytes
READ: 528 bytes received
Payload mismatches: 0
STATUS after READ: 0 bytes
PASS: all 528 payload bytes verified, remaining occupancy 0
```

## Local verification

Arduino-ESP32 compilation and ESP32 application image validation were performed locally. A desktop harness linked the diagnostic sketch, production SPI bus and transaction code, and unchanged C chip model. With mock ESP32 GPIO/SPI and Wokwi callbacks, it confirmed all six CS windows, zero-valued dummy MOSI, a full 531-byte READ response, every payload byte, and zero remaining occupancy. An injected payload corruption caused the expected FAIL and identified the first mismatched byte. The Stage 3 binary has not been run in Wokwi.

## Rebuild from the repository root

Use an Arduino CLI installation with the ESP32 3.3.12 core. The temporary sketch below references the accepted code by commit so the production sketch stays untouched. Upload the application output `SPI_READ_Test.ino.bin`.

```sh
stage="$PWD/.build/spi-read-rebuild"
sketch="$stage/SPI_READ_Test"
mkdir -p "$sketch/src"
cp Wokwi/SPI_READ_Test/SPI_READ_Test.ino "$sketch/"
for file in board_config.h capture_log.h config.h protocol.cpp protocol.h \
  spi_bus.cpp spi_bus.h spi_transaction.cpp spi_transaction.h; do
  git show "d57b066:Arduino/ESP32_SPI_MASTER/src/$file" > "$sketch/src/$file"
done
printf '#include "capture_log.h"\nCaptureLog OBC_LOG;\n' > "$sketch/src/read_test_log.cpp"
arduino-cli compile --fqbn esp32:esp32:esp32 --build-path "$stage/build" "$sketch"
```
