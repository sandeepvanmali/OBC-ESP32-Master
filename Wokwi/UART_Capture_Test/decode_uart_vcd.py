"""Decode the Stage 5 Wokwi logic-analyzer TX and RX traces as UART 8N1."""
import argparse
from bisect import bisect_right
from fractions import Fraction
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "OBC_HOST_PC"))
from serial_receiver import START, BOUNDARY, DEFAULT_BAUD

UNITS = {"s": 1, "ms": 1000, "us": 10**6, "ns": 10**9, "ps": 10**12, "fs": 10**15}


def read_vcd(path, names, baud=DEFAULT_BAUD):
    header, marker, events = path.read_text(encoding="ascii").partition("$enddefinitions")
    timescale = re.search(r"\$timescale\s+(\d+)\s*(s|ms|us|ns|ps|fs)\s+\$end", header)
    if not marker or not timescale or int(timescale[1]) == 0:
        raise ValueError("Missing VCD header or supported timescale")
    ids = {}
    for name in names:
        matches = re.findall(
            rf"\$var\s+\w+\s+1\s+(\S+)\s+{re.escape(name)}\s+\$end", header
        )
        if len(matches) != 1 or matches[0] in ids:
            raise ValueError(f"Expected one unique scalar VCD signal named {name}")
        ids[matches[0]] = name
    signals = {name: {} for name in names}
    time = 0
    tokens = iter(events.split())
    for token in tokens:
        if token.startswith("#"):
            time = int(token[1:])
        elif token[0] in "bBrR":
            next(tokens, None)  # Value and identifier are separate tokens.
        elif token[0] in "01xXzZ" and token[1:] in ids:
            signals[ids[token[1:]]][time] = token[0]
    if any(not signal for signal in signals.values()):
        raise ValueError("UART signals have no samples")
    bit_ticks = Fraction(UNITS[timescale[2]], int(timescale[1]) * baud)
    if bit_ticks < 4:
        raise ValueError(f"VCD timescale is too coarse for {baud} baud")
    return signals, bit_ticks


def decode_8n1(edges, bit_ticks, after=0):
    times = sorted(edges)
    levels = [edges[t] for t in times]

    def sample(t):
        index = bisect_right(times, t) - 1
        return levels[index] if index >= 0 else "x"

    end = after
    for i, start in enumerate(times):
        if i == 0 or start < end or levels[i - 1] != "1" or levels[i] != "0":
            continue
        bits = [sample(start + Fraction(2 * bit + 1, 2) * bit_ticks) for bit in range(10)]
        if bits[0] != "0" or bits[9] != "1" or any(b not in "01" for b in bits):
            raise ValueError(f"Invalid UART 8N1 frame at VCD tick {start}")
        yield start, sum(int(bit) << position for position, bit in enumerate(bits[1:9]))
        # Allow the next start edge to land slightly early due to divider rounding.
        end = start + Fraction(39, 4) * bit_ticks


def extract(path, tx_name, rx_name, baud=DEFAULT_BAUD):
    signals, bit_ticks = read_vcd(path, (tx_name, rx_name), baud)
    rx_frames = list(decode_8n1(signals[rx_name], bit_ticks))
    rx = bytes(byte for _, byte in rx_frames)
    start = rx.find(START)
    if start < 0:
        raise ValueError(f"RX trace does not contain {START!r}; decoded {rx[:60]!r}")
    # Start after the user issued the command, so mixed-baud ROM boot output
    # cannot be mistaken for frames from the capture session.
    tx = bytes(byte for _, byte in decode_8n1(
        signals[tx_name], bit_ticks, after=rx_frames[start][0]
    ))
    if not tx.startswith(BOUNDARY):
        raise ValueError(f"TX does not start with {BOUNDARY!r}; decoded {tx[:60]!r}")
    return tx[len(BOUNDARY):]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("vcd", type=Path)
    parser.add_argument("binary", type=Path)
    parser.add_argument("--tx", default="UART_TX0")
    parser.add_argument("--rx", default="UART_RX0")
    parser.add_argument("--baud", type=int, default=DEFAULT_BAUD, help="UART baud (921600 for archived main traces)")
    args = parser.parse_args()
    if args.baud <= 0:
        parser.error("Baud must be positive")
    try:
        binary = extract(args.vcd, args.tx, args.rx, args.baud)
        if not binary:
            raise ValueError("No binary bytes followed the capture marker")
        args.binary.write_bytes(binary)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Decode failed: {error}\n")
    print(f"Verified RX command and TX capture marker; extracted {len(binary)} binary bytes.")


if __name__ == "__main__":
    main()
