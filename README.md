# Warhammer 40K: Vox Relay

[한국어](REAME.KR.MD)

[![Release](https://img.shields.io/github/v/release/0x0w1/warhammer-40k-vox-relay?label=release)](https://github.com/0x0w1/warhammer-40k-vox-relay/releases/latest)
![Galaxy Fit3: supported](https://img.shields.io/badge/Galaxy_Fit3-supported-brightgreen)
![Galaxy Fit2: not supported](https://img.shields.io/badge/Galaxy_Fit2-not_supported-lightgrey)
![Galaxy Fit: not supported](https://img.shields.io/badge/Galaxy_Fit-not_supported-lightgrey)
![Galaxy Watch: not supported](https://img.shields.io/badge/Galaxy_Watch-not_supported-lightgrey)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-blue)](LICENSE)

Unofficial Warhammer 40,000 fan firmware for the Galaxy Fit3. It replaces the watch face and app list with a vox terminal.

![Six rotating helmet watch faces](fit3/fw/media/watch-faces.gif)

- Six helmet themes with time, steps, heart rate, stress and battery
- Phone notifications typed out on a full-screen terminal, in English and Korean
- The stock apps in matching colors. Most app titles open the original screen.
- In Calendar, tap the selected date again or tap the event at the bottom. Use the top arrows to change days and the lower arrows to browse events. Tap MONTH to return or the month view's title to jump to today.
- In Health, tap a summary row to open the original steps, heart rate or stress details.
- Swipe the hourly forecast left or right in Weather. Drag hours and minutes separately in Set Alarm, or tap the digits.

## Install

Only `SM-R390` on Samsung firmware `R390XXU0AZA3` is supported. You need your own copy of that stock firmware and [fit3-toolkit](https://github.com/yksen/fit3-toolkit).

```sh
python3 -m venv --system-site-packages build/fit3/venv
build/fit3/venv/bin/python -m pip install zopfli==0.4.3
make fit3-fw STOCK=/path/to/stock-aza3.bin
```

Follow the [installation guide](fit3/fw/README.md#빌드와-설치) (Korean) to flash it. **Flashing can brick the watch, and the first flash requires a reset.** Keep the stock package so you can restore it.

## License

[GPL-3.0-or-later](LICENSE). Font licenses are in [`third_party/`](third_party/). Warhammer 40,000 is a trademark of Games Workshop, which is not affiliated with this project.
