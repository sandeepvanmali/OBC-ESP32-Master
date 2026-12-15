import csv
from io import BytesIO
from pathlib import Path
import tempfile
import unittest

from serial_receiver import DEFAULT_BAUD, BOUNDARY, START, capture, receive_frame, start_session


class FragmentedPort:
    def __init__(self, data, fragment=7):
        self.data = BytesIO(data)
        self.fragment = fragment
        self.writes = []
        self.reads = 0

    def read(self, count):
        self.reads += 1
        if self.reads % 4 == 0:
            return b""
        return self.data.read(min(count, self.fragment))

    def write(self, data):
        self.writes.append(data)
        return len(data)

    def reset_input_buffer(self):
        pass


class ReceiverTest(unittest.TestCase):
    def test_boundary_and_maximum_record(self):
        payload = bytes(range(256)) * 255 + bytes(range(255))
        port = FragmentedPort(b"boot output" + BOUNDARY + b"\xe3\xff\xff" + payload)
        start_session(port, 0, 0.5)
        self.assertEqual(port.writes, [START])
        frame = receive_frame(port, DEFAULT_BAUD, 0.5, 0.5)
        self.assertEqual(frame, (3, 2, 0, 3, 0xE3, payload))

    def test_truncated_header_and_payload(self):
        with self.assertRaisesRegex(TimeoutError, "Partial record header"):
            receive_frame(FragmentedPort(b"\x00\x00"), DEFAULT_BAUD, 0.01, 0.1)
        with self.assertRaisesRegex(TimeoutError, "Partial payload"):
            receive_frame(FragmentedPort(b"\x00\x00\x03hi"), DEFAULT_BAUD, 0.01, 0.1)

    def test_complete_records_preserved_and_logged(self):
        port = FragmentedPort(b"\x03\x00\x03abc\x50\x00\x02\x00\xff\x00")
        # Keep all test files inside the repository's ignored build directory.
        build_dir = Path(__file__).resolve().parent.parent / ".build"
        build_dir.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build_dir) as path:
            folder = Path(path)
            with self.assertRaisesRegex(TimeoutError, "Partial record header"):
                capture(port, folder, DEFAULT_BAUD, 0.01, 0.1)
            self.assertEqual(len(list(folder.glob("*.bin"))), 16)
            self.assertEqual((folder / "S1_CH1.bin").read_bytes(), b"abc")
            self.assertEqual((folder / "S2_CH2.bin").read_bytes(), b"\x00\xff")
            with (folder / "transfer_log.csv").open(newline="") as log:
                rows = list(csv.DictReader(log))
            self.assertEqual([row["Packed_header"] for row in rows], ["0x03", "0x50"])
            self.assertEqual([row["Cumulative_channel_bytes"] for row in rows], ["3", "2"])


if __name__ == "__main__":
    unittest.main()
