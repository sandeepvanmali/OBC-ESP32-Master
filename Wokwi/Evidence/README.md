# Successful Wokwi browser evidence (main, 921600 baud)

- `obc-four-slave-spi.vcd` is the saved Stage 4 browser trace. It contains 64 successful STATUS replies and 12 complete READs totaling 2,222 payload bytes. It also contains four startup STATUS attempts that returned non-OK replies, one per FPGA, followed by successful retries. The recorded CS windows do not overlap.
- `obc-uart-capture.vcd` is the saved Stage 5 browser UART trace. `uart-replay-records.csv` and `uart-replay-verification.txt` were regenerated from that trace with the Stage 5 decoder and original receiver during handover. The CSV timestamps are local replay times.

To reproduce the UART evidence from the repository root:

```sh
mkdir -p .build
run=$(mktemp -d .build/uart-evidence.XXXXXX)
python3 Wokwi/UART_Capture_Test/decode_uart_vcd.py --baud 921600 Wokwi/Evidence/obc-uart-capture.vcd "$run/capture.bin" &&
python3 Wokwi/UART_Capture_Test/verify_capture.py "$run/capture.bin" "$run/receiver"
```
