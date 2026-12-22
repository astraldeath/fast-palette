# Fast Palette

A Windows 11 launcher, calculator, and search palette built with C++ and Qt Widgets. One portable executable, no installation or runtime extraction.

## Use

Download `FastPalette.exe` from [Releases](https://github.com/astraldeath/fast-palette/releases/latest) and run it. The app stays in the system tray. App listings and icons are cached locally, with icons for frequently used apps preloaded and changes indexed in the background.

- Tap a Windows key or press **Ctrl+Alt+Space** to open.
- Type to search or calculate. **Enter** launches or copies; **Escape** closes.
- Click **Copy** beside a calculation, conversion, or timestamp to copy the full result, even when the preview is shortened.
- Open **Settings** to change shortcuts, add portable apps, or enable launch at sign-in.
- Under **Settings → Search**, toggle each module, choose its prefix, or restrict it to prefixed searches.
- Right-click a result for actions. **Ctrl+Shift+Enter** runs as administrator, **Ctrl+Enter** opens its containing folder, and **Ctrl+Shift+C** copies its path.
- A direct executable launch ranks first when it’s the only match, you’ve launched it more often than every other match, or you type `.exe`. For example, use `notepad.exe` to put the executable ahead of the Notepad app.
- Create named app, folder, or command shortcuts under **Settings → Aliases**. Enter arguments separately from the target.
- Search settings by name (`Bluetooth`, `Windows Update`), or open paths like `%appdata%` and `C:\Users`. **Paths and commands** also resolves Run commands such as `winver.exe`, `services.msc`, `appwiz.cpl`, `cmd /k ver`, and `shell:Startup`. Use `path` to search only this module.
- Enable **Everything** to search its index while Everything is running. Its prefix (default `? `) shows only Everything results. Enable **Only with prefix** to exclude it from ordinary searches. Everything syntax passes through unchanged, including `ext:pdf`, `size:>1mb`, wildcards, Boolean operators, and `regex:`.
- Configured Windows shortcuts replace their normal action while the app runs. Other shortcuts pass through. Windows security shortcuts remain reserved.

### Calculator

Type an expression directly or use the default `=` prefix. Try `2π`, `2(3+4)`, `sqrt(81)`, `2^10`, `100!`, or `sin(pi/2)`. The calculator accepts `+ - * / ^ % !`, pasted `× ÷ − √`, parentheses, `pi`, `e`, `sqrt`, `abs`, `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `ln`, `log`/`log10` (base 10), `round`, `floor`, `ceil`, and `trunc`. Factorials accept 0–170.

- `15% of 80` gives 12. A standalone percentage is a fraction, so `10%` gives 0.1 and `200+10%` gives 200.1.
- `round(12.345, 2)` gives 12.35. With a decimal comma, use `round(12,345; 2)`.
- `log2(1024)` gives 10. Use `min(3, 1, 2)` or `max(10, 100)` to compare numbers. Use a semicolon between arguments when commas could be ambiguous, as in `min(1,000; 2,000)` with US grouping.
- `17 mod 5` and `mod(17, 5)` both give 2. A nonzero remainder takes the sign of the divisor, so `-17 mod 5` gives 3.
- Paste fractions directly. Both `2½ + ¼` and `2 + 3⁄4` give 2.75.
- Trigonometric results show the angle mode. Radians are the default. Enable degrees in Search settings or type `sin(30°)`. Expressions such as `sin(30°)+sin(pi/2)` show both modes when the default is radians.
- Results use system number separators and expand scientific notation. Copy keeps the local decimal separator and omits grouping. Integer arithmetic supports exact signed 64-bit results. Scientific functions use floating point.

### Unit conversions

Type a measurement or use the default `conv` prefix. Omit the amount for one unit, as in `kg to lbs`.

| Measurement | Examples |
| --- | --- |
| Length and height | `10 km` gives miles, `0.1 mm` gives inches, and `180cm to ftin` gives feet and inches. Try `5′11½″ to cm` or `1/2 in to mm`. A length destination makes `6ft2 to cm` mean six feet two inches. |
| Weight and temperature | `100 mg to g`, `1 kg 500 g to lb`, `72f to c` |
| Duration and speed | `1h30m to min`, `1m30s to s`, `90 mins to hours`, `2 weeks to days`, `60 mph to km/h`, `1 meter per second to mph`. In a duration, `m` means minutes. In `1m30cm` it means meters. |
| Area and volume | `100 sqft to m²`, `6ft2 to m^2`, `1 m^3 to ft^3`, `1 cubic meter to L`, `1 gallon to liters`, `1 imperial gallon to liters`, `1 metric cup to ml`. The palette labels unqualified gallons and cups as US customary. |
| Storage and transfer rates | `2gb to mb` uses decimal bytes. `1 GiB` is 1,024 MiB, while `1 Gib` is 128 MiB. Try `1 MiB/s to MB/s`. Case matters for rates. `2 MB/s` or `2 MBps` gives `16 Mbps`, while `2 mbps` or `2 mb/s` gives `0.25 MB/s`. |

### Currency and timestamps

Convert fiat or crypto: `usd to yen`, `100 usd to won`, `5 btc to usd`, or `5 btc to xmr`. Omit the amount for 1. The Currency module uses keyless [daily exchange rates](https://github.com/fawazahmed0/exchange-api), shows their date, and caches them for up to seven days offline. Its default prefix is `fx`.

Convert Unix timestamps: `unix 1700000000`, `unix 1700000000123ms`, `2026-10-06 to unix`, or `now to unix ms`. Dates default to UTC; append `to local` for local time. ISO dates accept explicit timezone offsets. Toggle **Timestamps** or change its `unix` prefix under Search settings.

Settings are stored in `HKCU\Software\FastPalette`. After moving the executable, run it once to update launch at sign-in. Use the tray menu to exit.

Updates install automatically when the palette and Settings are closed. Turn this off or check manually under **Settings → Updates**. Updating verifies the release checksum, replaces the portable executable in place, and restarts it; its folder must be writable. Versions before 1.2.0 need one manual download to get the updater.

## Build

Requires Visual Studio C++ Build Tools, Windows SDK, CMake 3.24+, Ninja, and Git.

```powershell
./build.ps1
./tools/package.ps1
```

The first build compiles static Qt; subsequent builds reuse it. Close Fast Palette before building. The build runs the test suite; packaging creates `dist/FastPalette.exe`.

See [distribution](docs/distribution.md) for packaging and Qt source/relink materials.

## Releases

Push to `main` with Conventional Commits: `fix:` or `perf:` bumps the patch version, `feat:` bumps minor, and `!` or `BREAKING CHANGE:` bumps major. Other commits do not release. Pushing a `vMAJOR.MINOR.PATCH` tag publishes that version directly. Releases include the executable, SHA-256 checksum, and Qt relink kit.
