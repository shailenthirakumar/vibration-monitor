# vibration-monitor

A student project: an STM32 microcontroller reads how a machine vibrates and sends the readings to a laptop. Later stages will store them, look for faults and show them on a dashboard.

A rotating machine has a normal vibration pattern. Faults change it. A rotor that is out of balance shakes harder once per turn, and problems such as misalignment, looseness or worn bearings add shaking at other frequencies. Measuring acceleration over time makes those changes visible, often before the machine stops working.

## Status

| Stage | What | State |
|---|---|---|
| 1 | Firmware reads the sensor, laptop saves the data | Written for the Wokwi simulator. Not tested on real hardware |
| 2 | FastAPI backend and database | Planned |
| 3 | Machine learning fault detection | Planned |
| 4 | Live dashboard | Planned |

## Data flow

```mermaid
flowchart LR
    S[MPU6050 accelerometer] -- I2C --> M[STM32 Nucleo-C031C6]
    M -- "serial text, 115200 baud" --> L[logger.py on the laptop]
    L --> C[CSV file]
    C -. later .-> B[Backend and database]
    B -. later .-> A[Fault detection and dashboard]
```

## The vibration in the simulator is synthetic

The simulated MPU6050 returns whatever constant values its sliders are set to. It does not vibrate. So the simulator build adds a made-up vibration signal to each reading (`src/simulated_vibration.cpp`):

| Mode | Added to X and Y (peak size) |
|---|---|
| healthy | 20 Hz, 100 mg (a motor turning at 1200 rpm) |
| faulty | 20 Hz 250 mg, plus 40 Hz 120 mg, plus 70 Hz 150 mg |

Both modes also get up to 10 mg of random noise on each axis. This is enough to build and check the data path. It says nothing about how a real fault looks, and a model trained on it would only learn these formulas. The build for a real board does not add it.

## Run it in the simulator

These steps are for Windows. macOS and Linux differences are noted.

### 1. Install

1. [VS Code](https://code.visualstudio.com/)
2. [Git](https://git-scm.com/downloads)
3. [Python](https://www.python.org/downloads/) 3.10 or newer

### 2. Get the code

In a terminal (PowerShell on Windows):

```
git clone https://github.com/shailenthirakumar/vibration-monitor.git
cd vibration-monitor
code .
```

VS Code should offer to install the recommended extensions, **PlatformIO IDE** and **Wokwi Simulator**. Accept. If it does not, search for them in the Extensions panel. PlatformIO takes a few minutes to set itself up the first time and may ask you to restart VS Code.

Wokwi needs a licence, free with a Wokwi account. Press `F1`, run **Wokwi: Request a new License** and follow the browser prompts.

### 3. Build the firmware

Click the PlatformIO icon in the left bar, then **Project Tasks > simulator > General > Build**. The first build downloads the STM32 tools, so it takes a while. Wait for `SUCCESS`.

(From a PlatformIO terminal the same thing is `pio run`.)

### 4. Start the simulator

Press `F1` and run **Wokwi: Start Simulator**. You should see the board, the sensor and a red button, and text scrolling in the serial monitor.

Keep the simulator tab visible. If it is hidden, the simulation may pause and no data arrives.

### 5. Run the logger

Open a new terminal in VS Code (**Terminal > New Terminal**). The first time, create a virtual environment (a private folder for this project's Python packages):

```
py -m venv .venv
.venv\Scripts\python -m pip install -r laptop/requirements.txt
```

Then start the logger:

```
.venv\Scripts\python laptop/logger.py
```

On macOS or Linux:

```
python3 -m venv .venv
.venv/bin/python -m pip install -r laptop/requirements.txt
.venv/bin/python laptop/logger.py
```

### 6. Press the button

Click the red button in the simulator. The on-board LED lights and the mode changes to `faulty`. Click again to go back. Press `Ctrl+C` in the logger's terminal to stop.

Options: `--seconds 30` stops by itself, `--output run1.csv` picks the file name.

## What you should see

The serial monitor shows the raw protocol. Lines starting with `#` are comments, and the rest are `seq,time_ms,x_mg,y_mg,z_mg`. Example (the numbers are illustrative):

```
# vibration-monitor v1, 200 Hz, units mg
# mode: healthy
0,103,7,108,1000
1,108,53,87,1002
```

`mg` here means milli-g: 1000 mg is the acceleration of gravity, which is why Z reads about 1000 when the sensor lies flat.

The logger prints one line per second of board time. Example, calculated by running the signal generator on a PC, not copied from a simulator run:

```
 200 samples    0 missed  RMS  100.0 mg  mode: healthy
 200 samples    0 missed  RMS  314.9 mg  mode: faulty
```

RMS (root mean square) is a single number for how strong the vibration is. The average of each axis is removed first, so gravity does not count.

The CSV file goes in `data/` with the header `seq,time_ms,x_mg,y_mg,z_mg,mode`. The `mode` column is the last mode the board announced, or `unknown` before the first announcement. It can serve as a label when training a model later.

To run the tests: `.venv\Scripts\python -m pytest laptop` (macOS/Linux: `.venv/bin/python -m pytest laptop`).

## Running on a real board

This has not been tried yet.

Parts: a Nucleo-C031C6 board, an MPU6050 module, four jumper wires and a USB cable.

| MPU6050 pin | Nucleo pin |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SCL | D15 (PB8) |
| SDA | D14 (PB9) |

Upload from a PlatformIO terminal:

```
pio run -e nucleo -t upload
```

Then run the logger with the board's port, for example `--port COM3` on Windows (Device Manager shows the number) or `--port /dev/ttyACM0` on Linux. Close any serial monitor first, since only one program can use the port. The mode is `sensor`, and the button does nothing.

If you see `# error: MPU6050 not found, check wiring` and the wiring is correct, the module may hold a clone or a related chip. The firmware only accepts a chip whose `WHO_AM_I` register reads `0x68`, and some modules sold as MPU6050 answer with another value.

## Project layout

```
platformio.ini               build settings: simulator and nucleo
wokwi.toml, diagram.json     simulator settings and wiring
src/main.cpp                 sampling schedule, button, serial output
src/mpu6050.h, .cpp          sensor driver, written register by register
src/simulated_vibration.*    synthetic vibration (simulator build only)
laptop/logger.py             saves data to CSV, prints a summary
laptop/test_logger.py        tests for the logger
.github/workflows/ci.yml     GitHub builds the firmware and runs the tests
```

## Design decisions

**Why 200 samples per second?**
Sampling can only capture frequencies below half the sample rate (the Nyquist limit), here 100 Hz. That covers a 20 Hz rotation and several of its multiples. It is too slow for the high-frequency signs of early bearing wear.

**Why a low-pass filter in the sensor?**
A frequency above 100 Hz would not just be lost. It would show up disguised as a lower one (aliasing). The MPU6050's filter is set to about 94 Hz to reduce this. Its cut-off is gradual, so it weakens those frequencies and does not remove them.

**Why integers?**
The Cortex-M0+ has no floating point unit, so float maths is done in software, which costs time and some of the 32 KB of flash. Whole milli-g is precise enough here.

**Why text CSV over serial?**
You can read it in a serial monitor, and it is easy to parse. About 6 kB/s fits within the roughly 11.5 kB/s that 115200 baud carries. A binary format would be smaller but harder to debug.

**Why sequence numbers?**
If a sample is skipped or a line is lost, the numbering has a gap. Without it, missing data would go unnoticed and distort any frequency analysis.

**Why write a driver instead of using a library?**
Only a few registers are needed, and every one of them can be explained.

## Limitations

- Not tested on real hardware.
- The vibration in the simulator is synthetic.
- Nothing above 100 Hz can be measured correctly.
- The sensor and the microcontroller run on separate clocks, so a reading can be up to about 5 ms old.
- Timestamps have 1 ms resolution.
- The summary cannot tell which frequencies are present, only how strong the vibration is overall.
