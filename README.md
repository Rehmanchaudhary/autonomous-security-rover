# Autonomous Security Rover

A 4WD robotic rover that patrols on its own, avoids obstacles, streams live video, and flags people in its camera feed. Built as an Embedded Software Systems course project.

![Autonomous security rover, front view](images/rover-front.jpg)

## What it does

- **Drives itself.** An ESP32-S3 runs the patrol logic. When something blocks the path, the rover stops, looks left, centre and right with a servo-mounted ultrasonic sensor, and turns toward the clearest direction.
- **Streams live video.** A separate ESP32-CAM board serves an MJPEG feed over Wi-Fi, so the camera work never slows down motor control.
- **Detects people.** YOLO11n runs on a laptop, not on the ESP32. The laptop reads the stream, highlights humans, and records timestamped snapshots and a detection log.
- **Reports status.** A browser dashboard is included for rover state, obstacle distance and human-detection alerts. Firebase Realtime Database integration is prepared in the code but not yet connected or verified end to end.

## System overview

```text
ESP32-CAM  --Wi-Fi video stream-->  Laptop (YOLO11n detection)
                                        |            |
                              alert to rover    Firebase RTDB
                                        |            |
ESP32-S3 rover  <-----------------------+     Web dashboard
(motors, servo, ultrasonic, LEDs)
```

The rover and the vision pipeline are deliberately separate. If the laptop or network drops, the rover still patrols and avoids obstacles on its own; detection and dashboard updates resume when the connection returns.

## Hardware

| Part | Role |
| --- | --- |
| ESP32-S3 DevKit | Main controller: patrol state machine, motors, sensor, alerts |
| ESP32-CAM (AI-Thinker) | Wi-Fi camera streaming |
| L298N motor driver | Drives the four DC geared motors |
| 4WD chassis | Two-layer acrylic frame, four wheels |
| HC-SR04 ultrasonic sensor | Obstacle distance measurement |
| SG90 micro servo | Sweeps the ultrasonic sensor left / centre / right |
| 3S 18650 battery pack | 11.1 V nominal power for motors and electronics |
| 5 V buck converter | Regulated supply for the camera board and servo |
| Status and alert LEDs | Visual state and human-detection indication |

![Autonomous security rover, top view](images/rover-top.jpg)

## How the patrol logic works

The firmware is organised as a non-blocking state machine, so sensing, motor control and network sync never wait on each other:

1. **Patrolling** — drives forward while continuously checking the distance ahead.
2. **Scanning** — an obstacle within about 30 cm stops the rover; the servo sweeps the sensor to three angles.
3. **Avoiding** — turns toward the direction with the most clear space, or waits and rescans if every direction is blocked.
4. **Human detected** — a confirmed detection from the laptop vision pipeline raises an alert on the rover's LED, with an option to halt the motors; dashboard alerting depends on the pending Firebase connection.

Network handling is kept separate from motor control so driving stays responsive. Firebase sync is pending connection and end-to-end verification.

## Vision pipeline

- Reads the ESP32-CAM MJPEG stream directly, frame by frame.
- Runs YOLO11n across the 80 COCO classes, with people highlighted separately from other objects.
- Requires a detection in consecutive frames before alerting, which cuts single-frame false alarms.
- Saves timestamped snapshots and appends each event to a CSV detection log.

## Dashboard

A standalone HTML page is included to show the live feed, rover state, current obstacle distance and human-detection alerts in the browser. Firebase integration is prepared but not yet connected, so dashboard state sync is pending verification.

## Repository layout

```text
firmware/
  rover_controller/   ESP32-S3 patrol, obstacle avoidance and alerts
  camera_stream/      ESP32-CAM MJPEG streaming firmware
vision/
  detect.py           YOLO11n human detection, snapshots and logging
  requirements.txt    Python dependencies
dashboard/
  index.html          Browser dashboard (live feed + rover state)
docs/
  wiring.md           Pin map and power distribution
images/               Rover photos
```

## Setup

1. **Firebase** — create a Realtime Database and copy its URL. Put it in
   `FIREBASE_URL` in the rover firmware and `FIREBASE_URL` in
   `vision/detect.py`, and paste it into the dashboard when connecting.
2. **Camera board** — set Wi-Fi credentials in
   `firmware/camera_stream/camera_stream.ino`, flash it to the ESP32-CAM
   (AI Thinker ESP32-CAM board, Huge APP partition scheme), and note the
   stream URL printed on the serial monitor.
3. **Rover controller** — install the `ESP32Servo` library, set Wi-Fi
   credentials in `firmware/rover_controller/rover_controller.ino`, flash
   it to the ESP32-S3, and note the rover IP on the serial monitor.
   Wiring is documented in [docs/wiring.md](docs/wiring.md).
4. **Detection** — set `STREAM_URL` and `ROVER_URL` in `vision/detect.py`,
   then:

   ```bash
   cd vision
   pip install -r requirements.txt
   python detect.py
   ```

   Press `q` to quit, `s` to save a manual snapshot.
5. **Dashboard** — open `dashboard/index.html` in a browser, enter the
   camera stream URL and Firebase URL, and connect.

## What this project demonstrates

- Embedded C++ firmware on ESP32 with a dual-core, non-blocking design
- Sensor-driven autonomous navigation with servo scanning
- Wi-Fi video streaming from a microcontroller camera
- Real-time computer vision with YOLO11n
- Firebase-ready dashboard design (integration pending connection and verification)
- Power distribution across motor, logic and camera rails from one battery pack
