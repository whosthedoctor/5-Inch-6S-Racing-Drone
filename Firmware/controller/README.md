# Handheld Controller Firmware

ESP32 firmware for the handheld controller. One build, three modes, switched from the Serial Monitor (115200 baud).

| Command | Mode | LED (GPIO2) |
| --- | --- | --- |
| `drone` | ESP-NOW link to the drone receiver (V3 packet, 14 AUX channels) | solid |
| `sim` | Bluetooth gamepad "FPV_Controller" for desktop sims (calibrate in the sim) | slow blink |
| `web` | Bluetooth gamepad laid out for PROPWASH / browser sims | fast blink |

The mode is saved and survives power-off. Switching is blocked while armed or AUX1 is on.

Drone-mode commands: `arm`, `disarm`, `calibrate`, `aux1` to `aux14` (each toggles that channel).

## Sticks

| Axis | Pin | Direction |
| --- | --- | --- |
| Throttle | GPIO34 | +1 (spring-centred: centre = 0% in drone/sim, hover in web) |
| Yaw | GPIO33 | -1 |
| Roll | GPIO32 | -1 |
| Pitch | GPIO35 | +1 |

Deadzone 3200 (about 10% of travel). The joysticks are mounted upside down, which is why some directions are -1.

## Flashing

PlatformIO: open this folder, then Upload (or `pio run -t upload`). Close the Serial Monitor first.

`platformio.ini` pins Arduino core **3.1.1** (pioarduino 53.03.11), which is the core the original V3 firmware was built on. Drone mode didn't link to the receiver on Dec 30, 2026 because the switchable build sent a 42-byte packet and the receiver only accepts 40 bytes, the size the original V3 sends. With the packet back to 40 bytes, drone mode links (tested on hardware Dec 31, 2026).

## Restoring the old firmware

Back up before flashing anything new:

```
python3 -m esptool --port /dev/cu.usbserial-XXXX read_flash 0 0x400000 controller_backup.bin
```

Restore:

```
python3 -m esptool --port /dev/cu.usbserial-XXXX write_flash 0 controller_backup.bin
```
