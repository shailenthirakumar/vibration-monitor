"""Save the board's serial data to a CSV file and print a summary each second."""

import argparse
import csv
import math
import time
from datetime import datetime
from pathlib import Path
from typing import NamedTuple, Optional

import serial

DEFAULT_PORT = "rfc2217://localhost:4000"  # the Wokwi simulator
CSV_HEADER = ["seq", "time_ms", "x_mg", "y_mg", "z_mg", "mode"]


class Reading(NamedTuple):
    seq: int
    time_ms: int
    x_mg: int
    y_mg: int
    z_mg: int


def parse_line(line: str) -> Optional[Reading]:
    """Turn "seq,time_ms,x,y,z" into a Reading, or None for anything else."""
    fields = line.strip().split(",")
    if len(fields) != 5:
        return None  # comment, blank, cut off, or two lines run together
    try:
        return Reading(*(int(field) for field in fields))
    except ValueError:
        return None


def vibration_rms(readings: list) -> float:
    """RMS size of the vibration in mg, over all three axes.

    Each axis has its average removed first. The average is mostly gravity and
    sensor offset, which are constant and so are not vibration.
    """
    total = 0.0
    for axis in ("x_mg", "y_mg", "z_mg"):
        values = [getattr(reading, axis) for reading in readings]
        mean = sum(values) / len(values)
        total += sum((value - mean) ** 2 for value in values) / len(values)
    return math.sqrt(total)


class Stats:
    """Groups readings into one-second windows, timed by the board's clock."""

    def __init__(self):
        self.window = []
        self.missed = 0
        self.previous = None

    def add(self, reading: Reading) -> Optional[tuple]:
        """Return (samples, missed, rms) when a window finishes, else None."""
        previous, self.previous = self.previous, reading
        if previous and (reading.seq <= previous.seq or reading.time_ms < previous.time_ms):
            # The counters went backwards: the board restarted. Start again
            # rather than report a huge gap.
            self.window, self.missed, previous = [], 0, None

        report = None
        if self.window and reading.time_ms - self.window[0].time_ms >= 1000:
            report = (len(self.window), self.missed, vibration_rms(self.window))
            self.window, self.missed = [], 0

        if previous:
            self.missed += reading.seq - previous.seq - 1  # gap in the numbering
        self.window.append(reading)
        return report


def record(port, out_file, seconds: Optional[float] = None) -> None:
    """Read lines from the port until time runs out, the link drops or Ctrl+C."""
    writer = csv.writer(out_file)
    writer.writerow(CSV_HEADER)
    stats = Stats()
    mode = "unknown"  # until the board says otherwise
    pending = b""
    first_line = True
    start = last_data = time.monotonic()

    while seconds is None or time.monotonic() - start < seconds:
        pending += port.readline()  # may return only part of a line on timeout
        if not pending.endswith(b"\n"):
            if time.monotonic() - last_data > 5:
                print("No data yet. Is the simulation running, with its tab visible?")
                last_data = time.monotonic()
            continue
        line = pending.decode("ascii", errors="replace").strip()
        pending = b""
        last_data = time.monotonic()

        # We may have connected halfway through the first line. A cut-off
        # number still looks valid, so drop that line unless it is a comment.
        if first_line:
            first_line = False
            if not line.startswith("#"):
                continue

        if line.startswith("#"):
            if line.startswith("# mode:"):
                mode = line.split(":", 1)[1].strip()
            elif line.startswith("# error:"):
                print(line)
            continue

        reading = parse_line(line)
        if reading is None:
            continue
        writer.writerow([*reading, mode])  # the mode is a label for later ML work

        report = stats.add(reading)
        if report:
            samples, missed, rms = report
            print(f"{samples:4d} samples  {missed:3d} missed  RMS {rms:6.1f} mg  mode: {mode}")
            out_file.flush()  # keep the file up to date on disk


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default=DEFAULT_PORT,
                        help="serial port: COM3, /dev/ttyACM0 or a URL (default: %(default)s)")
    parser.add_argument("--output", type=Path,
                        help="CSV file to write (default: data/<date-time>.csv)")
    parser.add_argument("--seconds", type=float, help="stop after this many seconds")
    args = parser.parse_args()

    output = args.output or Path("data") / f"{datetime.now():%Y%m%d-%H%M%S}.csv"

    # Connect before creating the file, so a failed start leaves nothing behind.
    try:
        port = serial.serial_for_url(args.port, baudrate=115200, timeout=1)
    except (serial.SerialException, OSError, ValueError) as error:
        raise SystemExit(
            f"Could not connect to {args.port}: {error}\n"
            "Simulator: start it first and keep its tab visible.\n"
            "Real board: check the port name and close any other serial monitor."
        )

    try:
        output.parent.mkdir(parents=True, exist_ok=True)
        out_file = output.open("w", newline="")
    except OSError as error:  # for example, the file is still open in Excel
        port.close()
        raise SystemExit(f"Could not write {output}: {error}")

    print(f"Connected to {args.port}. Press Ctrl+C to stop.")
    try:
        with port, out_file:
            record(port, out_file, args.seconds)
    except KeyboardInterrupt:
        pass  # Ctrl+C is the normal way to stop
    except (serial.SerialException, OSError) as error:
        print(f"Connection lost: {error}")
    print(f"Saved to {output.resolve()}")


if __name__ == "__main__":
    main()
