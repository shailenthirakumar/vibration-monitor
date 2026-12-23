import io

import pytest
import serial

from logger import Reading, Stats, parse_line, record, vibration_rms


def test_parses_a_data_line():
    assert parse_line("7,35,-12,4,1003\r\n") == Reading(7, 35, -12, 4, 1003)


@pytest.mark.parametrize("line", ["", "# mode: healthy", "7,35,-12", "7,35,a,4,1003",
                                  "7,35,-12,4,10038,40,1,2,3"])
def test_rejects_other_lines(line):
    assert parse_line(line) is None


def test_rms_ignores_gravity():
    # X swings +-100 mg. Z holds a constant 1 g, which must not count.
    readings = [Reading(i, i * 5, 100 if i % 2 else -100, 0, 1000) for i in range(10)]
    assert vibration_rms(readings) == pytest.approx(100)


def test_counts_missed_samples_each_second():
    stats = Stats()
    # Slots 10 and 11 never arrive.
    reports = [stats.add(Reading(i, i * 5, 0, 0, 1000))
               for i in range(201) if i not in (10, 11)]
    samples, missed, _ = reports[-1]
    assert (samples, missed) == (198, 2)


def test_board_restart_is_not_a_gap():
    stats = Stats()
    stats.add(Reading(5000, 25000, 0, 0, 1000))
    reports = [stats.add(Reading(i, i * 5, 0, 0, 1000)) for i in range(201)]
    samples, missed, _ = reports[-1]
    assert (samples, missed) == (200, 0)


class FakePort:
    """Hands out prepared chunks, then behaves like a dropped connection."""

    def __init__(self, chunks):
        self.chunks = list(chunks)

    def readline(self):
        if not self.chunks:
            raise serial.SerialException("closed")
        return self.chunks.pop(0)


def test_record_writes_labelled_rows():
    port = FakePort([
        b"45,1,2,3\n",             # cut-off first line: dropped
        b"1,5,0,0,1000\n",         # before any mode line
        b"# mode: faulty\r\n",
        b"2,10,1,",                # one line arriving in two pieces
        b"2,1000\r\n",
    ])
    out = io.StringIO()
    with pytest.raises(serial.SerialException):
        record(port, out)
    assert out.getvalue().splitlines() == [
        "seq,time_ms,x_mg,y_mg,z_mg,mode",
        "1,5,0,0,1000,unknown",
        "2,10,1,2,1000,faulty",
    ]
