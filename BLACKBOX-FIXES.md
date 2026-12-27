# Blackbox Fixes

What the Oct 12–17, 2026 tethered-hover logs show, and how to fix each problem in order. Read with [TUNING.md](TUNING.md). **Do the fixes in this order. Don't change PIDs until step 5.**

Logs analysed: `FC dataflash (2), (4), (5), (6), (8).csv`, about 112 s of flying total. Betaflight 4.5.2 on an HGLRC F405 V2, Angle mode, `motor_output_limit = 50`, throttle limit 70%. Logs (1), (3) and (7) are idle only.

## What the logs show

| # | Problem | Evidence | Cause |
|---|---|---|---|
| 1 | **Constant yaw twist** | With the yaw stick centred, Motors 2 + 3 ran harder than 1 + 4 in 4 of 5 logs (log 8: ~640 vs ~420, about 50% more). Yaw I-term stuck at −33 to −117 the whole time. | Mechanical: a motor tilted or an arm twisted, a prop on the wrong motor, or a damaged or mismatched prop. |
| 2 | **Slightly tail-heavy** | Pitch I-term positive in every log (+7 to +85). In log 2 the rear motors (1, 3) averaged ~470 vs ~310 for the front. | Centre of gravity is behind the middle of the motors. |
| 3 | **Hitting the 50% output cap** | Motors sat at the cap 3–11% of the time in logs 5, 6 and 8. Yaw PID sum hit its limit 2–3% of the time. | The cap is doing its job, but it leaves little headroom. Problem 1 eats some of it too. |
| 4 | **Slow wobble** | Roll/pitch wobble at 2–5 Hz, about 10–25 °/s. | Probably the tether pulling, maybe Angle mode. Unknown until there's an untethered log. |
| ✅ | Noise and filters | Motor noise at ~180–190 Hz (matches motor speed) is cut 5–10× by the filters. All 4 motors sent RPM data with no dropouts. | **Fine. Don't touch the filters.** RPM filtering is already working, so the ESCs already run RPM-telemetry firmware. |
| ✅ | Battery | 23.7 V → 22.2 V under load, peak ~19.5 A. | Fine for 6S. |

Betaflight motor numbers (Quad X, seen from above): **1 = rear right, 2 = front right, 3 = rear left, 4 = front left.**

## Step 1: Fix the yaw twist (props off, bench)

1. **Props.** All 4 must be the same brand and model. 2 should be CW and 2 CCW, each on the correct motor. Check the **Motors** tab picture to see which way each motor should spin. Look for nicks, cracks or bent tips. If you're unsure, put on a fresh set.
2. **Motor tilt.** Put the drone on a flat table. Look along each arm at eye level: every motor bell should sit **flat and level**, not leaning sideways. Put a straight edge (ruler) across the top of motors 2 and 3, then 1 and 4. Both should sit flat.
3. **Arm twist.** Printed PET-CF arms and the Kevlar cords can let an arm rotate a little. Hold the body and gently try to twist each arm. If one moves, re-tension its cord and retighten its bolts. If an arm is already twisted, reprint it.
4. **Motors.** Spin each motor by hand. All 4 should feel equally smooth, with no grinding or notchy spots and no wobble in the bell. In the **Motors** tab (props off, battery on), raise each motor to the same slider value. The RPMs should be within a few % of each other.
5. Re-check every motor screw. If a screw is too long it can touch the windings.

**How you know it's fixed:** in the next log, with the yaw stick centred, the yaw I-term stays near 0 (under about ±30), and motors 2+3 vs 1+4 are within about 10%.

## Step 2: Move the CG forward

1. Slide the battery **forward** on its strap, about 1 cm at a time.
2. Balance check: hold the drone with a fingertip under the front arm screws and another under the rear arm screws. It should hang level, not tip back.

**Fixed when:** the pitch I-term in the next log sits near 0.

## Step 3: Failsafe + more headroom (desk, props off)

1. **Failsafe** tab → Stage 2 = **Drop**. Arm with props off, switch the transmitter off: the motors must stop.
2. **CLI** tab: paste the **First-flight settings** block from [TUNING.md](TUNING.md) (failsafe Drop, `angle_limit = 35`, `motor_output_limit = 50`, Actual rates 70 / 400 / 0.30 on all axes). Leave the 70% throttle limit as it is for now. Raise the output limit to 70 only after a clean first hover.
3. **Modes** tab: Angle on AUX1, same range as Arm.

## Step 4: Untethered test flight

1. **Blackbox** tab → **Erase flash** first, so the new log has room. Old logs are already saved in Claude and your Downloads.
2. After simulator practice: open field, calm day, no tether, line of sight, no goggles. **Hover at knee height for about 10 s, then land.**
3. Touch every motor. Warm is OK, too hot to hold is not. Check that nothing is loose.
4. If it was clean, set `motor_output_limit = 70` and fly again: gentle throttle up/down, small rolls and pitches, 30–60 s.
5. Blackbox tab → **Save flash to file** and send it to me.

That log shows whether steps 1–2 worked and whether the slow wobble was the tether.

## Step 5: Only then tune

- **If the wobble is gone untethered:** set `motor_output_limit = 100` and follow TUNING.md Session 2 and 3.
- **If the 2–5 Hz wobble is still there in Angle mode:** fly the same test in **Acro** mode. If Acro is smooth, the wobble comes from Angle mode. In the PID Tuning tab, lower the Angle **Strength** (Level P, currently 50) by 10 and test again. If Acro wobbles too, it's a PID issue: follow TUNING.md Session 3.

## Settings already in place (don't redo)

From the log headers: `dshot_bidir = ON`, `motor_poles = 14`, `debug_mode = GYRO_SCALED`, RPM filter (3 harmonics), dynamic notch 100–600 Hz. TUNING.md Session 1 steps 1–4 were already done back in October. Still worth confirming once in the Motors tab that RPM error is under ~1%.

## Log
| Date | Fix done | Result in next log |
|---|---|---|
| | | |
