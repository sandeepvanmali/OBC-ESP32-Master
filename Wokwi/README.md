# Standalone classic ESP32 simulation

The firmware was built from this 115200 baud test branch for `esp32:esp32:esp32` with Arduino-ESP32 3.3.12. An isolated build copy selects `OperatingMode::Simulation`. The hardware configuration in the repository continues to select `Diagnostic`.

## Run in Wokwi online

1. Open the classic ESP32 custom-firmware template. Its standalone ESP32 is sufficient for this build. To use the supplied monitor settings, paste the contents of `diagram.json` into the diagram tab. [Wokwi classic ESP32 firmware template](https://wokwi.com/projects/305457271083631168)
2. Click inside the code editor and press **F1**. Choose **Upload Firmware and Start Simulation…** and select `Wokwi/firmware-merged.bin`. The merged file starts at flash offset zero and includes the bootloader, partitions and application. The ELF is supplied alongside it for symbols. [Wokwi custom firmware instructions](https://docs.wokwi.com/guides/esp32#custom-application-firmware)
3. Watch the Serial Monitor. The firmware starts automatically and prints the protocol self-test, cycle numbers, channel occupancies, scheduled reads, and transfer statistics. The built-in FPGA data model feeds the existing scheduler and master FIFO. Expect approximately a one-second simulated pause per cycle.
4. In an existing Wokwi VS Code or CLI setup, use `Wokwi/` as the project root to pick up `wokwi.toml` and the relative firmware and ELF paths. [Wokwi project configuration](https://docs.wokwi.com/vscode/project-config)

## Capture handshake

In `Capture` mode, the existing receiver sends `OBC START 1` followed by LF. After arming, the ESP32 returns the `OBC CAPTURE 1` line and begins sending compact binary records. With a Capture build at a working bench, the Python receiver performs those steps automatically.

The supplied **Simulation** image starts on boot and drains the simulated FIFO internally. Observe the UART diagnostic text in the Wokwi monitor. Sending the capture-start command to this image has no effect, and the Python receiver will time out waiting for the capture marker. External SPI slaves and an end-to-end binary UART capture are outside this standalone simulation.
