# OBC ESP32 • 115200 baud handover

Tested 15 December 2026 in Wokwi using Chrome. Firmware built from `test/uart-115200` at `fcd4967`. The parent directory holds the earlier 921600 baud recordings.

## Browser results

- Standalone ran automatically. One observed cycle showed 7 successful transfers, 0 failures, 1,536 bytes and 11,335 cumulative bytes. This is a monitor observation.
- STATUS recorded one rejected initial reply (10 00 00 with the wrong channel), then six valid 20 02 10 replies. See status.csv.
- READ passed on attempt 1 of 3 with 528 bytes, zero mismatches and final occupancy zero. See read.csv. The earlier intermittent startup issue did not recur on this run. A separate setup attempt with the four-slave fixture correctly stopped at 128 bytes before READ. Use the matching diagram.
- Arbitration recorded 64 accepted STATUS polls, 3 rejected attempts, 12 complete READs, 2,222 verified payload bytes and 16 final empty channels. See four.csv. The complete READ responses concatenate to the exact bytes captured in the independent UART demonstration.
- Two fresh UART demonstrations each verified the handshake, 12 records, 36 header bytes, 2,222 payload bytes, 2,258 post-marker bytes, all 16 channel files and zero mismatches. Both binary files are identical. Receiver CSV timestamps describe desktop replay. SPI CSV addresses are zero-based and receiver filenames are one-based.

## Repeat the evidence checks

Run from the repository root using Python 3 with assertions enabled. The SPI checker writes its CSVs in a temporary copy.

```sh
set -e
pkg="$PWD/Wokwi/UART_Capture_Test"
run=$(mktemp -d)
cp -R Wokwi/Evidence/115200/. "$run/"
cd "$run"
shasum -a 256 -c SHA256SUMS
python3 check_spi.py
for name in uart-115200 repeat; do
  python3 "$pkg/decode_uart_vcd.py" --baud 115200 "$name.vcd" "$run/$name.bin"
  cmp capture.bin "$run/$name.bin"
  python3 "$pkg/verify_capture.py" "$run/$name.bin" "$run/$name-receiver"
done
```

For a new simulation follow the [project README](../../../README.md). Use F1 → Upload Firmware and Start Simulation for each binary. The template Play button builds the example sketch. For UART, use the four FPGA instances and UART logic analyzer in Wokwi/UART_Capture_Test/diagram.json. Send OBC START 1 with LF in the serial monitor. Wait two simulated seconds after OBC CAPTURE 1, then stop and decode the new download by its exact filename.

SPI remains configured at 1 MHz mode 0 with a 50 µs response wait. Hardware and continuous traffic remain unverified. 115200 8N1 allows at most 11,520 wire bytes/s. 20 MHz SPI and 90% utilization remain design targets.
