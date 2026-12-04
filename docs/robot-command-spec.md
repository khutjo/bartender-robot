# Bartender robot: command protocol and HTML controller build spec

Version: 2026-12-04. Written for an agent that will build a single-page HTML controller for kk's bartender robot.

Source of truth (repo `khutjo/bartender-robot`):
- Mega firmware: `firmware/BartenderSystem/` on branch `claude/project-thread-fzpu1a` (PR #1, front-button version, the newest firmware). `main` holds the older demo snapshot, which has the same commands minus the button events.
- BLE bridge: `firmware/BartenderSystem/BartenderBridge/BartenderBridge.ino`
- Android app (the current controller, used as reference): `android/Bartender/app/src/main/java/com/kristel/bartender/` on branch `claude/project-thread-lrxrx0` (PR #2): `RobotBle.kt`, `RobotSession.kt`, `Pour.kt`, `Stations.kt`
- Menu: `menu/drinks.json`

If the firmware changes, re-check section 5 against `handleCommand()` in `BartenderSystem.ino` and the numbers in `config.h`.

---

## 1. System overview

```
HTML page ──Web Bluetooth (Nordic UART)──> ESP32-C3 "Bartender" ──I2C──> Arduino Mega 2560 + RAMPS 1.4
HTML page ──Web Serial (USB, 115200)───────────────────────────────────> Arduino Mega 2560 (same commands)
```

- The Mega runs everything: an XY gantry that carries the glass, 2 rotating gravity dispensers (3 taps each, taps T1 to T6), 4 servo optics (S1 to S4, one 50 ml shot per pull), 2 LED strips, a fan and a front push button.
- The ESP32-C3 is only a pipe. Bytes the page writes go to the Mega's serial input, and every line the Mega prints comes back as BLE notifications. USB and BLE are merged: both see the same output, and input from either one counts.
- The protocol is plain text, one command per line, case-insensitive. Output is human-readable log lines plus a few machine lines (`STATUS`, `DONE`, `ERR`, `EVENT`).

---

## 2. Transports

### 2.1 Bluetooth Low Energy (main path, Web Bluetooth)

| Item | Value |
|---|---|
| Device name | `Bartender` (in the advertising packet) |
| Service | Nordic UART Service `6e400001-b5a3-f393-e0a9-e50e24dcca9e` (UUID is only in the scan response, so filter by name and list the service in `optionalServices`) |
| RX characteristic (page writes) | `6e400002-b5a3-f393-e0a9-e50e24dcca9e`, write and write-without-response |
| TX characteristic (page gets notifications) | `6e400003-b5a3-f393-e0a9-e50e24dcca9e`, notify |
| Encoding | UTF-8 / ASCII text |
| Line ending to send | `\n` (a trailing `\r` is ignored) |
| Incoming framing | Notifications are cut at `\n` or at MTU-3 bytes, so a line can arrive in several pieces. Buffer the text and split on `\n`, then trim `\r`. |

Connect recipe (Chrome or Edge, desktop or Android, needs `https://` or `localhost`; Safari and iOS have no Web Bluetooth):

```js
const NUS = '6e400001-b5a3-f393-e0a9-e50e24dcca9e';
const RX  = '6e400002-b5a3-f393-e0a9-e50e24dcca9e'; // write
const TX  = '6e400003-b5a3-f393-e0a9-e50e24dcca9e'; // notify
const device = await navigator.bluetooth.requestDevice({
  filters: [{ namePrefix: 'Bartender' }], optionalServices: [NUS] });
const server = await device.gatt.connect();
const svc = await server.getPrimaryService(NUS);
const rx = await svc.getCharacteristic(RX);
const tx = await svc.getCharacteristic(TX);
await tx.startNotifications();
tx.addEventListener('characteristicvaluechanged', e => onBytes(new TextDecoder().decode(e.target.value)));
device.addEventListener('gattserverdisconnected', onDisconnected);
```

Sending: encode `cmd + '\n'`, write it in chunks of at most 20 bytes, one chunk at a time (await each `writeValueWithResponse`). Web Bluetooth does not report the MTU, so 20 is the safe size. Keep one write queue so two sends never interleave.

After a disconnect the bridge starts advertising again within about 0.3 s. Offer a Reconnect button (`device.gatt.connect()` again; no new chooser needed).

### 2.2 USB serial (bench use, Web Serial)

| Item | Value |
|---|---|
| Port | Arduino Mega 2560 USB |
| Baud | 115200, 8N1, no flow control |
| Line ending | `\n` |

Warning: opening the USB port resets the Mega (Arduino auto-reset). It then boots, runs a LED test, and homes every axis after about 4 s, then moves the gantry to the present position. Show a warning before connecting over USB: no glass near the dispensers. BLE does not reset the Mega.

The ESP32-C3's own USB port (115200) also forwards what is typed to the Mega and prints all traffic, which is handy for debugging the bridge.

---

## 3. Protocol rules (read this before building)

1. **One command at a time.** Commands are blocking. A drink (`MK`) takes about 30 to 90 s, homing about 20 s. Nothing else is parsed until the command finishes.
2. **Every command is framed by machine lines:**
   ```
   > MK S1 T2:150G                ← echo of the line received
   STATUS state=busy homed=1 x=1540 y=950 d=570 d2=570 last=MK S1 T2:150G
   ... log lines ...
   DONE MK S1 T2:150G             ← or: ERR <line> <first error line>
   STATUS state=ready homed=1 x=1540 y=950 d=570 d2=570 last=MK S1 T2:150G
   ```
   The command is finished when `DONE ` or `ERR ` arrives; the `STATUS` line right after it holds the new state.
3. **Any byte sent while a long command runs stops it** after the current step (MK drink, DEMO, chains, DL, SL, BURP). The bytes are swallowed, not run. So the page must keep a busy lock: while busy, only the Stop buttons (section 6) may send anything. Do not poll `ST` while busy, because that stops the drink.
4. **Short blocking commands** (`T`, `TG`, `SV`, `TC`, `LT`, `S`, `G`, `D`, `A`, `GT`, `GS`, `PR`, `H`) do not read input while they run (except `X`, see 6). Anything sent meanwhile waits in a 128-byte buffer and runs afterwards. Still, do not queue commands: wait for `DONE`/`ERR`.
5. **`ST` is special** only when the robot is not busy: the robot echoes `> ST` and prints one `STATUS` line, nothing else (no busy line, no DONE). Use it to refresh state after connecting and when the page has had no news for a while.
6. **Case**: commands are upper-cased by the firmware, so `mk s1 t2` works. The page should still send upper case.
7. **Unknown command**: the firmware prints the help text and then `DONE <line>`. The page should validate before sending (section 5 gives every range), because the firmware does not say "unknown command".
8. **ERR detection**: the firmware marks a command `ERR` if any output line starts with `ERROR`, or contains `FAILED` or `stopped`. So a drink stopped on purpose ends in `ERR ... MK stopped by user ...` and then `state=error`. Treat `state=error` as "last command did not finish normally", not as a fault that needs a reset.
9. **Idle**: after 60 s with no command the robot goes idle by itself: motors off (positions kept), LEDs breathe purple, and it prints `idle: motors off (no command for IDLE_TIMEOUT_MS)` then `STATUS state=idle ...`. Any next command wakes it; nothing special is needed.
10. Max line length: keep lines under 120 characters (Mega input buffer is 128 bytes).

### 3.1 STATUS line

```
STATUS state=<busy|ready|idle|error> homed=<0|1> x=<steps> y=<steps> d=<steps> d2=<steps> last=<last command line>
```
- `x`, `y`: gantry position in full steps. `d`: dispenser 1 position, `d2`: dispenser 2 position (steps from home).
- Dispenser slot from position: 50 = first slot, 570 = second, 1110 = third. Dispenser 1 slots are taps T1/T2/T3, dispenser 2 slots are T4/T5/T6. Anything else = between slots.
- `last=` is everything after `last=` to the end of the line (may contain spaces, may be empty).
- Regex: `^STATUS state=(\w+) homed=(\d) x=(-?\d+) y=(-?\d+) d=(-?\d+)(?: d2=(-?\d+))? last=(.*)$`

### 3.2 Other machine lines

| Line | Meaning |
|---|---|
| `> <line>` | Echo: the robot received this command |
| `DONE <line>` | Command finished normally |
| `ERR <line> <text>` | Command finished with an error, `<text>` = first error line (cut at 47 chars) |
| `MK step i/n: tap t at x,y dispenser u d=pos pour ms ms` | Drink step i started (tap). Regex: `MK step (\d+)/(\d+):.*?(?:pour\|hold) (\d+) ms` |
| `MK step i/n: servo s at x,y hold ms ms, b burps` | Drink step i started (optic) |
| `EVENT SKIP T4 2310` / `EVENT SKIP S1 900` | Front button cut that step short; number = ms it actually poured/held |
| `EVENT ABORT` | Long press on the front button: drink aborted, glass goes to the front |
| `EVENT DEMO` | Triple press on the front button started the demo show (no app involved) |
| `MK done, presenting` | All steps poured, gantry going to the present spot |
| `MK stopped ...` | Drink stopped early (by input, button, or a failed move) |
| `DEMO: ...`, `DEMO i/n: gantry x,y`, `DEMO done`, `DEMO stopped ...` | Demo show progress |
| `idle: motors off...` | Robot went idle |
| `*** STOP: motors off. Send H to home again. ***` | `X` stopped a move; robot is no longer homed |
| `=== Bartender boot ===` | The Mega restarted (USB opened, power dip, reset). It will home again by itself. |
| `boot: reset cause = BROWN-OUT ...` | Power problem; show it to the user |
| `ERROR: ...` | Validation or hardware error (bad argument, endstop hit, no route) |
| `Nothing moved` | A move/drink line was rejected before anything moved |

All other lines are log text: show them in a log panel.

---

## 4. Machine layout (numbers from `config.h`)

| Item | Value |
|---|---|
| Gantry X range | 0 to 1600 full steps |
| Gantry Y range | 0 to 1650 full steps |
| Dispenser slots (both dispensers) | 50, 570, 1110 steps (slot 1, 2, 3) |
| Tap stations T1-T3 (dispenser 1) | gantry 560, 600 |
| Tap stations T4-T6 (dispenser 2) | gantry 1100, 650 |
| Optic stations S1, S2, S3, S4 | gantry (1540,1440), (1070,1440), (540,1440), (50,1440) |
| Present / ready spot | 1540, 950 |
| Keep-out zones (glass can't pass under a dispenser) | dispenser 1 x 0-630, y 0-550; dispenser 2 x 620-1170, y 0-600; plus 30 steps margin |
| After homing | every dispenser parks at slot 2 (570) |

`MK`, `GT`, `GS`, `PR`, `DEMO` route around the keep-out zones. `G`, `A` and the `C...` chains go in a straight line and ignore them (a manual jog), so the page must warn before sending those with a glass on the gantry.

---

## 5. Command reference

Notation: `n` = integer, `[..]` = optional. "Needs home" = homes everything first if not homed (adds about 20 s).

### 5.1 Everyday commands (put these on the main screen)

| Command | Args / ranges | What it does | Duration | Notes |
|---|---|---|---|---|
| `MK <steps>` | 1 to 10 steps, see 5.2 | Make a drink: visits each station in order, pours, then goes to the present spot with an orange LED chase | 30-90 s | Needs home. Any input = stop after current step. Front button: press = next ingredient, hold 1.5 s = abort |
| `MK` | none | Repeat the last drink | same | `ERROR: no previous drink...` if none since boot |
| `ST` | none | Print one STATUS line | instant | Only when not busy (rule 5) |
| `H` | none | Home all axes (D1, D2, X, Y), park dispensers at slot 2, go to present spot | ~20 s | Homing is not routed: no glass near the dispensers |
| `PR` | none | Gantry to the present spot | few s | Needs home |
| `DEMO` | none | Light show: rainbow LEDs, dispensers turn, gantry tours 7 points, back to present. No liquid. | ~30 s | Needs home. Any input or a button press stops it after the current move |
| `IDLE` | none | Motors off, taps off, servos off, LEDs breathe purple | instant | Positions kept |
| `OFF` | none | Motors off, taps off, servos off, LEDs off | instant | Prints status after |
| `TC` | none | Close all 6 taps (each runs its close motion) | a few s | Use after a power loss or if a tap leaks |
| `X` | none | Emergency stop of a move or homing: motors off at once | instant | See section 6 |

### 5.2 `MK` step syntax

Steps are separated by spaces and/or commas. Max 10 steps (`DRINK_MAX_STEPS`).

| Step | Meaning | Range | Default |
|---|---|---|---|
| `S<n>` | Optic n: pull, hold, release (one 50 ml shot) | n 1..4 | hold 4000 ms, 3 burps |
| `S<n>:<ms>` | Optic with hold time | ms 0..60000 | |
| `S<n>:<ms>:<burps>` | Optic with hold and burp strokes after it | burps 0..20 | |
| `T<n>` | Tap n open for the default time | n 1..6 | 2000 ms |
| `T<n>:<ms>` | Tap n open for ms | ms 0..60000 (minimum real hold 500) | |
| `T<n>:<g>G` | Tap n pours g grams (≈ ml) | g > 0, result must be ≤ 60000 ms | |

Examples: `MK S1 T1:150G` (gin and tonic), `MK S2 T6:15G T3:140G` (Moscow mule), `MK S1 S1 T2:4000`.

Grams to time, done by the firmware: `ms = (g - offset[n]) / rate[n] * 1000`, minimum 0, then the tap holds at least 500 ms.

| Tap | T1 | T2 | T3 | T4 | T5 | T6 |
|---|---|---|---|---|---|---|
| rate g/s | 11.67 | 10.42 | 8.75 | 6.67 | 13.75 | 8.75 |
| offset g | 15.4 | -0.7 | 1.7 | 0.7 | -2.0 | -1.3 |

The page can show an expected duration with the same formula. For optic steps expect about 1 s settle + 0.6 s + hold + 0.6 s + burps (3 × ~0.8 s) + 1 s refill.

Errors (all print `Nothing moved`, nothing happens): `ERROR: step k '<tok>': use S1..S4 (servo) or T1..T6 (tap)`, `... number must be 1..N`, `... time must be 0..60000 ms`, `... grams only for taps, more than 0, e.g. T1:30G`, `... burps only for servos, 0..20`, `ERROR: more than 10 steps`, `ERROR: no steps`.

### 5.3 Single actuators (setup / maintenance screen)

| Command | Args / ranges | What it does |
|---|---|---|
| `T n [ms]` | n 1..6, ms 0..60000 (default 1000) | Open tap n, hold, close. No gantry or dispenser move: the glass must already be there |
| `TG n g` | n 1..6, g > 0 (decimals allowed) | Pour g grams from tap n (prints `T1: 30.0 g = 1251 ms`). No move |
| `SV n` | n 1..4 | Optic servo test cycle: forward, pause, reverse, disable |
| `SV n ms` | n 1..4, ms -60000..60000 | Spin servo forward (ms > 0) or reverse (ms < 0) for ms, then disable |
| `BURP n [count] [ms]` | n 1..4, count 1..20 (3), ms 10..5000 (250) | Pump the optic n count times. Input stops it |
| `GT n` | n 1..6 | Go to tap n's station (gantry + turn its dispenser), no pour. Needs home |
| `GS n` | n 1..4 | Go to optic n's station, no pour. Needs home |
| `LT` (or `L`) | none | LED test: red, green, blue, white, then idle colour |

### 5.4 Manual motion (advanced / jog screen; straight lines, keep-out ignored)

| Command | Args / ranges | What it does |
|---|---|---|
| `G x y` | x 0..1600, y 0..1650 | Move gantry to x,y |
| `D n` | n 1..6 (slot = tap number) | Turn the dispenser that owns slot n to it (1-3 = dispenser 1, 4-6 = dispenser 2) |
| `A x y n` | as above | Gantry and that dispenser together |
| `CG x y, x y, ...` | up to 32 moves | Chain of gantry moves, 0.5 s between moves |
| `CD n, n, ...` | | Chain of dispenser moves |
| `CA x y n, ...` | | Chain of combined moves. Prefixes can be mixed: `CG 1 2, CD 3, CA 5 6 1` |

These need the robot homed already (`ERROR: home first (H)` otherwise; they do not home by themselves). Any input stops a chain after the current move. Errors: `ERROR: move k (x, y) outside 0..1600 x 0..1650`, `ERROR: move k: slot s, must be 1..6`, `ERROR: use CG, CD or CA for more than one move`. A target inside a keep-out zone prints `note: target is under a dispenser (manual move, keep-out ignored) - no glass!`.

### 5.5 Diagnostics (advanced screen, text output only)

| Command | What it prints |
|---|---|
| `P` | Per axis: `X: pos=1540 / 1600  homed=yes  switch=open` (axes X, Y, D1, D2), then `Dispenser u at slot n` |
| `S` | Watches the 5 endstop switches for 15 s and prints every change (press them by hand). Any input ends it |
| `KZ` | Keep-out zone settings |
| `PATH x y` | Route the gantry would take to x,y (no move) |
| `DL [cycles] [ms]` | Test loop: every tap 1-6 at its station, pour ms (default 2000). cycles 0 or none = forever. Pours liquid! Any input stops |
| `SL [cycles] [ms]` | Test loop: every optic 1-4 at its station, hold ms (default 4000). Pours liquid! Any input stops |
| `?` | Help text (any unknown line does the same) |

Every command except `ST`, `T`, `TG`, `SV`, `TC`, `BURP`, `LT`, `KZ`, `PATH`, `IDLE`, `SL` also prints the `P` status block at the end.

---

## 6. Stopping and safety

| Need | How | Effect |
|---|---|---|
| Stop a drink after the current ingredient | Send any line, e.g. `ST` | Tap closes / optic finishes, `MK stopped by user after step i/n (taps closed, servos off)`, glass goes to the present spot, `ERR`. A tap pour in progress is NOT cut short by input |
| Skip the current ingredient | Front button, short press (only on the robot) | `EVENT SKIP Tn ms`, drink goes on with the next step |
| Abort the drink | Front button held 1.5 s | `EVENT ABORT`, taps closed, glass to the present spot |
| Emergency stop a move or homing | Send `X` (upper case X as the first byte) | Motors off at once mid-move, `*** STOP ... ***`, robot is **not homed** any more; the next drink homes first. During a drink the drink stops, too |
| Stop the demo | Send any line, or press the front button | `DEMO stopped by user`, then it parks |
| Everything off | `OFF` (when not busy) | Motors, taps, servos and LEDs off |

Rules for the page:
- A red STOP button that is always enabled while connected. It sends `X`. During a drink also offer "Stop after this ingredient" (sends `ST`).
- `X` is only read during a motor move. During a tap pour or optic hold it is read at the end of that step (it then acts as "stop after step").
- After `X` or `OFF`, show "Not homed: Home" and require `H` (or let the next `MK` home by itself).
- Show a "place a glass" confirmation before `MK` (the app does this). Show "remove the glass / keep clear of the dispensers" before `H`, `G`, `A`, chains, and USB connect.
- Pours are real liquid: put `T`, `TG`, `DL`, `SL`, `SV`, `BURP` behind an "Advanced" toggle.
- If the link drops mid-drink the robot keeps going. On reconnect, send `ST` only after waiting for silence (no lines for 3 s) or show "robot may still be pouring".
- `=== Bartender boot ===` mid-session means the Mega reset (often a power dip). Show a banner; it re-homes by itself.

---

## 7. Drink menu and building `MK` lines

### 7.1 Slots, stations and liquids

`menu/drinks.json` uses slot ids. Default load-out (Android `Stations.kt`; the app lets the user change it, store it in `localStorage` in the page):

| Slot | Liquid | Station | Kind |
|---|---|---|---|
| L1 | Gin (Strettons) | S1 | optic, 50 ml per pull |
| L2 | Vodka (Skyy) | S2 | optic |
| L3 | White rum (Bacardi) | S3 | optic |
| L4 | Brandy (Klipdrift) | S4 | optic |
| M1 | Tonic water | T1 | tap, dispenser 1 |
| M2 | Cola | T2 | tap, dispenser 1 |
| M3 | Ginger beer (Stoney) | T3 | tap, dispenser 1 |
| M4 | Cranberry juice | T4 | tap, dispenser 2 |
| M5 | Orange juice | T5 | tap, dispenser 2 |
| M6 | Lime cordial | T6 | tap, dispenser 2 |

### 7.2 drinks.json shape

```json
{ "units": "ml",
  "slots":  [ { "id": "L1", "type": "spirit", "name": "Gin", "fixed": true }, ... ],
  "drinks": [ { "id": 1, "key": "gin_tonic", "name": "Gin & Tonic", "group": "Gin",
                "pour": { "L1": 50, "M1": 150 }, "image": "drink_gin_tonic" }, ... ] }
```
`pour` keys are in pour order (spirits and lime cordial first, juices, fizzy last). 20 drinks, groups: Gin, Vodka, Rum, Brandy, House, Alcohol-free. Images: `menu/drink-cutouts/<image>.png` in the project files (transparent PNGs).

### 7.3 Recipe to MK (same as the Android app's `DrinkCommand.build`)

For each `slot: ml` in `pour` order, skip ml ≤ 0:
- Optic (S): `shots = max(1, round(ml / 50))`, add `S<n>` once per shot.
- Tap (T): add `T<n>:<grams>G`, grams = `max(1, ml + tapOffset[n])` (tapOffset is a per-tap user correction, default 0, range -50..50).
- Fail if a slot's liquid is not loaded on any station, or if there are more than 10 steps.
- Sizes (optional, as in the app): spirits never scale; mixers × 0.5 (Small), 0.75 (Medium), 1.0 (Large), minimum 5 ml.

Examples with the default load-out:

| Drink | MK line |
|---|---|
| Gin & Tonic | `MK S1 T1:150G` |
| Cranberry G&T | `MK S1 T4:40G T1:110G` |
| Moscow Mule | `MK S2 T6:15G T3:140G` |
| Rum Punch | `MK S3 T6:15G T5:70G T4:50G` |
| Robot Punch | `MK S2 S3 T6:15G T5:80G T4:70G` |
| Sunset Cooler | `MK T5:120G T4:70G` |

---

## 8. Suggested page design (for the building agent)

Single `index.html`, no build step, vanilla JS (or one small library), works offline once loaded. White background, black text, big touch targets (used outdoors on a tablet).

1. **Header**: connect buttons (Bluetooth, USB), connection state, robot state chip from `STATUS` (`ready` green, `busy` amber, `idle` purple, `error` red, `homed` yes/no, x/y/d/d2), always-on red STOP (`X`).
2. **Drinks tab**: cards from `drinks.json` (name, image, ingredients). Disabled if a liquid isn't loaded. Tap → size choice → "Place a glass" confirm → send MK line.
3. **Pour overlay** while a drink runs: step list from the MK line, highlight from `MK step i/n` lines, progress bar per step from its `pour`/`hold` ms, mark skipped steps from `EVENT SKIP`, end on `MK done` / `MK stopped` / `EVENT ABORT` / `ERR`. Buttons: "Stop after this ingredient" (`ST`), STOP (`X`).
4. **Custom drink tab**: pick up to 2 spirit shots and mixers in ml, preview the MK line, send it.
5. **Control tab**: Home, Present, Demo, Idle, Close taps, LED test, Motors off, Status.
6. **Setup tab** (behind an Advanced switch): station load-out (which liquid on S1-S4, T1-T6), tap offsets, single tap pour (`T`, `TG`), optic test (`SV`, `BURP`), go-to station (`GT`, `GS`), jog (`G`, `D`, `A` with x/y sliders 0-1600 / 0-1650 and the keep-out warning), diagnostics (`P`, `S`, `KZ`, `PATH`).
7. **Log panel**: every line with time and direction (`>` sent, `<` received), a typed-command box (validated against section 5, but allow raw send in Advanced), Clear, Copy.

### 8.1 Client state machine

```
disconnected → connecting → connected/unknown --(send ST, get STATUS)--> ready|idle|error
ready/idle/error --send cmd--> waitingEcho --"> cmd"--> busy --"DONE"/"ERR"--> (next STATUS) ready/error
busy: only X and "stop after step" allowed; everything else disabled
any state: "=== Bartender boot ===" → busy(booting) until the STATUS after homing
lost link while busy → "unknown, may still be running"
```
- Timeouts: no line for 120 s while busy → show "no word from the robot" (a single pour is at most 60 s).
- Lines arrive split: always buffer and split on `\n`.
- Write a small `RobotLink` class with `connectBle()`, `connectUsb()`, `send(line)`, `onLine(cb)`, `onState(cb)` so both transports share the parser.

---

## 9. Example sessions

Connect, check, make a drink:
```
→ ST
← STATUS state=ready homed=1 x=1540 y=950 d=570 d2=570 last=
→ MK S1 T1:150G
← > MK S1 T1:150G
← STATUS state=busy homed=1 x=1540 y=950 d=570 d2=570 last=MK S1 T1:150G
←   T1: 150.0 g = 11534 ms
← MK: 2 steps. Any key stops after the current step, X stops a move.
← MK: button press = next ingredient, long press = abort
← MK step 1/2: servo 1 at 1540,1440 hold 4000 ms, 3 burps
← ... Servo 1: forward / reverse / burp lines ...
← MK step 2/2: tap 1 at 560,600 dispenser 1 d=50 pour 11534 ms
← Tap 1: open
← Tap 1: close
← MK done, presenting
← Present position: gantry 1540,950
← X: pos=1540 / 1600  homed=yes  switch=open   (P block: X, Y, D1, D2)
← DONE MK S1 T1:150G
← STATUS state=ready homed=1 x=1540 y=950 d=50 d2=570 last=MK S1 T1:150G
```

Bad argument:
```
→ T 9
← > T 9
← STATUS state=busy ...
← ERROR: T n [ms], n = 1..6
← ERR T 9 ERROR: T n [ms], n = 1..6
← STATUS state=error ...
```

---

## 10. Gaps and assumptions

- The button features (`EVENT SKIP`, `EVENT ABORT`, `EVENT DEMO`) are in PR #1, not on `main`. Older firmware prints `EVENT BUTTON n` instead and has no skip/abort.
- Tap rates and offsets come from kk's pour log of 2026-11-28 and may be re-measured; the page should read them from one constants block.
- Keep-out rectangles are first guesses, not measured corners.
- The firmware has no command to read the load-out, rates or positions; the page keeps its own copy of those constants.
- There is no Wi-Fi path in the current firmware (`WIFI_ENABLED` is off); BLE and USB only.
