# Four-slave, sixteen-channel Wokwi SPI test

This one-shot diagnostic invokes the production master FSM, scheduler, SPI bus and compact transaction code from `d57b066`. The harness checks the decisions and bytes at the transport callbacks. Only the isolated build copy selects `OperatingMode::Capture` to make the existing driver configure all four chip selects. The test sketch itself starts automatically and writes a text report. It does not run the production UART worker or require a capture-start command.

## Run in Wokwi

1. Stop the working Stage 3 simulation and open a working copy of its Wokwi project. Keep the matching `fpgaslave.chip.c` and `fpgaslave.chip.json` tabs. This directory carries byte-for-byte copies. Replace the browser diagram with this directory’s `diagram.json`; it creates all four chip instances and the logic analyzer.
2. With the ESP32 editor focused, use **F1 → Upload Firmware and Start Simulation…** and choose `firmware-four-slave-app.bin`. Leave the firmware offset unset as in Stage 3. Start a fresh simulation each time to restore the model’s starting occupancies.
3. Watch the Serial Monitor. The test ends after four completed cycles or a fault. Stop the simulation and open the downloaded `obc-four-slave-spi.vcd` to inspect bus ownership and timing.

| Signal | ESP32 GPIO / Wokwi pin | Analyzer |
|---|---|---|
| Shared SCLK | 18 / D18 | D0 |
| Shared MOSI | 23 / D23 | D1 |
| Shared MISO | 19 / D19 | D2 |
| FPGA 0 CS | 25 / D25 | D3 |
| FPGA 1 CS | 26 / D26 | D4 |
| FPGA 2 CS | 27 / D27 | D5 |
| FPGA 3 CS | 32 / D32 | D6 |

## Fixture and expected serial output

| FPGA address | Channel 0 | Channel 1 | Channel 2 | Channel 3 |
|---|---:|---:|---:|---:|
| 0 | 0 | 63 | 128 | 528 |
| 1 | 128 | 0 | 257 | 127 |
| 2 | 255 | 128 | 0 | 1 |
| 3 | 95 | 384 | 128 | 0 |

On cycle 1 the scheduler reads the eight channels with at least 128 bytes. Cycle 2 has no reads. Cycle 3 reads the four nonzero residuals on the third consecutive equal poll. Cycle 4 polls all sixteen channels at zero. The harness verifies ordered polling, the precise byte count and cycle of each READ, each payload byte, final occupancies, and the scheduler’s cumulative per-channel counts.

```text
Four-slave SPI test: production FSM and scheduler
Master FSM initialized
Cycle 1: STATUS 16/16, READs 8, payload 1936 bytes
Cycle 2: STATUS 16/16, READs 0, payload 0 bytes
Cycle 3: STATUS 16/16, READs 4, payload 286 bytes
Cycle 4: STATUS 16/16, READs 0, payload 0 bytes
PASS: 64 STATUS polls, 12 complete READs, 2222 payload bytes, 16 empty channels
```

## What to check on the bus

- The clock is 1 MHz, mode 0, MSB first. During every burst only the addressed CS should be low. All four CS lines should be high between command and response, with the existing configured 50 µs response wait plus driver overhead. A READ response keeps its CS asserted across the header and full payload.
- The STATUS request bytes by physical CS are `00 10 20 30`, `40 50 60 70`, `80 90 A0 B0`, and `C0 D0 E0 F0`. For example, FPGA 1 channel 2 starts with STATUS MOSI `60`, response MISO `60 01 01`, and READ MOSI `64 01 01`. Its READ response starts `60 01 01 5F 5E 5D 5C …`. A cycle 3 residual example is FPGA 0 channel 1 with READ MOSI `14 00 3F`.
- Each virtual chip stops its SPI device and puts MISO in input mode on CS release. A shared-line VCD records logic levels and exclusive CS timing. It cannot directly measure each individual pin’s high-impedance state. Verify that returned headers and payloads are correct for all four CS lines, and use the desktop ownership checks as separate evidence that the model releases each output.

## Earlier desktop checks on main

Arduino-ESP32 3.3.12 compiled the classic ESP32 application. In the desktop harness, the actual firmware driver, FSM, scheduler and four copies of the unchanged C chip model produced the expected accounting. The mock checked physical CS against the command address and asserted that only the selected model drove MISO on each transfer. Each model released MISO after all 38 of its clean-run windows. Two injected startup STATUS failures recovered on the third attempt. Three injected failures stopped in the polling phase with no READs issued. The three-attempt limit matches production, per channel.

The [115200 browser trace](../Evidence/115200/four.csv) shows 64 successful polls, three rejected attempts, 12 complete READs and 16 final empty channels.

## Rebuild from the repository root

Use Arduino-ESP32 3.3.12 and keep changes isolated to an ignored build copy.

```sh
stage="$PWD/.build/four-slave-rebuild"
sketch="$stage/Four_Slave_Test"
mkdir -p "$sketch"
cp Wokwi/Four_Slave_Test/Four_Slave_Test.ino "$sketch/"
cp -R Arduino/ESP32_SPI_MASTER/src "$sketch/"
sed 's/OPERATING_MODE = OperatingMode::Diagnostic/OPERATING_MODE = OperatingMode::Capture/' \
  "$sketch/src/board_config.h" > "$sketch/src/board_config.tmp"
mv "$sketch/src/board_config.tmp" "$sketch/src/board_config.h"
arduino-cli compile --fqbn esp32:esp32:esp32 --build-path "$stage/build" "$sketch"
```

Upload the application-only `Four_Slave_Test.ino.bin` produced in the build directory.
