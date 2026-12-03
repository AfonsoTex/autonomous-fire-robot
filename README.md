# Raspberry Pi Firefighting Robot

<div align="center">
  <img src="docs/photos/robot.jpg" width="720" alt="The firefighting robot from Phase II"><br>
  <em>The robot at the end of Phase II.</em>
</div>

<br>

A student robotics project. In Phase III the Raspberry Pi 5 controls the whole robot:
it drives the four motors, reads the encoders, the two IMUs and the LiDAR, finds flames
with its own camera and a neural network trained for this project (FireNet), aims a
pan/tilt water nozzle at them and sprays short water pulses.

The earlier phases used an ESP32-CAM and a PC and are kept as they were:
Phase I (WiFi driving and line following) in
[esp32cam-rc-car](https://github.com/AfonsoTex/esp32cam-rc-car) and Phase II
(firefighting) in [esp32cam-firefighter](https://github.com/AfonsoTex/esp32cam-firefighter).

This is an experimental candle-scale prototype. Detection, aiming and water reach
depend on the scene and the mechanical assembly; it is not a fire-safety device.
## Technical report

### [Read the full technical report (PDF)](docs/Technical_Report.pdf)

The project's engineering report brings together the design, electronics,
software, flame detection and aiming system.

[Browse supporting documentation](docs/README.md) · [Phase III objectives](docs/PHASE_III.pdf) · [Phase III solutions](docs/PHASE_III_SOLUTIONS.docx) · [SLAM and navigation](docs/SLAM_and_Navigation.docx)

## What it does now

| Part | State | Code |
| --- | --- | --- |
| Flame detection, pan/tilt aiming, pump, browser video | Working (from Phase II) | [`firmware/raspberry/`](firmware/raspberry/README.md) |
| LiDAR | Reading scans; translator in progress | [`firmware/raspberry/lidar/`](firmware/raspberry/lidar/) |
| Motors, encoders, IMUs, mapping and navigation | Not written yet | |
| Annotating data, training and exporting FireNet (PC, offline) | Working | [`model_training/`](model_training/README.md) |

## Flame detection and aiming

FireNet is a small convolutional network trained on images recorded with the robot's
own camera and annotated with a custom tool. It divides the image into a 45×45 grid
and predicts, for each cell, whether there is a flame and where its box is.

When a flame appears, the Raspberry Pi:
1. Confirms the flame over several frames.
2. Moves the pan/tilt servos until the flame is at the calibrated aim point.
3. Sprays a short water pulse once the aim has been stable for a moment. It retries a limited number of times.
4. Returns the camera home.

After spraying, new detections near the sprayed spot are briefly ignored, because water
on the floor can reflect the flame. Details are in the
[Raspberry README](firmware/raspberry/README.md).

## Hardware

The Phase III parts, wiring and chassis are in [`hardware/`](hardware/README.md).

## How to use

**Raspberry Pi**
1. Install a C++17 toolchain, OpenCV with GStreamer, the libcamera GStreamer plugin, ONNX Runtime and the lgpio development files.
2. Copy `firmware/raspberry/` to the Pi, set `ORT` to the ONNX Runtime folder and build:

```bash
g++ -std=c++17 -O2 -pthread main.cpp camera/*.cpp fire_detection/*.cpp aiming/*.cpp \
  -I. -I"$ORT/include" \
  -L"$ORT/lib" -Wl,-rpath,"$ORT/lib" \
  $(pkg-config --cflags --libs opencv4) \
  -lonnxruntime -llgpio -o firenet
```

3. Run `./firenet` for video only, or `./firenet --aim PAN_HOME_US TILT_HOME_US PAN_DIRECTION TILT_DIRECTION --pump` for aiming and water.

**Settings**

All Raspberry and training settings are in one file:
[`firmware/raspberry/settings.h`](firmware/raspberry/settings.h). The C++ program
includes it and the Python training tools read it, so they always agree. Each value has
a comment explaining its effect. `FAST_TEST_MODE` switches to faster, less cautious
timing for testing; check it before comparing behaviour.

**Training your own model**

The workflow is **record → annotate → train → check → export → copy to the Pi**. See
the [training guide](model_training/README.md).

**Network**
- The Raspberry video uses TCP port 8080; open it from a computer on the same network.

## Known limitations

- **False or missed detections.** Wet floors, bright objects, distance and blur can still cause mistakes. NMS removes duplicate boxes, not reflections elsewhere in the image.
- **Aiming calibration.** Moving the nozzle or camera invalidates the calibration table. The servos have no position feedback.

## Repository layout

```
firmware/raspberry/       Raspberry Pi program and settings.h
  camera/                 camera capture and browser video
  fire_detection/         FireNet model, inference and duplicate-box filter
  aiming/                 pan/tilt aiming, servos and pump
  lidar/                  what every LiDAR must give the program (lidar.h)
model_training/           FireNet annotation, training, evaluation and export
hardware/                 wiring diagram and 3D chassis
docs/                     technical report, Phase III documents and photos
```

## Demo

**Phase II: line following, flame detection, aiming and water**

<div align="center">
  <video src="https://github.com/user-attachments/assets/553fcfee-71d8-45a7-b270-38277c7fac2c" width="420" controls></video>
</div>

The earlier videos of manual driving and line following are in
[esp32cam-rc-car](https://github.com/AfonsoTex/esp32cam-rc-car).
