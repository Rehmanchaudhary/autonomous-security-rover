# Wiring and pin reference

## ESP32-S3 controller

| Component | Signal | GPIO | Notes |
| --- | --- | --- | --- |
| L298N | ENA / IN1 / IN2 | 4 / 5 / 6 | Left motors: PWM speed + direction |
| L298N | IN3 / IN4 / ENB | 7 / 8 / 9 | Right motors: direction + PWM speed |
| SG90 servo | Signal | 10 | Sweeps the ultrasonic sensor |
| HC-SR04 | TRIG | 11 | Trigger pulse out |
| HC-SR04 | ECHO | 12 | Through a 1 kΩ + 2 kΩ divider, 5 V → 3.3 V |
| Status LED | Anode via 220–330 Ω | 13 | On while patrolling |
| Alert LED | Anode via 220–330 Ω | 14 | Blinks on human detection |

## Power

- The 3S 18650 pack (11.1 V nominal, 12.6 V full) feeds the L298N motor
  supply and the buck converter input through the main switch.
- The L298N 5 V output powers the ESP32-S3 and the HC-SR04.
- The buck converter, set to 5.0 V, powers the ESP32-CAM and the SG90 servo.
- Keep the two 5 V rails separate; tie every ground together.

## ESP32-CAM

- Powered from the buck converter 5 V rail on its 5 V pin.
- Flash LED on GPIO 4, toggled from the dashboard.
- Streams MJPEG on port 81 at `/stream`; falls back to the `RoverCam-AP`
  access point when the main Wi-Fi is unavailable.
