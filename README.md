<p align="center">
  <img src="docs/images/banner.jpg" alt="PS5 Control Hub: keyboard and mouse, controllers and racing wheels on your PS5" width="100%">
</p>

<p align="center">
  <a href="https://github.com/coru182/PS5-Control-Hub/releases/latest"><img src="https://img.shields.io/github/v/release/coru182/PS5-Control-Hub?include_prereleases&label=download&color=3b82f6" alt="Latest release"></a>
  <a href="https://github.com/coru182/PS5-Control-Hub/releases"><img src="https://img.shields.io/github/downloads/coru182/PS5-Control-Hub/total?color=3b82f6" alt="Downloads"></a>
  <img src="https://img.shields.io/badge/PS5-jailbroken-1f2a4d" alt="For jailbroken PS5 consoles">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0-1f2a4d" alt="License: GPL-3.0"></a>
</p>

<p align="center"><b>English</b> · <a href="README.es.md">Español</a></p>

**Plug a keyboard and mouse, an Xbox controller or a racing wheel into a jailbroken PS5 and play, even games that don't support them.** No adapter, no PC. PS5 Control Hub turns them into a virtual DualSense, picks the right setup for each game, and you change everything from a page in your browser.

> [!WARNING]
> **Experimental homebrew for jailbroken consoles. Use at your own risk.** It translates input; the only thing it ever writes into a game is the optional GTA VI 1:1 mouse aim. Some online games ban keyboard/mouse adapters, so it's meant for offline play.

## What you can plug in

| | Device | What you get | Tried on a PS5 |
|:-:|---|---|:-:|
| ⌨️ 🖱️ | **Keyboard and mouse**: nearly any USB pair, or one wireless receiver for both | Mouse aim that feels the same at 30, 60 or 120 fps, PC-style keys in each game | ✅ |
| 💻 | **A PC's keyboard and mouse, over your network**: open `http://PS5-IP:8099/play` in a browser on the PC | The same as a USB pair, nothing plugged into the PS5. Turn it on under General first | 🧪 |
| 🎮 | **Xbox controllers**: Xbox One, Series, Elite and Xbox 360, on a USB cable | Works alone or together with the keyboard and mouse | 🧪 |
| 🏎️ | **Racing wheels**: Thrustmaster T300 RS / T-GT II, Logitech G29 / G923 (PlayStation versions), Hori Racing Wheel Apex | Steering, pedals and buttons; the wheel's rotation follows the vehicle. Basic support: no force feedback from the game yet | ✅ T300 RS<br>🧪 others |

✅ tried on a console · 🧪 passes the PC tests, not tried on a console yet · details in [what's tested](docs/tested.md)

## Highlights

- 🔎 **Knows your game:** about 9,800 PS5 and PS4 games. 52 of them use their PC keys, mapped to the matching PS5 buttons, and about 280 more use a genre template ([full list](data/PROFILES.md)).
- 📱 **Settings page** at `http://PS5-IP:8099`, on your phone, your PC or the PS5 itself (**F11** in the middle of a game).
- 🚗 **On foot, in cars, on bikes and in planes.** Profiles can use different keys in each; in GTA VI the controls switch by themselves when you get in or out.
- 🎯 **GTA VI 1:1 mouse aim** (v01.002.001): the mouse turns the camera directly, with no stick dead zone or acceleration. Based on soldsawn's [ps5-gta6-rawaim](https://github.com/soldsawn/ps5-gta6-rawaim).
- 🧭 **PS5 menus** with the keyboard and mouse.
- 🧩 **Your own profiles:** export, edit, import and share them ([how](docs/custom-profiles.md)).
- 🤝 **Games with their own keyboard/mouse support** (Fortnite, Call of Duty…): it offers to hand the keyboard and mouse back to the PS5.
- 🌐 **English and Spanish**, following your PS5's language.

<p align="center">
  <img src="docs/images/settings.en.png" alt="The settings page with GTA VI and a racing wheel connected" width="720">
</p>

## Get it running

**You need** a jailbroken PS5 with **elfldr** and **kstuff** (developed on 11.60; testers have run it on 5.02 and 10.60; 14.00–14.42 from v0.29, confirmed working on 14.42), plus **ShadowMountPlus** if you want the home-screen icon.

1. **Download** `PS5-Control-Hub-vX.Y.zip` from [Releases](https://github.com/coru182/PS5-Control-Hub/releases/latest) and unzip it.
2. **Copy** the `homebrew/PPSA51258` folder to `/data/homebrew/PPSA51258` on the PS5 over FTP (ps5upload or similar).
3. **Restart the PS5 and load your payloads.** The **PS5 Control Hub** icon appears on the home screen.
   - No ShadowMountPlus? Send `ps5-control-hub-vXXX.elf` to elfldr (port 9021) instead.
   - Using etaHEN? Copy `etaHEN/payloads/*` to `/data/etaHEN/payloads/` and it starts on its own.
4. **Turn your DualSense off** (PS button → Accessories → your controller → Turn Off). While it's on, games listen to it instead of Control Hub.
5. **Plug in your devices and open the icon.** Move the mouse and press a key, or press a button on the controller or wheel. The virtual DualSense appears.
6. **Start a game.** A notification says which game and profile it picked. **F11** changes things mid-game; the **PS button** (or the Windows key) takes you back.

> [!TIP]
> **Coming from PS5 KBM Bridge?** Copy the new `homebrew/PPSA51258` over the old one (you can delete the old `ps5-kbm-bridge.elf` inside it). Your settings come along by themselves on the first start. With etaHEN, delete the two `ps5-kbm-bridge.elf…` files in `/data/etaHEN/payloads/` and copy the new ones.

<details>
<summary><b>How it picks the profile</b></summary>

For each game, in this order:

1. what you chose for that game on the settings page;
2. the game's own profile;
3. its genre template;
4. the default profile (for games it doesn't recognise).

With no game open it uses the PS5 menu profile. If the game supports keyboard and mouse itself, it suggests "native" and hands them to the game; it only does that without asking if you turn that option on.

</details>

## Keyboard shortcuts

| Key | What it does |
|---|---|
| Windows | PS button |
| F6 | Pause: removes the virtual DualSense so you can play with a real one. F6 again brings it back |
| Create + Options (wheel / controller), held 1 s | The same as F6, without a keyboard |
| F7 | GTA VI: stick mode for minigames |
| F8 | Start by hand, or reconnect the keyboard and mouse |
| F9 | Mouse as cursor ↔ as camera |
| F10 | Measure the game's right-stick dead zone |
| F11 | Settings on the PS5 |
| F12 | Stop Control Hub. In *F12 on/off* mode: keyboard and mouse on/off, and **Shift+F12** stops |

## Something not working?

- **The settings page shows your device working but the game ignores it** → turn your DualSense off (step 4), or try *Switch between the wheel or controller and my DualSense by itself* under General (still a test): the DualSense's PS button switches back to it, a wheel button or the gas switches back to the wheel.
- **The keyboard or mouse stopped responding** → **F8**, or *Reconnect keyboard and mouse* on the page.
- **First time on a new console** → try `ps5-control-hub-diag-vXXX.elf` first. It only reads and logs to `/data/ghostpad/gc_status.log`, never creates the virtual controller, and quits after 5 minutes.
- **Anything else** → *Export diagnostics* on the settings page and attach it to a [GitHub issue](https://github.com/coru182/PS5-Control-Hub/issues/new/choose).

Settings live in `/data/ps5-control-hub/`. The settings page has no password: anyone on your home network can change settings, which is fine at home but not on a public network.

## More

- [What's tested on a console](docs/tested.md)
- [Build it yourself, add a profile](docs/building.md)
- [Custom profiles](docs/custom-profiles.md) · [Built-in profiles](data/PROFILES.md)
- [Changelog](CHANGELOG.md) · [Credits](CREDITS.md)

## Credits and license

GPL-3.0-or-later ([LICENSE](LICENSE)). PS5 Control Hub was called **PS5 KBM Bridge** up to v0.20.

- [**Ghostcontrol**](https://github.com/srbraboo/Ghostcontrol-PS5-USB-Controller-Patcher) by StonedModder (srbraboo): the virtual DualSense everything is built on. The build downloads it from the original repo.
- [**ps5-gta6-rawaim**](https://github.com/soldsawn/ps5-gta6-rawaim) by soldsawn: GTA VI 1:1 aim.
- [**ps5-native-app-boilerplate**](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) by BlackBearReloaded (via [ScreenTester5](https://github.com/Marice/ScreenTester5)): the icon app.
- [**PS5 Payload SDK**](https://github.com/ps5-payload-dev/sdk) by ps5-payload-dev, and [**PlayStation-Titles**](https://github.com/andshrew/PlayStation-Titles) by andshrew (the title database).

The full list, with the sources of each profile, is in [CREDITS.md](CREDITS.md).
