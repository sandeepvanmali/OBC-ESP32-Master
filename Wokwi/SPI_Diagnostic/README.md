# OBC ESP32 Wokwi SPI diagnostic

This browser project uses one ESP32 DevKit V1 and one virtual FPGA named `fpgaslave`. The diagnostic image is built from commit `d57b066` with Arduino-ESP32 3.3.12. It polls FPGA address 0, channel 2, at 1 MHz, mode 0, MSB first, with the firmware’s 50 µs response wait.

## Run in Wokwi

1. Extract this ZIP. Open your existing Wokwi project with the `fpgaslave` custom chip, or open the [classic ESP32 custom-firmware template](https://wokwi.com/projects/305457271083631168) and add **+ → Custom Chip → C**, named exactly `fpgaslave`.
2. Replace the contents of these three browser tabs with the matching extracted files: `fpgaslave.chip.c`, `fpgaslave.chip.json`, and `diagram.json). Start with the complete supplied diagram, including its exact pin identifiers. The custom part type is `chip-fpgaslave`. [Wokwi Custom Chips setup](https://docs.wokwi.com/chips-api/getting-started)
3. With the simulator stopped, focus the ESP32 sketch editor, press **F1**, and choose **Upload Firmware and Start Simulation…**. Select the extracted **`firmware-diagnostic-merged.bin`**. The diagram leaves firmware offset detection to Wokwi. If you still see an invalid-header error, restore the supplied diagram and use the same command with **`firmware-diagnostic-app.bin`**. Wokwi uses its built-in bootloader and default partition table for this application-only file. Leave firmware offset unset for both files. [Wokwi custom firmware and flash offsets](https://docs.wokwi.com/guides/esp32#custom-application-firmware)
4. Watch the Serial Monitor for repeated `FPGA 0 channel 2 occupancy: 528 bytes`. Diagnostic mode runs automatically. Stop after a few polls to download `obc-spi-status.vcd`. [Wokwi logic analyzer](https://docs.wokwi.com/parts/wokwi-logic-analyzer)

| Signal | ESP32 DevKit V1 pin | Custom chip pin | Analyzer |
|---|---|---|---|
| SCLK | `esp:D18` | `fpga0:SCLK` | D0 |
| MOSI | `esp:D23` | `fpga0:MOSI` | D1 |
| MISO | `esp:D19` | `fpga0:MISO` | D2 |
| CS0 | `esp:D25` | `fpga0:CS` | D3 |

Analyzer ground connects to `esp:GND.1`. [Official DevKit V1 pin definition](https://github.com/wokwi/wokwi-boards/blob/main/boards/esp32-devkit-v1/board.json)

## Expected analyzer trace

| CS-low window | MOSI | MISO |
|---|---|---|
| STATUS command | `20` | `00` |
| STATUS response | `00 00 00` | `20 02 10` |

The response header `20` encodes address 0, channel 2 and ACK_OK. Its big-endian occupancy `02 10` is 528 bytes. CS rises between the two windows, and the master waits 50 µs plus driver overhead before selecting again. If the serial monitor says `STATUS failed`, first check that the analyzer shows `20` reaching MOSI and that MISO returns three bytes in the second window.

The chip calls `spi_start()` on CS assertion, `spi_stop()` on deassertion, and releases MISO as an input when deselected. Diagram attributes set the two-bit address and initial occupancy of each of four independent channels. READ remains implemented and only consumes bytes after a complete response. This ESP32 binary issues STATUS requests only. [Wokwi SPI Device API](https://docs.wokwi.com/chips-api/spi)

## Firmware layout and verification

The 4 MiB merged image starts at flash offset zero and contains the bootloader at `0x1000`, partition table at `0x8000`, OTA initialization block at `0xE000`, and diagnostic application at `0x10000`. The app-only fallback contains the identical application bytes and starts with the ESP32 image magic `E9` at file offset zero. Checksums are in `SHA256SUMS`.

Espressif’s image tool validated the bootloader and application headers, checksums and hashes. The merged flash contents and diagram were checked locally, and the custom chip was tested with mocked SPI callbacks. The corrected package has not been run in Wokwi.
