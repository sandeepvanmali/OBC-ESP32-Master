"""Capture compact OBC records over the ESP32 board's USB-UART bridge."""

import argparse
import csv
import math
import tempfile
import time
from contextlib import ExitStack
from datetime import datetime
from pathlib import Path

from host_receiver import (
    ACK_OK,
    CHANNELS_PER_SLAVE,
    HEADER_SIZE,
    MAX_PAYLOAD,
    NUM_SLAVES,
)

DEFAULT_BAUD = 115200
START = b"OBC START 1\n"
BOUNDARY = b"\nOBC CAPTURE 1\n"
STOP = b"\x03"


def start_session(port, startup_delay, start_timeout):
    time.sleep(startup_delay)
    port.reset_input_buffer()
    if port.write(START) != len(START):
        raise OSError("Incomplete capture start command")

    deadline = time.monotonic() + start_timeout
    window = bytearray()
    # Read only through the marker. The first record may follow immediately.
    while time.monotonic() < deadline:
        byte = port.read(1)
        if byte:
            window.extend(byte)
            if window.endswith(BOUNDARY):
                return
            if len(window) >= len(BOUNDARY):
                del window[0]

    raise TimeoutError("No capture marker. Reset the ESP32 and check its mode, pins and baud.")


def read_exact(port, length, deadline, section):
    data = bytearray()
    while len(data) < length and time.monotonic() < deadline:
        data.extend(port.read(length - len(data)))
    if len(data) != length:
        raise TimeoutError(f"Partial {section}: received {len(data)} of {length} bytes")
    return bytes(data)


def receive_frame(port, baud, record_timeout, idle_timeout):
    idle_deadline = time.monotonic() + idle_timeout if idle_timeout else math.inf
    first = b""
    while time.monotonic() < idle_deadline:
        first = port.read(1)
        if first:
            break
    if not first:
        return None

    header = first + read_exact(
        port, HEADER_SIZE - 1, time.monotonic() + record_timeout, "record header"
    )
    packed, length_msb, length_lsb = header
    slave = (packed >> 6) & 0x03
    channel = (packed >> 4) & 0x03
    ack = (packed >> 2) & 0x03
    flags = packed & 0x03
    length = (length_msb << 8) | length_lsb
    if slave >= NUM_SLAVES or channel >= CHANNELS_PER_SLAVE or ack != ACK_OK:
        raise ValueError(f"Invalid packed FPGA response header 0x{packed:02x}")
    if not 1 <= length <= MAX_PAYLOAD:
        raise ValueError(f"Invalid payload length {length}")

    # 8N1 uses ten bits per byte. Allow line time plus the requested margin.
    deadline = time.monotonic() + record_timeout + length * 10 / baud
    payload = read_exact(port, length, deadline, "payload")
    return slave, channel, ack, flags, packed, payload


def capture(port, folder, baud, record_timeout, idle_timeout):
    records = 0
    counts = {}
    start = time.monotonic()
    try:
        with ExitStack() as stack:
            files = {}
            for slave in range(NUM_SLAVES):
                for channel in range(CHANNELS_PER_SLAVE):
                    key = slave, channel
                    files[key] = stack.enter_context(
                        (folder / f"S{slave + 1}_CH{channel + 1}.bin").open("wb")
                    )
                    counts[key] = 0

            log = stack.enter_context((folder / "transfer_log.csv").open("w", newline=""))
            writer = csv.writer(log)
            writer.writerow([
                "Time_s", "Record_number", "Slave", "Channel", "Packed_header", "ACK",
                "Flags", "Payload_bytes", "Channel_file_offset", "Cumulative_channel_bytes",
            ])

            while True:
                frame = receive_frame(port, baud, record_timeout, idle_timeout)
                if frame is None:
                    print("Idle timeout at a record boundary.")
                    return

                slave, channel, ack, flags, packed, payload = frame
                key = slave, channel
                offset = counts[key]
                if files[key].write(payload) != len(payload):
                    raise OSError("Incomplete channel file write")
                counts[key] += len(payload)
                records += 1
                writer.writerow([
                    f"{time.monotonic() - start:.6f}", records, slave + 1, channel + 1,
                    f"0x{packed:02X}", ack, flags, len(payload), offset, counts[key],
                ])
    finally:
        elapsed = time.monotonic() - start
        total = sum(counts.values())
        print(f"Saved {records:,} complete records and {total:,} payload bytes in {folder}")
        print(f"Received {total + records * HEADER_SIZE:,} serial application bytes "
              f"in {elapsed:.3f} s")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="Serial device, e.g. /dev/cu.usbserial-*")
    parser.add_argument("--baud", type=int, default=DEFAULT_BAUD, help="Must match board_config.h")
    parser.add_argument("--output", type=Path, default=Path("captures"))
    parser.add_argument("--startup-delay", type=float, default=2.0, help="Seconds after opening the port")
    parser.add_argument("--start-timeout", type=float, default=5.0, help="Seconds to wait for the marker")
    parser.add_argument("--record-timeout", type=float, default=2.0, help="Margin beyond UART line time")
    parser.add_argument("--idle-timeout", type=float, default=0, help="Seconds between records, 0 waits indefinitely")
    args = parser.parse_args()
    timings = (args.startup_delay, args.start_timeout, args.record_timeout, args.idle_timeout)
    if (args.baud <= 0 or not all(math.isfinite(value) and value >= 0 for value in timings)
            or args.start_timeout == 0 or args.record_timeout == 0):
        parser.error("Use a positive baud, finite nonnegative timings and positive start/record timeouts.")

    try:
        import serial
    except ImportError:
        parser.exit(2, "Install pyserial with python3 -m pip install pyserial\n")

    try:
        with serial.Serial(
            args.port, args.baud, bytesize=serial.EIGHTBITS, parity=serial.PARITY_NONE,
            stopbits=serial.STOPBITS_ONE, timeout=0.1, write_timeout=1,
        ) as port:
            try:
                start_session(port, args.startup_delay, args.start_timeout)
                args.output.mkdir(parents=True, exist_ok=True)
                folder = Path(tempfile.mkdtemp(
                    prefix=datetime.now().strftime("%Y%m%d_%H%M%S_"), dir=args.output
                ))
                capture(port, folder, args.baud, args.record_timeout, args.idle_timeout)
            finally:
                # Best effort. A disconnected bridge cannot communicate the stop.
                try:
                    port.write(STOP)
                except OSError:
                    pass
    except KeyboardInterrupt:
        print("Capture stopped by user. Reset the board before starting again.")
        return 130
    except (OSError, ValueError) as error:
        parser.exit(1, f"Capture error: {error}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
