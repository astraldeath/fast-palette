# Fast Palette

A portable Windows 11 launcher, calculator, and unit converter built with C++ and Qt Widgets.

## Get started

1. [Download **FastPalette.exe**](https://github.com/astraldeath/fast-palette/releases/latest) and run it. No installation or runtime extraction required.
2. Tap either **Windows key** or press **Ctrl+Alt+Space**. The palette opens on the monitor under your pointer.
3. Type an app name, command, or calculation. Press **Enter** to launch or copy.

**Esc** hides the palette. Use the system tray menu to exit.

### Result actions

| Action | Shortcut |
| --- | --- |
| Show available actions | Right-click a result |
| Run as administrator | **Ctrl+Shift+Enter** |
| Open containing folder | **Ctrl+Enter** |
| Copy path | **Ctrl+Shift+C** |

**Copy** always copies the full calculation, conversion, or timestamp, even from a shortened preview.

## Search and launch

Type directly or use a prefix to search one module. In **Settings → Search**, enable modules, customize prefixes, or choose **Prefix only** to exclude a module from ordinary searches.

| Module | Default prefix | Example |
| --- | --- | --- |
| Applications | `app` | `app notepad` |
| Windows Settings | `win` | `win Bluetooth` |
| Paths and commands | `path` | `path %appdata%`, `path cmd /k ver` |
| Aliases | `@` | `@ work` for a saved alias |
| Everything | `?` | `? ext:pdf size:>1mb` |
| Calculator | `=` | `=2(3+4)` |
| Unit conversions | `conv` | `conv 60 mph to km/h` |
| Currency | `fx` | `fx 5 btc to usd` |
| Timestamps and time zones | `unix` | `unix 1700000000`, `unix 4pm to PST` |

**Commands.** Try `services.msc`, `shell:Startup`, or `C:\Users`. A direct executable ranks first when it’s the only match, it has more launches than every other match, or you type `.exe` as in `notepad.exe`.

**Everything.** Enable the module and keep Everything running. Search syntax passes through unchanged, including wildcards, Boolean operators, and `regex:`.

## Calculator

| Try | Result |
| --- | --- |
| `15% of 80` | 12 |
| `200+10%` | 200.1 because `10%` means 0.1 |
| `2½ + ¼` or `2 + 3⁄4` | 2.75 |
| `round(12.345, 2)` | 12.35 |
| `17 mod 5` or `mod(17, 5)` | 2 |
| `-17 mod 5` | 3 (remainder follows the divisor’s sign) |
| `log2(1024)` | 10 |
| `sin(30°)` or `sin(pi/6)` | 0.5 in the default radians mode |

- **Separators** — Use `round(12,345; 2)` with decimal commas or `min(1,000; 2,000)` with US grouping. Copy preserves the local decimal separator and omits grouping.
- **Precision** — Integer arithmetic supports up to 4,096 digits and factorials through `1000!`. Fractions stay intact during arithmetic. Try `sqrt(10^400)` or `log10(10^500)`. Most other scientific functions use floating point.
- **Long results** — Try `10^500+7`. The preview shows both ends of the number and a compact scientific notation summary. Copy keeps the full result. Recurring decimals such as `1/3` are marked approximate.
- **Angles** — Switch to degrees in **Settings → Search** or add `°` to an angle. Results show the modes used.

<details>
<summary>Operators, constants, and functions</summary>

- Arithmetic and constants — `+ - * / ^ % !`, `× ÷ − √`, parentheses, `π`, `pi`, `e`
- Numeric functions — `sqrt`, `abs`, `min`, `max`, `mod`, `round`, `floor`, `ceil`, `trunc`
- Logarithms — `ln`, `log2`, `log` and `log10` (base 10)
- Trigonometry — `sin`, `cos`, `tan`, `asin`, `acos`, `atan`

</details>

## Conversions

Omit the amount for one unit, as in `kg to lbs`. Combine measurements from largest to smallest.

| Measurement | Examples |
| --- | --- |
| Length and height | `180cm to ftin`, `5′11½″ to cm`, `1/2 in to mm` |
| Weight and temperature | `100 mg to g`, `1 kg 500 g to lb`, `72f to c` |
| Duration and speed | `1h30m to min`, `1m30s to s`, `60 mph to km/h` |
| Calendar units | `1 yr 6 mo to days`, `1½ decades 1 ns to ns`, `1 leap year to hours` |
| Subseconds | `1s 2ms 3µs 4ns to ns`, `1 ps to fs`, `1 fs to attoseconds` |
| Elapsed time | `3661 seconds to hms` gives `01:01:01`. `01:30:45` gives 5,445 seconds. |
| Area and volume | `100 sqft to m²`, `1 m^3 to ft^3`, `1 imperial gallon to liters`, `1 metric cup to ml` |
| Storage and rates | `2gb to mb`, `1 GiB to MiB`, `1 MiB/s to MB/s` |

**Units in context.** `m` means minutes in `1m30s` and meters in `1m30cm`. Use `6ft2 to cm` for height or `6ft2 to m^2` for area. Gallons and cups default to US customary units.

**Time.** Durations range from attoseconds (`as`) to millennia. Microseconds accept `us`, `µs`, and `μs`. Clock input uses `HH:MM` or `HH:MM:SS`. Hours can exceed 23, and seconds can include a fraction, as in `25:00:00.125 to ms`.

**Calendar units.** A fortnight is 14 days. A year averages 365.2425 days, with 12 months per year and three months per quarter. For fixed durations, use `common year` or `365-day year` for 365 days and `leap year` for 366 days.

**Data.** `gb` and `mb` use decimal bytes. Case matters. `1 GiB` is 1,024 MiB and `1 Gib` is 128 MiB. `2 MB/s` gives 16 Mbps and `2 mbps` gives 0.25 MB/s.

### Time zones

Type `4pm to PST` or `4pm PST` to convert 4 PM in your computer’s local time zone to Pacific Standard Time. For 24-hour time, `16 to PST` and `16 PST` both mean `16:00 to PST`. The result follows the input format and indicates when the date changes.

| Query | Meaning |
| --- | --- |
| `9 to PST` | Convert 09:00 local time to Pacific Standard Time |
| `16:30 to Tokyo` | Convert 16:30 local time to Tokyo time |
| `16 UTC to PT` | Convert 16:00 UTC to Pacific time |
| `4pm ET to PT` | Convert Eastern to Pacific time using daylight-saving rules |
| `11:45 PM PST to JST` | Show the next day’s time in Japan |
| `2026-07-15 4pm America/New_York to London` | Use the zone rules on a specific date |
| `09:00 UTC+05:30 to local` | Convert a fixed offset to your local time |

Without a date, Fast Palette uses today in the source zone. `PST` always means UTC−08:00 and `PDT` means UTC−07:00. Use `PT` or `Los Angeles` for automatic seasonal changes. The detail line shows the offsets applied. If a clock change repeats an hour, specify the source UTC offset to choose the intended time.

### Currency and timestamps

- **Fiat and crypto** — Try `usd to yen` or `5 btc to xmr`. [Daily rates](https://github.com/fawazahmed0/exchange-api) show their date, need no API key, and stay cached offline for seven days.
- **Unix time** — Try `unix 1700000000123ms`, `2026-10-06 to unix`, or `now to unix ms`. Dates default to UTC. Append `to local` for local time. ISO dates accept explicit offsets.

## Settings and updates

- **Settings** — Change shortcuts, add portable apps, or enable **Launch at sign-in**. Configured Windows shortcuts override their usual actions while Fast Palette runs. Security shortcuts stay reserved.
- **Aliases** — Name an app, folder, or command. Enter arguments separately from the target.
- **Updates** — Turn off automatic updates or check manually. Once the palette and Settings close, the updater verifies the checksum, replaces the executable, and restarts the app. Its folder must be writable. Versions before 1.2.0 require one manual download.

Fast Palette stores settings in `HKCU\Software\FastPalette`, caches apps and icons locally, and indexes changes in the background. After moving the executable, run it once to refresh the sign-in path.

## Build and release

Close Fast Palette and install Visual Studio C++ Build Tools, Windows SDK, CMake 3.24+, Ninja, and Git.

```powershell
./build.ps1
./tools/package.ps1
```

The build compiles static Qt once, reuses it on later runs, and runs the test suite. Packaging creates `dist/FastPalette.exe`. See [Distribution and Qt licensing](docs/distribution.md) for the matching source and relink kit.

Push Conventional Commits to `main` for automatic releases. `fix:` and `perf:` bump the patch version, `feat:` bumps minor, and `!` or `BREAKING CHANGE:` bumps major. Other commits skip publication. Push a `vMAJOR.MINOR.PATCH` tag to publish a specific version. Each release includes the executable, SHA-256 checksum, and Qt relink kit.
