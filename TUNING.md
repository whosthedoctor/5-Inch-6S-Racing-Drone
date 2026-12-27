# PID Tuning Guide

How to tune this drone in Betaflight. It's written for this build: a **3D-printed PET-CF frame with Kevlar-cord arms**, 6S, and a **SpeedyBee BLS 55A 4-in-1 ESC**.

**Take the props off for everything done at the desk.**

## Why this frame is different
A printed PET-CF frame flexes more than a carbon frame, so its resonance is lower (expected roughly **80–250 Hz**, compared with 300 Hz+ on carbon). That vibration gets into the gyro, and the D term amplifies it, which heats the motors. 6S makes the motors react faster too. So the filtering comes first, then the tune, and the final Damping will probably be lower than what people run on carbon frames.

Before starting, tighten every Kevlar cord and bolt. **Retune after reprinting an arm or re-tensioning a cord**, because that moves the frame's resonance.

## First-flight settings (Dec 26, 2026)

You've never flown FPV, so the first flights use gentler settings. Paste in the **CLI** tab:

```
set failsafe_procedure = DROP
set angle_limit = 35
set motor_output_limit = 50
set rates_type = ACTUAL
set roll_rc_rate = 7
set pitch_rc_rate = 7
set yaw_rc_rate = 7
set roll_srate = 40
set pitch_srate = 40
set yaw_srate = 40
set roll_expo = 30
set pitch_expo = 30
set yaw_expo = 30
save
```

- **Failsafe Drop:** if the link is lost, the motors cut.
- **angle_limit 35:** Angle mode tilts 35° at most (default 60°).
- **motor_output_limit 50:** stays at 50 until a clean hover. Then 70, then 100 after a clean untethered flight.
- **Rates (Actual), all axes centre 70°/s, max 400°/s, expo 0.30.** The October logs had yaw at centre 600 / max 670, far too twitchy. Use the same rates in the simulator.
- **Modes** tab: put **Angle** on AUX1 with the same range as Arm, so it's always in Angle when armed.

Run `diff all` first and check nothing changed since the October logs.

## Step 0: Check the ESC firmware
1. Quit Betaflight Configurator. Only one program can use the USB port at a time.
2. Plug the flight controller into the computer with USB, **then plug in the battery**. The ESCs don't power on from USB.
3. In Chrome, go to **esc-configurator.com** → Select Serial Port → Connect → **Read Settings**.
4. The header of each of the 4 ESC cards shows the firmware:
   - **BLHeli_S (J-H-40)**: stock firmware. Flash Bluejay before turning on RPM filtering.
   - **Bluejay** + a version: already done.

If Read Settings gets no response, the battery usually isn't plugged in or Betaflight is still open. If the flight controller has Bluetooth, the SpeedyBee app can read the ESCs too.

## Session 1: Setup (desk, props off)
1. **Flash Bluejay** (only if Step 0 showed BLHeli_S): in ESC Configurator, click Flash All → **Bluejay**, latest version, **48 kHz**. Wait until all 4 finish. Then set **Motor Timing: High** (if your version has it) and **Demag Compensation: High**, and click **Write Setup**.
2. **Count the motor magnets** inside the bell (most 5" motors have **14**).
3. In the Betaflight **CLI** tab (change 14 if your count is different):
   ```
   set dshot_bidir = ON
   set motor_poles = 14
   set debug_mode = GYRO_SCALED
   set motor_output_limit = 50
   save
   ```
   `motor_output_limit` stays at 50 for the first flights. Go to 70 after a clean hover, and to 100 only after a clean untethered flight.
4. **Check the RPM readout:** in the **Motors** tab, enable motor control and nudge each slider up a little. Each motor should show an RPM and an error % close to 0 (under ~1%). No RPM means the Bluejay flash or `dshot_bidir` didn't take.
5. **Blackbox** tab: Onboard Flash (or SD card), rate **1/2**, erase the flash.
6. **Failsafe** tab: set Stage 2 to **Drop**. Arm with the props off, turn off the transmitter, and check that the motors stop.

## Building up to the tuning flights
The last untethered flight was the Sep 29 vibration flyaway, so build up to it:
1. Practise in the simulator first (Angle mode, 30 s hovers, disarm reflex). Then open field, no tether, line of sight, no goggles: **hover at knee height for about 10 s, then land.** Check that the motors aren't hot and nothing came loose.
2. Next flight: small throttle punches and gentle rolls.
3. If it's clean, set `motor_output_limit = 70`, then 100 after another clean flight, and move on.

## Session 2: Find the frame's noise
1. Fly 60 s: hover for 5 s, slowly raise the throttle from low to full and back down 3 times, then a few rolls and flips. Land.
2. Blackbox tab → **Save flash to file**. Open it at **blackbox.betaflight.com** → Analyser.
3. Find the tall hump in the noise spectrum that isn't motor noise. That's the frame.
4. Set the dynamic notch's lower limit about **20 Hz below** that hump. For a hump at 140 Hz:
   ```
   set dyn_notch_min_hz = 120
   save
   ```
5. Leave the gyro/D-term lowpass filters at default (or slightly heavier). Don't reduce filtering the way carbon builds do.

## Session 3: Tuning (one change per battery)
1. **PID Tuning** tab: **Master Multiplier 0.8**, other sliders at default. Save.
2. Fly the same test every pack: hover, punch to full for 1 s, chop the throttle to zero, then 2 rolls and 2 flips on each axis. Land after 60 s and **touch every motor**.
3. Change **one** slider by **0.1** based on what you saw:

| What you see | Change |
|---|---|
| Motors too hot to hold | **Damping −0.1** (stop and fix this first) |
| Shaky wobble when you chop the throttle or drop | Damping +0.1 |
| Bounces back after a flip stops | Damping +0.1 |
| Feels mushy or slow | Tracking +0.1 |
| Fast buzzing or twitching | Tracking −0.1 |
| Slowly drifts off angle in turns | Drift-Wobble +0.1 |
| Locked in, motors warm, no wobble | Done. Save it |

Keep each change only if the next flight is better. Hot motors mean too much D or not enough filtering. Back it off before something burns, because the coated, unenclosed ESC doesn't take repeated heat well either.

The conformal coating barely changes the tune, so rain doesn't need a separate tune.

## Log
| Date | Change | Result |
|---|---|---|
| | | |
