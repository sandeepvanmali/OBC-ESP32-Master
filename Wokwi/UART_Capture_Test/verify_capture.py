"""Replay decoded bytes through the repository receiver and verify Stage 5 outputs."""
import argparse
import csv
from io import BytesIO
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "OBC_HOST_PC"))
from serial_receiver import DEFAULT_BAUD, capture

FIXTURE = ((0, 63, 128, 528), (128, 0, 257, 127), (255, 128, 0, 1), (95, 384, 128, 0))
NORMAL = [(s, c, n) for s, row in enumerate(FIXTURE) for c, n in enumerate(row) if n >= 128]
RESIDUAL = [(s, c, n) for s, row in enumerate(FIXTURE) for c, n in enumerate(row) if 0 < n < 128]
EXPECTED = NORMAL + RESIDUAL


def payload(s, c, n):
    return bytes((i ^ (i >> 8) ^ (i >> 16) ^ (i >> 24) ^ (61 * s + 17 * c)) & 255
                 for i in range(n))


def verify(binary, folder):
    if len(binary) != 2258:
        raise ValueError(f"Expected 2258 binary bytes; received {len(binary)}")
    folder.mkdir(parents=True, exist_ok=False)
    capture(BytesIO(binary), folder, baud=DEFAULT_BAUD, record_timeout=0.05, idle_timeout=0.01)
    with (folder / "transfer_log.csv").open(newline="") as log:
        records = list(csv.DictReader(log))
    if len(records) != len(EXPECTED):
        raise ValueError(f"Expected 12 parsed records; received {len(records)}")
    for index, ((slave, channel, length), row) in enumerate(zip(EXPECTED, records), 1):
        values = (index, slave + 1, channel + 1, f"0x{slave << 6 | channel << 4:02X}",
                  0, 0, length, 0, length)
        keys = ("Record_number", "Slave", "Channel", "Packed_header", "ACK", "Flags",
                "Payload_bytes", "Channel_file_offset", "Cumulative_channel_bytes")
        for key, value in zip(keys, values):
            if row.get(key) != str(value):
                raise ValueError(f"Record {index}: {key} is {row.get(key)!r}, expected {value}")
        if float(row["Time_s"]) < 0:
            raise ValueError(f"Record {index}: negative replay timestamp")
    names = {f"S{s+1}_CH{c+1}.bin" for s in range(4) for c in range(4)}
    if {f.name for f in folder.glob("*.bin")} != names:
        raise ValueError("Receiver did not produce the 16 expected channel files")
    mismatches = 0
    for s, row in enumerate(FIXTURE):
        for c, n in enumerate(row):
            name = f"S{s+1}_CH{c+1}.bin"
            actual = (folder / name).read_bytes()
            if len(actual) != n:
                raise ValueError(f"{name}: got {len(actual)} bytes, expected {n}")
            mismatches += sum(a != b for a, b in zip(actual, payload(s, c, n)))
    if mismatches:
        raise ValueError(f"{mismatches} payload mismatches")
    print("PASS: 12 records, 2222 payload bytes, 36 header bytes, 2258 binary bytes, "
          "16 channel files, zero payload mismatches")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("output_folder", type=Path, help="New folder for receiver output")
    args = parser.parse_args()
    try:
        verify(args.binary.read_bytes(), args.output_folder)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Verification failed: {error}\n")


if __name__ == "__main__":
    main()
