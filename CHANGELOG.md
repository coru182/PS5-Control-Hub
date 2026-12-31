# Changelog

**English** · [Español](CHANGELOG.es.md)

## v0.29.1 (probe only)

- **v0.29 works on firmware 14.42** (issue #10: keyboard, mouse and the virtual controller).
- `ps5-control-hub-fwprobe.elf` said every library was missing: it opened them with flags the SDK refuses. Fixed. Control Hub itself is unchanged.

## v0.29: Redragon mouse fix, firmware 14.xx probe

- **Redragon K1NG M724 (`04d9:fc7a`) and mice like it** (issue #9): they send 16-bit X/Y in bytes 2-5, which Control Hub read either as boot X/Y (left/right moved the camera up/down) or as the Razer layout, flipping between the two. That layout is now known for this mouse and detected for others, so the axes are right, moves aren't clamped and the false R3 presses (the X byte read as the wheel) are gone.
- **Firmware 14.xx:** the v0.28 release on GitHub was built by the release workflow with an older SDK, so it never had 14.xx support. The workflow now builds the Payload SDK from the commit that adds 14.23–14.42.
- **New `ps5-control-hub-fwprobe.elf`** (issue #12): a tiny test payload that imports nothing and checks that every system function Control Hub uses exists on your firmware. It shows a notification and writes `/data/ps5-control-hub-fwprobe.txt`. If Control Hub won't start on your firmware, send it to elfldr and post that file.

## v0.28: firmware 14.xx

- **Firmware 14.00 to 14.42 supported** (issue #10). Up to v0.27 Control Hub was built with a Payload SDK that stopped at 13.60, so on 14.xx it quit before doing anything and the icon stayed on a black screen. It's now built with the December 2026 SDK, which adds 14.00–14.42. **Not tested on a 14.xx console yet.**
- **The home-screen icon now tells you if Control Hub didn't start** within 20 seconds, instead of a silent black screen. Close it with the PS button.
- Building: `build_wsl.sh` warns if your Payload SDK is too old for 14.xx.
- Still the same requirements: elfldr and kstuff for your firmware. etaHEN isn't needed; without it, `/data/etaHEN/payloads/` does nothing, so open the icon or send the ELF to elfldr.

## v0.27: GTA VI gear finder (test, read only)

- New page **http://PS5-IP:8099/gearscan**: records the GTA VI car you're driving (a snapshot every 250 ms, with what Control Hub sent: throttle, brake, steering and the wheel's H-shifter gear), so we can find where the game keeps its gear, revs and throttle. That's step one toward a real manual gearbox for H-shifters like the TH8A.
- **Read only:** nothing is written into the game, and it only records while you're in a vehicle on GTA VI v01.002.001. Start, Stop and Download buttons on the page; the file is `/data/ps5-control-hub/gearscan.bin` (up to 64 MB, about 16 minutes of driving).
- `tools/gearscan_analyze.py` ranks the likely gear, rpm, throttle, brake and steering spots in a recording.

## v0.26: the switch combo turns the DualSense off too

- **Holding Create + Options to go back to the wheel now also turns the DualSense off**, whether or not *Switch … by itself* is ticked. No more holding the DualSense's PS button for 10 seconds. If Control Hub doesn't know the DualSense (it was on before Control Hub started), a notification says to turn it off by hand once; after that it's known.

## v0.25: switch combo on the wheel

- **Hold Create (Share) + Options on the wheel or controller for 1 second** to switch between Control Hub and your real DualSense, both ways. It works whether or not the automatic switch setting is on, and the two buttons aren't passed to the game while both are held (one alone works as usual).
  - Control Hub playing → it pauses (like F6); turn the DualSense on with its PS button and play.
  - Paused → Control Hub comes back. With *Switch … by itself* on, it also turns the DualSense off; without it, turn the DualSense off yourself if the game doesn't respond.
- PC tests of the combo timing. **Not tested on console yet.**

## v0.24: switch between the wheel and the DualSense without a keyboard

- The General setting is now ***Switch between the wheel or controller and my DualSense by itself*** (still a test, off by default). It works both ways:
  - **Use the wheel (or controller):** Control Hub turns your DualSense off, as in v0.22.
  - **Press the DualSense's PS button:** it turns back on and Control Hub pauses by itself (like F6), so the game uses the DualSense. No keyboard needed.
  - **Press a wheel button or the gas pedal:** Control Hub comes back and turns the DualSense off again. Steering alone doesn't count, and for the first 1.5 s after the switch the wheel is ignored, so it doesn't bounce back.
- Why not both at once: a PS5 game reads one controller per player, and while the real DualSense is on it's that one. Switching automatically is what the PS5 allows.
- PC tests of the switching rules. **Not tested on console yet.**

## v0.23: keyboard and mouse from a PC, over the network

- **Play with a PC's keyboard and mouse, nothing plugged into the PS5.** Turn on *Keyboard and mouse from a PC* under General, then open `http://PS5-IP:8099/play` in Chrome or Edge on the PC and click. The page goes full screen and sends every key and mouse move to Control Hub over a WebSocket (port 8100), which treats them like a USB keyboard and mouse: profiles, F-keys, GTA VI 1:1 aim. Hold Esc to get the mouse back. Off by default, because anyone on your network could use it; one PC at a time. ([#8](https://github.com/coru182/PS5-Control-Hub/issues/8))
- **The PS5's "keyboard/mouse disconnected" message is explained.** When Control Hub takes them, the PS5 says they were disconnected; Control Hub now adds a note that this is normal. If the PS5 keeps its own driver on them, a notification asks for the log. ([#7](https://github.com/coru182/PS5-Control-Hub/issues/7))
- PC tests of the WebSocket handshake, frames and messages, and an end-to-end test against the real server. **Not tested on console yet.**

## v0.22: turn the DualSense off by itself (test)

- **New setting (off by default, under General): *Turn my DualSense off when I use a wheel or controller*.** While a real DualSense is on, games listen to it and ignore the wheel or controller. With this on, once a wheel or controller is in use and the virtual DualSense is up, Control Hub asks the PS5 to disconnect the real one, the same way the Accessories menu does. Each controller is turned off at most once per session: press its PS button to turn it back on, and Control Hub leaves it alone.
- It uses Ghostcontrol's `sceMbusDisconnectDevice` call in SceShellUI, and finds the DualSense from the PS5's own "device added" log lines. If the DualSense was already on when Control Hub started, it may not be found; then turn it off and on once, or off by hand as before.
- The log (`/data/ghostpad/gc_status.log`) now lists those device lines (`DEV ...`), also in the diagnostics ELF, so it can be fixed from a log if your PS5 writes them differently.
- **Not tested on a console yet.** If anything goes wrong, turn the setting off: everything else works as in v0.21.1.

## v0.21.1: fixes from GitHub issues

- **Create (Share) can be bound** in every profile, under the new *Create (Share)* action (unbound by default). ([#1](https://github.com/coru182/PS5-Control-Hub/issues/1))
- **GTA VI wheelchair:** in a vehicle, the mode key (B) now cycles car → bike → aircraft → **on foot**, and remembers it for that vehicle, so things the game treats as a vehicle but you move like walking get the on-foot keys. ([#2](https://github.com/coru182/PS5-Control-Hub/issues/2))
- GTA VI tips on the settings page list the L1/R1/L2/R2 keys for hotwiring in F7 stick mode. ([#3](https://github.com/coru182/PS5-Control-Hub/issues/3))
- **Razer HyperSpeed mouse receiver (1532:00b9):** movement works. It claims boot protocol but sends 16-bit X/Y; Control Hub now reads those, and spots other mice that do the same. Fast flicks aren't cut off at 127: the rest is added to the next reports. ([#4](https://github.com/coru182/PS5-Control-Hub/issues/4))
- **A mouse receiver's macro-key interface no longer blocks the real keyboard.** Keyboard reports that aren't 8 bytes long (shorter ones, and longer ones from a device that also has a mouse) are ignored instead of being read as a held key. ([#5](https://github.com/coru182/PS5-Control-Hub/issues/5))
- **One key for walking and for a vehicle:** a car, bike or plane key no longer takes the key away from an every-mode action like walking forward (in that vehicle the vehicle action wins). The page shows a short note when that happens. On-foot conflicts still move the key as before. ([#6](https://github.com/coru182/PS5-Control-Hub/issues/6))
- Thanks to gloomandglow for the detailed reports, logs and console tests behind #4, #5 and #6. The changes are written from those reports; the Razer and Corsair fixes are **not tested on console in this form yet**.

## v0.21: PS5 KBM Bridge is now PS5 Control Hub

- **New name.** It handles keyboards and mice, Xbox controllers and racing wheels now, so it's called **PS5 Control Hub**. The GitHub repo moved to [coru182/PS5-Control-Hub](https://github.com/coru182/PS5-Control-Hub); old links redirect.
- **New icon:** keyboard, mouse, controller and wheel around one hub. Same title ID (PPSA51258), so the new icon app replaces the old one.
- **Your settings come along:** on the first start, Control Hub copies your settings and profiles from `/data/ps5-kbm` to `/data/ps5-control-hub`. Nothing is moved, deleted or overwritten; the old folder stays as a backup. A `launch.ini` that a launcher leaves in the old folder is still read.
- **New file names:** `ps5-control-hub-vXXX.elf`, `ps5-control-hub-diag-vXXX.elf`, `PS5-Control-Hub-vX.Y.zip`, and `ps5-control-hub.elf` for etaHEN. If the old `ps5-kbm-bridge.elf` is still in `/data/etaHEN/payloads/`, the log and the auto-start switch on the settings page say to replace it.
- Notifications start with *Control Hub*. The settings page shows the new name, and its device tile reads *Controller or wheel (USB)*.
- **New README:** what you can plug in, six steps to get it running, and what to do when something doesn't work. Building, adding a profile and the full test list moved to [docs/building.md](docs/building.md) and [docs/tested.md](docs/tested.md).
- PC test of the settings copy (fresh install, copy, `launch.ini` left out, a second start copies nothing). **Not tested on console yet.**

## v0.20.2: turn the DualSense off for a wheel or controller

- A tester found why his wheel did nothing in the game, on v0.19 too: his real DualSense was on. While it's on, the game listens to it and not to the virtual DualSense that carries the wheel. With it off, the wheel works.
- **The first wheel or Xbox controller of a run says so:** its *connected* notification adds *Turn your DualSense off (PS button > Accessories)*. Later connections show the short notification.
- **The settings page says it too**, under the live wheel values: if the wheel moves there but the game doesn't respond, turn the DualSense off.
- README: the DualSense note in the wheel feature, the install steps and the troubleshooting line; the T300 row says it was tested on v0.19 and v0.20.1 with the DualSense off. The *without ShadowMountPlus* step no longer names an old ELF.

## v0.20.1: wheel diagnostics (Thrustmaster T300 tester log)

- A tester's log (T300 RS on its PS4 position, firmware 10.60, v0.19) showed the bridge reading the wheel correctly: report layout (wheel at byte 43, pedals inverted at rest), Thrustmaster commands accepted, a wheel button switching the virtual DualSense on, GTA VI's car mode while driving. It could not show what the wheel sent while driving or what the game received. This version logs both; how the wheel is driven does not change.
- **WHEEL line** next to each INJECT line while a wheel is connected (every 5 s for the first 2 minutes, then every 60 s): reports and reports per second, reports it could not read, steering range in degrees, highest gas / brake / clutch, buttons pressed, vehicle mode, and what the virtual DualSense got (left stick X range, highest L2 / R2; 128 = centre).
- The first 3 wheel reports it can't read go to the log in hex. The wheel's IN endpoint polling interval and packet size are logged when it connects. *Steering + pedals on / off* is logged when GTA VI switches between on foot and a vehicle. *Wheel gone* says after how many seconds and reports.
- PC test with that tester's real T300 report: pedals, steering, left stick and triggers.
- **Tested on console:** with this version the tester's Thrustmaster T300 RS (base switch on PS4, firmware 10.60) works in GTA VI: steering and pedals. The README now calls wheel support basic and names the tested wheel.

## v0.20: F12 on/off mode and standby start (for the GTAVI 60 FPS Patch bundle)

- **F12 can switch keyboard & mouse on and off** instead of closing the bridge (setting *F12 turns keyboard & mouse on and off* under General, off by default). With it on: F12 creates the virtual DualSense, F12 again deletes it so your real DualSense plays (the same path as F6), and **Shift+F12** closes the bridge. The pause button on the settings page shows F12 in this mode.
- **Standby start for launchers:** a launcher can write a one-shot `/data/ps5-kbm/launch.ini` (`f12_toggle=1`, `standby=1`, `from=<name>`) right before it starts the bridge. The bridge reads it, deletes it and ignores it if it is more than 3 minutes old. It only changes that session; your settings stay as they are. In standby the bridge takes the keyboard and mouse but makes no virtual controller until you press F12 (or F8, or *Use keyboard & mouse* on the settings page), so your DualSense keeps playing. Used by [GTAVI 60 FPS Patch](https://github.com/coru182/GTAVI-60-FPS-Patch).
- In F12 on/off mode, if the virtual DualSense can't be created the first time, the bridge no longer quits: it stays in standby and tells you to turn your DualSense off and press F12 again.
- New status *standby* and *started by …* on the settings page; `/api/activate` (web) does what F12 does in standby.
- **Not tested on console yet.** Creating the virtual DualSense in the middle of a game (after other payloads are loaded) is the part to watch: v0.18's F6 pause already deletes and re-creates it the same way.

## v0.19: Thrustmaster T300 RS GT / T-GT and Hori Racing Wheel Apex

- **Thrustmaster T300 RS (GT Edition) and T-GT II**, with the base switch on **PS4** (`044f:b66d`; the T-GT II's PC mode uses the same id): read with the same PlayStation wheel report as the G29, and the rotation per vehicle and the centering spring use Thrustmaster's own commands (open, gain, autocenter, range up to 1080°) from the Linux driver hid-tmff2.
- **Hori Racing Wheel Apex**, switch on **PC**: it talks like an Xbox 360 controller; the bridge now treats it as a wheel (anti-deadzone, pedal tuning, per-vehicle rotation within its 270°). It has no motor, so the Steering wheel section hides the spring and says so.
- **Wheels the bridge can't read yet record themselves:** a Thrustmaster wheel with another id (T-GT II in GT mode `b681`, the original T-GT, a T300 on PS3/PC) or a Hori wheel in its PS5/PS4 position gets a notification, the bridge logs its report descriptor and 30 s of its reports (turn the wheel, press the pedals and buttons), then hands it back to the PS5. One log is enough to add it.
- Every wheel's report descriptor goes to the log when it connects, and any USB device the bridge doesn't use is logged once with its interface classes.
- Rotation sliders go to 1080° (each wheel is capped at what it can do).
- **Not tested on console yet.** T300 in PS4 mode: hid-tmff2 calls that mode "less tested"; the T-GT II working through the T300 path is from user reports. Hori: its PC position being Xbox 360 is from its manual and reviews.

## v0.18: mod menu keys, F6 pause for a real DualSense

- **GTA VI mod keys** (in the GTA VI profile; rebindable like any other key):
  - **F1 = R3 + D-pad Right:** opens the **Leonida mod menu** (v0.3b1). With VI-Patch it's also VI-Patch's first-person toggle: same buttons. Leonida's own notes say not to run it together with VI-Patch or other GTA VI patches.
  - **F2 = R3 + D-pad Left:** VI-Patch freecam. While it's on, the 1:1 aim steps aside and WASD / mouse drive the sticks, which is what freecam needs.
  - **F3 / F4 = L3 + D-pad Right / Left:** VI-Patch custom radio next / previous song.
  - **F5 = L3 + Square:** the other GTA VI mod menu combo reported by Insider Gaming (unverified).
  - In menus: arrows = D-pad, Enter = Cross, Backspace = Circle (already in the profile).
  - Without the mod these keys just press those buttons (R3 is crouch), so they're labelled with the mod's name.
- **F6 = pause** (from soldsawn's ps5-gta6-rawaim, his Issue #2 fix): deletes the virtual DualSense so you can pick up a real DualSense (press its PS button). F6 again brings the virtual one back; turn the DualSense off first. If it can't come back, it stays paused and tells you, so the real DualSense keeps working. The bridge forgets the old virtual controller's id before making a new one (soldsawn's fix for the reconnect). Also a button on the settings page. F6 is now a reserved key in every game.
- Imported/exported profiles can carry tips and notes up to 2 KB (was 1 KB).
- **Not tested on console yet.** The F6 delete / re-create path is soldsawn's, tested in his fork.

## v0.17: Logitech G29 / G923 steering wheel

- **Logitech G29 and G923 (PlayStation versions) over USB** drive the same virtual DualSense, so they work in games without wheel support, like GTA VI: steering = left stick, gas = R2, brake = L2, and the wheel's buttons are the DualSense buttons printed on them (paddles = R1/L1). Plug it in and press a button.
- **Rotation per vehicle (soft lock):** the bridge sets the wheel's own rotation for each vehicle, so the wheel stops physically at the end: 720° in cars, 180° on motorbikes and bicycles, 360° in aircraft (GTAVManualTransmission's defaults). In GTA VI this follows the automatic vehicle detection; other games use the car rotation. On foot in GTA the steering and pedals rest, so the gas pedal can't fire a gun.
- **Centering spring** (the wheel's own, 40% by default) and **anti-deadzone** for steering (25%) and pedals (10%): the stick jumps just past the game's dead zone as soon as you turn, so there's no dead spot around the centre.
- **H-shifter (Driving Force Shifter):** with the shifter in R, the gas pedal reverses (L2). Other gears change nothing: GTA's gearbox is automatic.
- New **Steering wheel** section on the settings page (shows only while a wheel is connected): live angle, pedals and gear, and every setting above.
- **G29 switch:** both positions work. In **PS4** (the usual one on a PS5) the bridge reads its PlayStation reports and sends the rotation/spring commands the way the console does (report 0x30); this is the part that's least certain. In **PS3** it switches the wheel to its native mode (documented in the Linux driver), it re-plugs once, and then everything is the well-known protocol. The G923 PS is switched to native mode the same way.
- **Not tested on console yet.** Report layouts and commands come from the Linux driver (hid-lg4ff, new-lg4ff), GIMX and lib-g29, and are covered by PC tests. The log keeps the first 6 reports in hex to check the layout on a real wheel.

## v0.16: GTA VI 1:1 mouse aim and automatic vehicle controls

Brought over from soldsawn's [ps5-gta6-rawaim](https://github.com/soldsawn/ps5-gta6-rawaim) (a GPL fork of this bridge), with extra safety checks. Only for **GTA VI `PPSA38500` v01.002.001**; on another version nothing changes.

- **1:1 mouse aim:** the mouse turns GTA VI's camera directly, in radians, instead of moving the virtual right stick. No stick dead zone, acceleration ramp or turn-speed cap, on foot, aiming and in vehicles. It works by a small hook in the game's camera code (`camLookAroundHelper::Update`) and a 184-byte code cave written while the game runs: soldsawn's reverse engineering. Sensitivity, Vertical and Aiming (ADS) still apply. In vehicles the camera holds where you look for 2.5 s, like GTA V on PC. It pauses itself in menus, the map, the weapon wheel (Tab) and pointer mode.
- **The bridge knows when you get in or out of a vehicle** (it reads the game's camera flag; read only, works even with the aim hook off) and switches to the vehicle keys by itself. F still gets in and out; you no longer have to keep the mode in sync. Paused or on the map, WASD moves the left stick.
- **Car, bike or aircraft, remembered per vehicle type:** the bridge reads which kind of vehicle you're in (its C++ class). The first time you're in a motorbike or plane, press **B** to pick the mode; next time it picks it by itself. Saved in `/data/ps5-kbm/gta6_vehicles.txt`.
- **F7 stick mode** for minigames (hotwiring, pool, fishing, the pressure washer): mouse = right stick, WASD = left stick. F7 again goes back. F7 is now a reserved key.
- **V = Focus mode (L3+R3)** in the GTA VI profile. Fishing: set Fishing controls to Option 2 in the game.
- **Plays nice with other GTA VI patches:** before writing, the bridge checks that each spot is free (original code at the hook, all zeros in the cave and state memory). VI-Patch 1.9's "No clothing" uses the same cave space; if it's on, the 1:1 aim stays off and a notification says so, vehicle detection still works. If another patch overwrites the cave later, the bridge removes its hook. The GTA VI FPS unlocker / frame generation and the rest of VI-Patch use other addresses.
- **Safer than the original port:** no writes once the game has closed (the process and its page tables are checked first), and on F12 the hook stays in place but inert (it then runs exactly the game's own instructions) instead of rewriting live code.
- **Settings → General:** "GTA VI 01.002.001: 1:1 mouse aim" turns the hook off; vehicle detection stays. The status shows the GTA VI state and whether you're in a vehicle, and a new "Which key is each button" card lists the key for each on-screen button in the current mode, for any game.
- **Not tested on console by us yet.** soldsawn tested the hook, cave and vehicle flag on GTA VI 01.002.001; the class learning, the collision checks and the closed-game guard are new and tested on PC against a simulated game process (`tests/test_gta6_sim.c`).

## v0.15.1: GTA VI

- **Grand Theft Auto VI profile.** There's no PC version yet, so the keys follow GTA V on PC and the buttons follow GTA VI's **Default** control scheme on PS5 (as listed by three control guides that agree on foot, combat and driving). Same modes as GTA V: F gets in or out, B cycles on foot → car → bike → air. Cars, motorbikes and boats share the car keys (W/S triggers, Space handbrake, E horn, H lights, Shift/Ctrl lean on motorbikes). Uncertain: handbrake, horn, landing gear, bicycle buttons; helicopters aren't covered by the guides. Set the game's control scheme to Default, not Classic.
- **Title database refreshed** from PlayStation-Titles: GTA VI's European and Japanese Title IDs (`PPSA01547`, `PPSA38500`, `PPSA29660`) are recognised, plus about 230 other new PS5 entries.

## v0.15: separate keyboard and mouse that are both "keyboard + mouse"

- **Fix for separate gaming keyboards and mice** (reported with a Corsair keyboard `1b1c:1bfd` and mouse `1b1c:1b9e`): many gaming keyboards also present a mouse interface, and many gaming mice a keyboard interface. Before, the first one plugged in took both roles and the second was ignored. Now the bridge takes every keyboard/mouse device (up to 3), and whichever one you're actually using drives the keyboard or the mouse. It hands over only when the other has nothing held, so no key or button gets stuck.
- **Taking devices back:** if the PS5 re-attaches its own driver right after the bridge detaches it (seen on firmware 5.02 in the F10 test), the bridge now takes it back within a few tenths of a second instead of up to 5 s.
- First reports from other firmwares: the bridge started, took the devices and created the virtual DualSense on **5.02**; the diagnostics ELF ran on **5.50**.
- **Media Remote test results:** a controller port of type 16 opens for the system user, but it reports nothing when the remote's buttons are pressed, neither on the PS5 menu nor in an app. Reading the remote isn't possible this way; it stays in the diagnostics ELF for now.

## v0.14.1: Media Remote test (diagnostics ELF only)

- The diagnostics ELF now checks whether a payload can read the **PS5 Media Remote**. Eight seconds after it starts, it looks up the controller ports for the foreground and system users, opens every likely port type except the DualSense ones (those are only looked up, never opened), and for 60 s logs any change while you press the remote's buttons (`REMOTE` lines in the log). It never creates a controller, never pairs or unpairs anything, and closes everything it opened. The bridge ELF is unchanged.

## v0.14: wired Xbox controllers

- **Xbox controllers over USB** drive the same virtual DualSense, alone or together with the keyboard and mouse (buttons are combined; a stick you move on the controller wins over the mouse/keyboard):
  - **Xbox One / Series / Elite** and compatible wired pads (GIP protocol). The handshake and button mapping are Ghostcontrol's own code, confirmed on PS5 with an Xbox One S (`045e:02ea`); the bridge finds the controller by its USB interface, so other GIP pads should work too.
  - **Xbox 360 wired** pads (XInput), with their own parser.
  - A ✕ B ○ X □ Y △, LB/RB = L1/R1, LT/RT = L2/R2 (analog), View/Back = Create, Menu/Start = Options, Xbox button = PS.
- Plug it in and press a button: the controller also starts the virtual DualSense on its own (like keyboard + mouse). The page shows "Xbox controller (USB)" in the status, and there's a notification when it connects or disconnects.
- The diagnostics ELF reads the controller and logs its first reports, without creating the virtual controller.
- **Not tested on the console yet.** Wireless (Bluetooth or the Xbox Wireless Adapter) is not supported: only a USB cable.

## v0.13: steadier reconnection, diagnostics, automatic releases

- **Reconnect keyboard and mouse:** **F8** (once the controller is active) or a button on the settings page lets go of the keyboard and mouse and takes them again, without handing them to the PS5. For when one of them stops responding.
- **Steadier retake after a "native" game** (the bug where the mouse once stayed unresponsive). Likely cause: the bridge took the devices back while the PS5 was still attaching its own drivers. Now:
  - it waits 5 s after handing them over before taking them back;
  - after switching them to boot protocol it checks that they really are, and retries;
  - every 5 s it checks whether a PS5 driver grabbed one of its interfaces again, and takes it back (`RECLAIM` in the log);
  - if the keyboard is busy but the mouse sends nothing for 20 s, a notification suggests F8.

  The cause isn't confirmed on the console yet; if it happens again, the diagnostics below will say why.
- **Export diagnostics** (new "Something not working?" section): one text file with the version, firmware, devices, settings, custom profiles and the end of the log, to attach to a GitHub issue. No keystrokes. The log now also records the firmware version at start.
- **GitHub issue templates** for problems and game profiles.
- **Automatic releases:** GitHub Actions runs the tests on every change, and builds and publishes a release (ELFs, icon, ZIP, changelog) from a version tag. The version now comes only from `KBM_VERSION` in `src/kbm_bridge.c`.

## v0.12: any keyboard and mouse, your own profiles, bikes and aircraft

- **Any USB keyboard and mouse.** The bridge no longer looks only for the Logitech `046d:c534` receiver: it takes any USB device that speaks the HID boot protocol (practically every keyboard and mouse), either one receiver with both or two separate devices (keyboard on one port, mouse on another). Sony devices are left alone. The log says what it found (`matched USB vvvv:pppp at ...: keyboard mouse`). **Not tested on the console yet with two devices: try the diagnostics ELF first.**
- **Your own profiles, no rebuilding.** New "Share and import profiles" section on the settings page:
  - **Export** any profile as JSON (download or copy), with its current keys, settings and the games you assigned it to;
  - **Import** one (paste it or pick a `.json` file). It is checked (keys, buttons, duplicate keys in the same mode) and saved on the PS5 in `/data/ps5-kbm/profiles/`, loaded at every start;
  - a profile with the id of a built-in one replaces it (delete it to get the factory one back); a new id adds a profile; `"title_ids"` makes it apply automatically to those games.
  - Format: [`docs/custom-profiles.md`](docs/custom-profiles.md).
- **Bicycle and aircraft modes.** Modes now cycle on foot → car → bike → air (B in GTA). F always gets you out to "on foot". The mode buttons on the page show only the modes the profile has.
  - **GTA V**: bike (W/Caps Lock pedal, S/Q brake, Shift/Ctrl lean, Space handbrake/hop, E bell, mouse drive-by) and aircraft (W/S throttle, A/D rudder, numpad 8/5/4/6 pitch and roll, numpad 7/9 targets, Space or left click fire, G landing gear, E countermeasures/VTOL, Insert weapon camera). Car keys unchanged.
  - **GTA Trilogy** (Modern and Classic): bike and aircraft layers too.
- **8 new game profiles**, with the PC default keys: Stellar Blade, Monster Hunter Wilds, Star Wars Jedi: Survivor, Assassin's Creed Shadows, Kingdom Come: Deliverance II, Far Cry 6, Ratchet & Clank: Rift Apart, Sniper Elite 5. Marvel Rivals stays unverified (and NetEase penalises keyboard/mouse adapters on console).
- **Ready-to-use download**: `build_wsl.sh` also packs `out/release/PS5-KBM-Bridge-v0.12.zip` (both ELFs, the icon, etaHEN autostart and install notes) for the GitHub Releases page.

## v0.11: game ↔ PS5 menu switch is automatic

- The bridge now asks the PS5 which app has focus (`sceSystemServiceGetAppFocusedAppStatus`, checked with the diagnostics ELF on firmware 11.60: the first value is the focused app id). Every 200 ms while a game is running:
  - **the PS5 menu, Control Center or the browser is on screen → "PS5 menu" profile**;
  - **the game is on screen again → the game's profile** (GTA's on-foot / vehicle mode is kept), however you got back (PS key, the game's card, Circle…).
- Going back to the game also turns off the browser cursor (pointer mode) if it was left on.
- If that call fails on another firmware, the bridge logs it and falls back to the v0.10.3 behaviour (the Windows key switches).

## v0.10.4: steadier on-foot / vehicle mode

- **On foot / In vehicle buttons** under "Current game" (F11) to fix the mode from the page.
- A one-second blip in the game detection no longer resets the profile and the mode to "on foot" (the previous title is kept for up to 3 s).
- F (and B) switch the mode even if the browser cursor (pointer mode) was left on.
- Every mode change is logged with its cause (`MODE -> vehicle (mode key)`, `(web UI)`, `(title changed ...)`), to diagnose any future desync.

## v0.10.3: PS key switches to the menu profile

- During a game, the Windows key (PS button) now switches to the **PS5 menu** profile (WASD/arrows/mouse move the selection, Enter selects, Esc goes back), and pressing it again switches back to the game's profile. GTA's on-foot/vehicle mode is kept. Closing or changing the game also leaves the menu profile.
- The bridge can't yet see when you go back to the game another way (for example, choosing the game's card with Enter). If that happens, press the Windows key twice.
- The diagnostics ELF now logs what two undocumented PS5 focus functions return (`FOCUS ...` lines), to detect the return to the game exactly in a future version. The bridge ELF doesn't use them.

## v0.10.2: GTA Trilogy with the Definitive Edition PC keys

- The GTA Trilogy profile now uses the **Definitive Edition PC defaults** (found in a GTA III DE control list): Shift sprint, Space jump, Ctrl stealth, Tab weapon wheel; in a car W/S accelerate/brake, Space handbrake, Q/E look left/right, H horn, Tab/mouse wheel radio, R sub-mission, Z or middle click look behind. Before, it used the original 2000s PC keys (Space sprint, Shift jump).
- The automatic profile is for the game's **Modern** control scheme (the default). New selectable profile **"GTA Trilogy DE (Classic scheme)"** for players using the Classic scheme (accelerate = ✕, brake = □).
- The page shows which in-game control scheme each profile expects.

## v0.10.1: GTA V drives like on PC

- **GTA V** now has the on-foot / vehicle key layers (like the GTA Trilogy profile), with the PC vehicle keys: W/S accelerate/brake, Space handbrake, right click aims from the vehicle (L1), left click fires (L1+R1), E horn, H headlights, Q radio wheel, `.` next station, R cinematic camera. **F** switches mode when you get in or out; **B** switches it by hand.
- New option under General: a PS5 notification when the mode switches (off by default).
- Profiles can now have up to 48 actions.
- The bridge does **not** read game memory to know whether you're driving: that would need per-game, per-update memory offsets and would work like a cheat tool. The switch follows the F key instead.

## v0.10: closer to native in every game

Games handle the right stick differently: some ignore small deflections (dead zone) and speed the camera up gradually (acceleration). That's why RE2 Remake felt native and RE Requiem or GTA V felt heavy with the same bridge settings.

- **Dead-zone finder (F10, in game):** the camera turns slowly to the right; click as soon as it starts moving. The value (minus ~240 ms of reaction time) is saved as the active profile's dead zone. Esc cancels. F10 is now a reserved key.
- **Radial dead-zone compensation:** small mouse movements jump straight over the game's dead zone while keeping their direction (before, each axis was compensated separately, which could add vertical drift).
- **Small-movement boost** (0–100 %, per profile): raises small stick values for games with a smooth/exponential response curve.
- **In-game settings tips** on the page: RE Requiem (right stick dead zone 5–7, camera acceleration max, Linear curve) and GTA V (aim/look dead zone minimum, aim/look acceleration maximum), plus a general guide for every profile.
- Profiles with dead zone 0 and boost 0 (the default, e.g. RE2 Remake) behave exactly as before.

## v0.9.2: PS5 menu profile

- New **"PS5 menu" profile**, used automatically while no game is running (home screen, library, store, settings):
  - WASD or arrows = D-pad; Enter, F, E or left click = ✕; Esc, Backspace or right click = ○; Space = Options; Tab = △; Q = □; Z/X or mouse side buttons = L1/R1; C/V = L2/R2; mouse wheel = up/down; Windows key = PS button.
  - **Moving the mouse moves the selection one step at a time** (D-pad), instead of the camera. The speed is the "Cursor and menu mouse speed" slider under General.
- It can be edited like any other profile ("Edit the menu profile" on the page when no game is open).
- When a game is open (even if you go back to the home screen with the game in the background), the game's profile stays active.

## v0.9.1: GTA Trilogy and vehicle mode

- **New profile: GTA: The Trilogy – Definitive Edition** (GTA III, Vice City and San Andreas, PS5 and PS4 versions). PS5 buttons follow the Modern scheme. PC keys are the original PC defaults plus the Definitive Edition changes found in sources (Tab = weapon wheel); no complete PC key list for the Definitive Edition was found, so some keys may differ.
- **Vehicle mode:** a profile can now bind keys differently on foot and in a vehicle. In the GTA profile, W accelerates (R2) in a car and walks on foot, Space is handbrake instead of sprint, and so on. **F** (enter/exit vehicle) switches mode; **B** switches it by hand if it gets out of sync (for example, if you press F with no car nearby). The page shows the current mode and groups the keys as Always / On foot / In vehicle.
- Bikes and aircraft use other buttons in these games and are not covered by the profile.
- Rebinding a key only removes it from actions that are active at the same time (same mode).

## v0.9: English and Spanish

- The settings page and the PS5 notifications are in **English and Spanish**. By default they follow the PS5 language (read with `sceSystemServiceParamGetInt`; the result is logged). If it can't be read, the page uses the browser language and notifications are in English.
- New **Idioma / Language** selector under General: Automatic, Español or English. Saved in `config.ini` (`lang=`).
- All 520 profile actions have English text (`data/i18n/en.json`). Key names change too: in English they are shown for a US keyboard.
- The repo is in English by default, with a Spanish version of each document.

## v0.8: recognises the game and applies its profile

- **Built-in title database:** about 24,600 PS5 and PS4 Title IDs (andshrew/PlayStation-Titles, MIT license). When you open a game, the bridge reads its Title ID, looks up its name and applies the matching profile. The notification shows the game name and the chosen profile.
- **Per-game profiles**, researched with sources: each maps the **PC version's default keys** to the DualSense button that does the same thing on PS5. The list with confidence level and sources is in [`data/PROFILES.md`](data/PROFILES.md).
- **Genre templates** (first-person shooter, third-person shooter, action/souls-like, racing) for about 280 more games that don't have their own profile yet.
- **Priority:** what you chose for that game → the game's profile → its genre template → the default profile ★ (for games it doesn't recognise).
- **Native keyboard/mouse:** if research says the PS5 version supports keyboard and mouse (Fortnite, Call of Duty, Battlefield 6, FFXIV…), the page **suggests** it; it doesn't switch on its own unless you tick the option under General.
- **Settings page:** "Current game" shows the game name and buttons: Automatic, Native, templates and "Other game…" (A–Z list). The profile editor is now a grouped list (In use / Templates / Games).
- **Config:** `config.ini` only stores what you changed. A v0.7 config keeps working: key changes for RE2, Requiem and Generic are kept.
- **Note:** if you set Requiem as the default profile in v0.7, games the bridge doesn't recognise will use Requiem. To go back to Generic: Profile → Edit another profile… → Generic → "Use as default profile".

**42 games with their own profile.** Six have incomplete research and are **not** included: AC Shadows, Kingdom Come Deliverance II, Far Cry 6, Marvel Rivals, Ratchet & Clank and Sniper Elite 5 (they're in `data/unverified/`). Stellar Blade, Monster Hunter Wilds and Star Wars Jedi: Survivor were not researched. Those 9 use their genre template.

## v0.7.7: choose the game's profile from the PS5

- Under "Current game", the dropdown was replaced by **buttons**. The dropdown didn't work in the PS5 browser: the page refreshed every second and replaced the dropdown while it was open.
- Interactive parts of the page are only redrawn when they change, and the page doesn't refresh while a dropdown is open.
- The "Profile" tabs now say they only choose which profile you **edit**. Next to them there's a **"Use this profile in <game>"** button.

**v0.7.6.1 (build only):** the icon's dependencies are stored once in `~/.cache/ps5-kbm/launcher-deps` and every version reuses them. If the download was incomplete, the script detects it and downloads it again.

## v0.7.6: settings mid-game, no phone

- **F11** opens the settings page in the PS5 browser from anywhere, even with a game open, and turns on pointer mode. Go back with the **PS button** (or the Windows key), which also returns the mouse to the camera. Changes apply right away.
- **Don't open the icon with a game running:** the PS5 would ask you to close the game. Use F11 in game.
- F11 is reserved, like F8, F9 and F12.

## v0.7.5

- **Pointer mode for the PS5 browser:** the mouse moves the cursor (left stick), left click = ✕, right click = ○ and the wheel scrolls (right stick). The keyboard works as usual. It turns on when the bridge opens the settings page from the icon, and off with the **PS button** (or Windows key), when a game opens, or with **F9**.
- **Aiming (ADS) sensitivity:** a per-profile setting from 25 to 400 %, applied while any key that sends L2 is held (right click by default). RE Requiem starts at 150 %, the others at 100 %.

## v0.7.4: the icon opens the settings on the PS5

Opening **PS5 KBM Bridge** from the home screen starts the bridge through elfldr if needed, closes the launcher and opens the **PS5 browser at `http://127.0.0.1:8099/`** with `sceSystemServiceLaunchWebBrowser` (the call used by the PS5 Payload SDK's `samples/browser`). Exit with the **PS button** (or the Windows key). Can be turned off under General.

## v0.7.3: home screen icon (ShadowMountPlus)

`launcher/` is a small native PS5 app (**title `PPSA51258`, "PS5 KBM Bridge"**). When opened, it sends the bundled `ps5-kbm-bridge.elf` to **elfldr** on `127.0.0.1:9021`; the bridge then closes it with `sceSystemServiceKillApp`. If elfldr isn't loaded, it shows a notification. Install by copying `out/homebrew/PPSA51258/` to `/data/homebrew/PPSA51258/`; ShadowMountPlus adds it to the home screen. Build tooling: [ps5-native-app-boilerplate](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) (BlackBearReloaded), via [ScreenTester5](https://github.com/Marice/ScreenTester5).

## v0.7.2

- **Windows key (left or right) = PS button** in every profile (bit `0x00010000`, the same Ghostcontrol uses for the Xbox Guide button).
- **Retake diagnostics:** each time the bridge takes the receiver it logs `TAKE n` with the PS5 driver state after detach and the real HID protocol (`GET_PROTOCOL`, 0 = boot), plus the shape of the first keyboard and mouse reports.
- **etaHEN autostart only shown when `/data/etaHEN` exists.**

## v0.7.1: automatic start with etaHEN (etaHEN only)

- **Autostart:** copy `out/etaHEN/payloads/` to `/data/etaHEN/payloads/`. etaHEN starts any ELF there that has a `.auto_start` file next to it. The settings page can turn it on or off.
- **Service mode:** no longer turns off when idle by default (can be re-enabled under General).
- **Single instance:** if a bridge is already running, a second one says so and exits.
- Removed the websrv extension (it failed with `TypeError: Load failed` on the PS5).

## v0.7

Wireless keyboard + mouse (Logitech receiver `046d:c534`) on PS5 11.60, translated to a Ghostcontrol virtual DualSense, with a companion page to adjust sensitivity and keys per game.

- **Starts without F8:** activates once both keyboard **and** mouse send valid data.
- **250 Hz injection by default.** The mouse is converted by **speed** (counts per ms over a fixed window), so the stick gets the same value at 60, 120 or 250 Hz and in games at 30, 60 or 120 fps (measured in tests: 48 / 48 / 48).
- **PC-style keys for Resident Evil:** RE2/RE3/RE4 Remake and RE Requiem profiles with the PC default keys, plus a **Generic** profile with every button. Everything can be rebound.
- **Companion page** at `http://PS5-IP:8099`.
- **Native game detection:** reads the running game with `sceSystemServiceGetAppIdOfRunningBigApp` / `GetAppTitleId`. A game can be marked **Native** or given a profile, and it's remembered. In a native game the bridge **hands the receiver back to the PS5** (USB reset with `USB_DEVICEENUMERATE`) and takes it back on exit.
- **F12** also hands the keyboard and mouse back to the PS5. Settings saved in `/data/ps5-kbm/config.ini`.

## v0.6

- Fixed v0.5's input lag: `USB_FS_COMPLETE` pops from **a single queue per descriptor** and returns the index of the endpoint that completed. v0.5 assumed one queue per endpoint and mixed up keyboard and mouse reports. The queue is now drained until `EBUSY` and each report goes to its endpoint.
- Tested on console with RE2 Remake and RE Requiem.

## v0.5 and earlier

- First versions: reading the Logitech receiver as a boot-protocol keyboard and mouse and translating it to a Ghostcontrol virtual DualSense. They had input lag and a 10-minute cutoff (watchdog), fixed in v0.6 and v0.7.
