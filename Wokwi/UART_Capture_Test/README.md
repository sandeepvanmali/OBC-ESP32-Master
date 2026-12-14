# Stage 5 — four-slave binary UART capture

The application-only binary is the production Capture sketch from `d57b066`, built for `esp32:esp32:esp32` with Arduino-ESP32 3.3.12. The isolated build changed only `OPERATING_MODE` from `Diagnostic` to `Capture`. The production scheduler, FSM, FIFO, FreeRTOS worker, and UART0 driver transmit the records. The four FPGA instances, their shared SPI wiring and the 2,222-byte occupancy fixture come from Stage 4. The custom chip files are byte-for-byte copies. SPI remains 1 MHz, mode 0, MSB first with the configured 50 µs wait. UART0 remains 921600 baud, 8N1.

## Record in the browser

1. Stop the Stage 4 Wokwi simulation. Keep its `fpgaslave` tabs and replace `diagram.json` with this directory’s file. The ESP32 DevKit V1 TX0 and RX0 pins connect to analyzer D0 and D1 respectively, as well as to the Serial Monitor. The analyzer watches UART only so continuously polled SPI cannot fill the recording. [Wokwi board pin definition](https://github.com/wokwi/wokwi-boards/blob/main/boards/esp32-devkit-v1/board.json) · [Wokwi logic analyzer](https://docs.wokwi.com/parts/wokwi-logic-analyzer)
2. Focus the ESP32 code editor, press **F1 → Upload Firmware and Start Simulation…**, and choose `firmware-uart-capture-app.bin`. Leave the flash offset unset. This starts a fresh capture with the fixture restored. [Wokwi custom firmware](https://docs.wokwi.com/guides/esp32#custom-application-firmware)
3. Wait for `Waiting for OBC START 1` in the Serial Monitor. Type **OBC START 1** and press Enter once. The supplied diagram appends LF. The exact command on RX0 is `OBC START 1\n` (firmware also ignores CR on input). On TX0 the firmware mutes its application logger, sends **`\nOBC CAPTURE 1\n`** with literal LF bytes, flushes the marker, then starts the UART worker. The monitor may display unreadable characters after the marker because the records are binary. Use the analyzer for the actual bytes.
4. Let the simulator run for at least one simulated second after the marker, then stop using Wokwi’s Stop control. The browser downloads `obc-uart-capture.vcd`. Use a fresh run if you need to repeat the test. The analyzer holds 100,000 transitions. The command, marker and expected binary contain 2,285 UART characters in total, at most 22,850 frame bit periods before boot text, so the recording has ample headroom.

## Decode and verify from Terminal

Run from the repository root with the built-in Python standard library. Adjust the VCD path if your browser saved it elsewhere. Use a new receiver output directory on each run.

```sh
pkg=Wokwi/UART_Capture_Test
mkdir -p .build/wokwi-uart-results
PYTHONDONTWRITEBYTECODE=1 python3 "$pkg/decode_uart_vcd.py" \
  "$HOME/Downloads/obc-uart-capture.vcd" .build/wokwi-uart-results/capture.bin
PYTHONDONTWRITEBYTECODE=1 python3 "$pkg/verify_capture.py" \
  .build/wokwi-uart-results/capture.bin .build/wokwi-uart-results/receiver
```

If the VCD exporter uses default labels instead of the configured names, check its `$var` declarations and pass `--tx D0 --rx D1` using those labels. The decoder uses VCD timescale and mid-bit sampling, validates 8N1 framing, checks the RX command and TX marker, and retains every byte after the marker. It excludes earlier boot output. The verifier passes the extracted bytes to the unchanged `OBC_HOST_PC/serial_receiver.py` capture pipeline using a byte stream. CSV timestamps are replay times. All 16 channel files and CSV records are checked against the fixture, including empty channel files and FIFO order. Extra diagnostic text after the marker fails the byte count, parse, or payload verification.

## Expected results and verification status

- Expected wire order of packed headers, normal reads followed by residual reads: `20 30 40 60 80 90 D0 E0 10 70 B0 C0`.
- Expected: **12 records, 2,222 payload bytes, 36 header bytes, 2,258 post-marker bytes, 16 channel files, and zero payload mismatches**.
- Locally verified: production firmware compilation, ESP32 application image, diagram and copied chip files. A generated VCD with boot chatter and UART gaps passed decoding and replay through the original receiver. Negative cases rejected an incorrect stop bit, a one-byte payload change, and trailing diagnostic text.
- Pending: record the actual Stage 5 Wokwi session and verify its VCD. The generated-trace checks establish the decoder and verifier behavior independently of browser execution.
