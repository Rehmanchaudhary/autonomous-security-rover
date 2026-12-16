"""Human detection for the Autonomous Security Rover.

Reads the ESP32-CAM MJPEG stream, runs YOLO11n, and on a confirmed
human detection: saves a snapshot, appends to the CSV log, alerts the
rover over HTTP and updates Firebase.

Configure STREAM_URL, ROVER_URL and FIREBASE_URL below, then run:
    pip install -r requirements.txt
    python detect.py
Press q to quit, s to save a manual snapshot.
"""

import csv
import threading
import time
from datetime import datetime
from pathlib import Path

import cv2
import numpy as np
import requests
from ultralytics import YOLO

STREAM_URL = "http://YOUR_CAM_IP:81/stream"
ROVER_URL = "http://YOUR_ROVER_IP"
FIREBASE_URL = "YOUR_FIREBASE_RTDB_URL"  # no trailing slash

MODEL_PATH = "yolo11n.pt"
CONFIDENCE = 0.45
CONFIRM_FRAMES = 2          # consecutive frames before alerting
ALERT_COOLDOWN_S = 10       # minimum gap between alerts
SNAPSHOT_DIR = Path("snapshots")
LOG_PATH = Path("detections_log.csv")
PERSON_CLASS = 0            # COCO class id for person


def mjpeg_frames(url):
    """Yield decoded frames from an MJPEG stream without buffering lag."""
    response = requests.get(url, stream=True, timeout=10)
    response.raise_for_status()
    buffer = b""
    for chunk in response.iter_content(chunk_size=4096):
        buffer += chunk
        start = buffer.find(b"\xff\xd8")       # JPEG start marker
        end = buffer.find(b"\xff\xd9", start)  # JPEG end marker
        if start != -1 and end != -1:
            jpeg = buffer[start:end + 2]
            buffer = buffer[end + 2:]
            frame = cv2.imdecode(np.frombuffer(jpeg, np.uint8),
                                 cv2.IMREAD_COLOR)
            if frame is not None:
                yield frame


def position_label(x_centre, frame_width):
    third = frame_width / 3
    if x_centre < third:
        return "LEFT"
    if x_centre > 2 * third:
        return "RIGHT"
    return "CENTER"


def send_alerts():
    """Notify rover and Firebase without blocking the video loop."""
    def worker():
        try:
            requests.get(f"{ROVER_URL}/event",
                         params={"type": "human"}, timeout=3)
        except requests.RequestException:
            pass
        try:
            requests.patch(f"{FIREBASE_URL}/rover.json",
                           json={"human_alert": True,
                                 "alert_at": datetime.now().isoformat()},
                           timeout=3)
        except requests.RequestException:
            pass
    threading.Thread(target=worker, daemon=True).start()


def log_detection(position, confidence, snapshot_name):
    new_file = not LOG_PATH.exists()
    with LOG_PATH.open("a", newline="") as handle:
        writer = csv.writer(handle)
        if new_file:
            writer.writerow(["timestamp", "position", "confidence",
                             "snapshot"])
        writer.writerow([datetime.now().isoformat(timespec="seconds"),
                         position, f"{confidence:.2f}", snapshot_name])


def main():
    SNAPSHOT_DIR.mkdir(exist_ok=True)
    model = YOLO(MODEL_PATH)
    streak = 0
    last_alert = 0.0

    for frame in mjpeg_frames(STREAM_URL):
        results = model(frame, conf=CONFIDENCE, verbose=False)[0]
        height, width = frame.shape[:2]
        best_person = None

        for box in results.boxes:
            class_id = int(box.cls[0])
            confidence = float(box.conf[0])
            x1, y1, x2, y2 = (int(v) for v in box.xyxy[0])
            label = model.names[class_id]
            if class_id == PERSON_CLASS:
                colour = (0, 0, 255)
                position = position_label((x1 + x2) / 2, width)
                label = f"person {confidence:.2f} {position}"
                if best_person is None or confidence > best_person[0]:
                    best_person = (confidence, position)
            else:
                colour = (0, 200, 0)
                label = f"{label} {confidence:.2f}"
            cv2.rectangle(frame, (x1, y1), (x2, y2), colour, 2)
            cv2.putText(frame, label, (x1, max(y1 - 8, 16)),
                        cv2.FONT_HERSHEY_SIMPLEX, 0.55, colour, 2)

        streak = streak + 1 if best_person else 0
        now = time.time()
        if (streak >= CONFIRM_FRAMES
                and now - last_alert >= ALERT_COOLDOWN_S):
            confidence, position = best_person
            stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
            snapshot = SNAPSHOT_DIR / f"human_{stamp}.jpg"
            cv2.imwrite(str(snapshot), frame)
            log_detection(position, confidence, snapshot.name)
            send_alerts()
            last_alert = now
            print(f"[{stamp}] Human detected ({position}, "
                  f"{confidence:.2f}) -> {snapshot}")

        cv2.imshow("Autonomous Security Rover - detection", frame)
        key = cv2.waitKey(1) & 0xFF
        if key == ord("q"):
            break
        if key == ord("s"):
            stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
            cv2.imwrite(str(SNAPSHOT_DIR / f"manual_{stamp}.jpg"), frame)

    cv2.destroyAllWindows()


if __name__ == "__main__":
    main()
