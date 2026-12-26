# m5stopwatch-app-blemidi — M5Stack StopWatch app

**Website:** [m5stopwatch-apps.web.app/apps/blemidi](https://m5stopwatch-apps.web.app/apps/blemidi) · **GitHub Pages mirror:** [stefpappas.github.io/…/apps/blemidi.html](https://stefpappas.github.io/m5stopwatch-apps-site/apps/blemidi.html)

**FM-1 firmware repo (the other end of the link):** [stefpappas/mvave-fm1-chordmove](https://github.com/stefpappas/mvave-fm1-chordmove)

See all apps, screenshots and articles: [m5stopwatch-apps.web.app](https://m5stopwatch-apps.web.app) — source of the site: [m5stopwatch-apps-site](https://github.com/stefpappas/m5stopwatch-apps-site)

BLE MIDI controller for the M5Stack StopWatch (C152): the watch advertises as a standard **BLE-MIDI peripheral** `StopWatch MIDI` (NimBLE on the ESP32-S3) and streams six axes of its BMI270 IMU as MIDI CC messages. The receiver is an **M-VAVE FM-1** running the custom [ChordMove](https://github.com/stefpappas/mvave-fm1-chordmove) firmware, which connects to the watch as the BLE-MIDI central and feeds the CCs into its normal MIDI input (so MIDI LEARN, the standard CC map and automation work as with USB or TRS).

**Device:** M5Stack StopWatch C152 (ESP32-S3R8, 16 MB flash, 8 MB PSRAM, 466x466 AMOLED, BMI270 IMU, CST820 touch, Wi-Fi/BLE).
**Framework:** [M5Stack M5StopWatch-UserDemo](https://github.com/m5stack/M5StopWatch-UserDemo) V1.0 (MCUI / mooncake-ui), ESP-IDF v5.5.x.

## How it works

Open **BLE MIDI** in the launcher:

1. **Start screen** — a `BLUETOOTH` on/off switch and a `CONNECT` button (also the watch's buttons: A = connect / cancel, B = Bluetooth on/off). CONNECT starts advertising as `StopWatch MIDI`.
   - Service `03B80E5A-EDE8-4B33-A751-6CE34EC4C700` (BLE-MIDI), characteristic `7772E5DB-3868-4112-A1A9-F2669D106BF3` (MIDI I/O), CCCD 0x2902. No pairing, no encryption.
   - The name is in the advertising data; the 128-bit service UUID is in the scan response (both do not fit in 31 octets together).
2. When the FM-1 connects, the app switches to the **IMU screen** and starts sending CCs. The on-screen ball follows tilt, the orbit ball follows twist (integrated yaw), the labels show the acceleration.

## CC map (all learnable on the FM-1)

| CC | Axis | Source | Range |
|---|---|---|---|
| **74** | X tilt | accelerometer X | 64 centre, ±63 over ±0.65 g |
| **71** | Y tilt (inverted) | accelerometer Y | 64 centre, inverted (127 − value) |
| **73** | Z tilt | accelerometer Z | 64 = flat, down to 0 when vertical |
| **75** | Twist (yaw rate) | gyroscope Z | 64 centre, ±384 °/s full scale |
| **76** | Pitch rate | gyroscope X | 64 centre |
| **77** | Roll rate | gyroscope Y | 64 centre |

A CC is only sent when its value moves by 2 counts or more (dead band) and at most one burst per 15 ms — the app is quiet at rest, so the FM-1's MIDI LEARN captures the axis you actually move instead of whichever CC happens to arrive first.

## Controls

- Start screen: tap `BLUETOOTH` (or button B) to switch Bluetooth off/on; tap `CONNECT` (or button A) to start advertising — while searching it reads `CANCEL`.
- Run screen: left button **(A)** locks/unlocks the **Y** axis, right button **(B)** locks/unlocks the **X** axis, a **tap** on the screen locks/unlocks the **rotation** CCs (75, 76, 77). A locked axis holds its last value (and its ball position). Z (73) stays live.
- Hold **A+B** to leave the app: it hangs up and stops advertising.

## MIDI LEARN on the FM-1

1. Hold **GLO** and press **D4** → `LEARN: TURN A KNOB`; turn the knob of the parameter you want to control.
2. Tilt the watch along the axis you want — only that CC moves, so LEARN binds that CC.
3. **OCT+** finishes and saves; **OCT−** clears the entry; **MENU › MIDI › LEARN CLEAR** wipes all learned CCs. CC64 (sustain) and the other reserved CCs (1, 6, 11, 32, 38, 96–101, 120+) can never be learned; CC71/73/74/75 also drive the standard CC map (RES/ATK/CUT/DEC of the track the channel plays) until learned.

## What is in this repo

```
├── app/app_blemidi/           → copy to `main/apps/app_blemidi/` of StopWatch-UserDemo
├── required-shared/app_imu/view/  → the one shared-file change: ImuView::setTapToggleReadings()
│                                   (copy over `main/apps/app_imu/view/` if unmodified upstream)
├── assets/images/icon_blemidi.pam → copy to `main/assets/images/`
├── sdkconfig.defaults.snippet → append to `sdkconfig.defaults`
├── webpage/blemidi-page.html  → the page on the WatchApps site for this app (reference copy)
├── LICENSE
└── README.md
```

## Install into StopWatch-UserDemo

1. Copy `app/app_blemidi` into `main/apps/app_blemidi`.
2. Copy `required-shared/app_imu/view/view.h` and `view.cpp` over `main/apps/app_imu/view/` (adds `ImuView::setTapToggleReadings(false)`; the stock IMU app keeps its behaviour).
3. Copy `assets/images/icon_blemidi.pam` into `main/assets/images/` and add `icon_blemidi` to the `images` list in `tools/asset_baker/assets.cmake`.
4. Append `sdkconfig.defaults.snippet` to `sdkconfig.defaults` (NimBLE host task stack 6144) and make sure NimBLE is enabled (it already is in this firmware).
5. In `main/apps/apps.h` add `#include "app_blemidi/app_blemidi.h"`; in `main/main.cpp` add `GetMooncake().installApp(std::make_unique<AppBleMidi>());`.
6. Build and flash (ESP-IDF v5.5.x):

```bash
idf.py -DIDF_TARGET=esp32s3 build
esptool.py --chip esp32s3 -p <PORT> -b 921600 write-flash 0x20000 build/StopWatch-UserDemo.bin
```

## Ready-to-flash firmware

The full firmware image (one flash, all custom apps including this one) lives in its own repo:
**[m5stopwatch-firmware](https://github.com/stefpappas/m5stopwatch-firmware)**.

```bash
git clone https://github.com/stefpappas/m5stopwatch-firmware
esptool.py --chip esp32s3 -p <PORT> -b 921600 write-flash 0x20000 m5stopwatch-firmware/firmware/StopWatch-UserDemo-full-20261227.bin
```

Flash the app partition at `0x20000` — bootloader, partition table and NVS of the watch stay untouched.
After flashing open the launcher and pick **BLE MIDI** (the dark disc with the Bluetooth rune and pink note).
Bundled third-party libraries and their licences: see `THIRD_PARTY_NOTICES.md` (the image is built without the AGPL-licensed `app_kkavatar`).

## Notes and limits

- **No compass.** The StopWatch's magnetometer path (BMM150 behind the BMI270's aux interface) is left disabled: enabling it returned no data and its aux I²C reads collided with the rest of the shared bus, freezing the chip.
- **Don't pair from Android settings** — the watch has no pairing/encryption; Android's system pairing UI does not support BLE-MIDI anyway. Use a BLE-MIDI app (e.g. Google's *MIDI BLE Connect*, or nRF Connect to inspect the service).
- With the FM-1's **AUTO CONNECT ON** (default) the FM-1 is the scanner, so it is not visible to a phone; with **AUTO CONNECT OFF** it advertises as `FM1-XXXX` instead. One link at a time.
- The app logs `a=(x,y,z) g=(x,y,z)` every 2 s on the serial console (115200) and `adv start rc`, `connected`, `disconnected reason`, `lock x/y/rot` on state changes.
- NimBLE's per-notify INFO log is silenced in the app (`esp_log_level_set("NimBLE", ESP_LOG_WARN)`).
- The firmware image published in [m5stopwatch-firmware](https://github.com/stefpappas/m5stopwatch-firmware) is built **without** the private `app_chat` and `app_voice` apps (their default server host was a local address); every other app is included.

## License

MIT — see [LICENSE](LICENSE) (Copyright (c) 2026 stefpappas and M5Stack Technology CO LTD).

## Support the project

- ♥ **GitHub Sponsors:** https://github.com/sponsors/stefpappas
- ☕ **Ko-fi:** https://ko-fi.com/watchapps
- **Parts used / affiliate links:** https://m5stopwatch-apps.web.app/apps/blemidi (buying through them supports development at no extra cost)
