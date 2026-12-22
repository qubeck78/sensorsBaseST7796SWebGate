# Weather station plan

- **Part 1:** Claude usage widget (lite) on the LCD. Built, long-run test left.
- **Part 2:** AI-generated weather backgrounds. Built and tested, long-run test left.

# Part 1: Claude usage widget

Date: 2026-12-22. Status: working end to end (steps 1 to 5). Left: the full test (step 6).

## Goal

Show a small version of the Claude taskbar widget on the weather station: Neko the cat, whose animation shows what
Claude Code is doing, plus two bars for the 5-hour and 7-day limits.

## Findings

### Board and build

| Item | Value |
|---|---|
| Port | COM7 (CH9102 USB serial). The other COM ports are Bluetooth links, plus the built-in COM1 |
| Chip | ESP32-D0WD-V3 rev 3.0, 240 MHz, 16 MB flash, 4 MB PSRAM |
| Display | ST7796S, 480 x 320, 16-bit colour, SPI at 40 MHz |
| Toolchain | `arduino-cli` 1.2.0 bundled with Arduino IDE 2, ESP32 core 3.3.0 |
| Board options | `esp32:esp32:esp32:PSRAM=enabled,FlashSize=16M,PartitionScheme=fatflash` |
| Program size | 1,189,911 of 2,097,152 bytes (56%), so 907 KB free |
| Static RAM | 54,864 of 327,680 bytes (16%) |

Checked on the board after flashing:

- The upload was hash-verified, and the partition table is the same as before.
- It boots, finds the PSRAM, joins WiFi and downloads the forecast, with no crash in the 30 s boot log.
- The web server answers at `http://192.168.50.10/` (fixed address).

Build and upload from the project folder, in PowerShell:

```powershell
$cli   = "$env:LOCALAPPDATA\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
$cfg   = "$env:USERPROFILE\.arduinoIDE\arduino-cli.yaml"
$fqbn  = "esp32:esp32:esp32:PSRAM=enabled,FlashSize=16M,PartitionScheme=fatflash"
$build = "$env:TEMP\weatherstation-build"   # keep this folder: later builds reuse it

& $cli --config-file $cfg compile --jobs 0 -b $fqbn --build-path $build .
& $cli --config-file $cfg upload -p COM7 -b $fqbn --input-dir $build .
```

A build from scratch took about 3 minutes.

### How the firmware worked before the widget

- `loop()` handles web requests, redraws the whole screen into a PSRAM buffer, sends all of it to the LCD, then waits
  100 ms.
- Sensors push their readings with HTTP GET to `/sensors/env.html` and `/sensors/geiger.html`. Claude data can arrive
  the same way.
- Fonts and backgrounds come from the SD card. The `14seg_16` font has all the characters the widget needs.
- **The screen updates only about 3 times a second.** Web requests take a steady 320 ms, which is one pass of the loop.
  Sending a full screen takes at least 61 ms of that and the fixed wait takes 100 ms. This is too slow for the cat.

### How the PC widget works

- It is a C# (.NET 9) app that reads the limits from `claude -p "/usage"` and the session state from
  `~/.claude/sessions`. Both work on this PC now.
- It already works out the five moods we need: idle, working, attention, done, asleep.
- Neko is drawn as smooth vector shapes in a 48 x 48 space. The `qbkGf` library has no filled curves or smooth edges, so
  the drawing code cannot be moved over directly.
- `Program.cs` can already render every mood to a PNG, which is a good base for exporting frames.

## Design

```
PC: ClaudeWidget  --HTTP GET, on change and every 30 s-->  ESP32: /claude/usage.html  -->  LCD strip
```

### 1. Data

The PC pushes to the board. The board cannot read Claude usage itself, and pushing needs no open port on the PC.

`GET /claude/usage.html?mood=working&p5=28&r5=1798000000&p7=41&r7=1798500000`

| Parameter | Meaning |
|---|---|
| `mood` | `idle`, `working`, `attention`, `done` or `asleep` |
| `p5`, `p7` | Percent used of the 5-hour and 7-day limits; left out when unknown |
| `r5`, `r7` | Reset times in Unix seconds; the board has network time and counts down itself |

- Only these values are sent. The account email and project names stay on the PC, because this is plain HTTP.
- If nothing arrives for 90 s (PC off or asleep), the cat sleeps and the bars are dimmed.

### 2. The cat

The real Neko drawing is exported from the PC widget as ready-made frames in one file, `sd/neko.gfa`. The board loads it
from the SD card into PSRAM at boot. Without the file the strip still works, just without the cat.

- 72 frames of 72 x 72 pixels: five moods plus a paw wash that is mixed into idle. 933 KB.
- 16-bit colour plus 4-bit transparency, so the edges are smooth on any background.
- The file layout is described in `FrameExport.cs` in the widget project.

To make the file again, build the widget project and run the command below, then copy the file to the SD card:

```powershell
ClaudeWidget.exe --export-frames neko.gfa --character Neko
```

### 3. Screen layout

Move the radiation reading from y = 230 to y = 190. It then lines up under IN (110) and OUT (150), and leaves a free
strip across the full width.

```
y=15   [weather icon]                       12:34:56
y=65   [            ]                      22:12:2026
y=110  [            ]   IN:   21,5 C  45 %  120 L
y=125      3 C
y=150                   OUT:  2,1 C  80 %  0 L
y=170    1015 hPa
y=190                   0,12 uSV/h                      <- moved up
y=216  +------+   5h  [#####-------------]   28%   4h 12m
       | Neko |
y=288  +------+   7d  [########----------]   41%   5d 14h
y=295                 scattered clouds
```

Bars use the PC widget's colours: purple, amber from 80%, red from 95%. By the measured font widths, a row fits with a
bar of about 160 pixels.

### 4. Smooth animation

- The full screen is redrawn when new data arrives, and otherwise every 15 s. This takes 0.22 s, during which the cat
  pauses.
- In between, only the clock (once a second) and the cat are redrawn. Sending the cat takes 5 ms.
- Measured: 8.6 frames a second while typing, against 8.9 by design.
- The WiFi restart timer now uses real time: the board restarts after 5 minutes without WiFi.

### Left out of the lite version

Other characters, sound, the details card, the session list, and the worried cat at 80% (the bar colour shows this).

## Steps

1. **Done - firmware data:** `/claude/usage.html` and the stored state.
2. **Done - firmware strip:** bars, percentages and countdowns; radiation reading moved up.
3. **Done - frame export:** `--export-frames` in the PC widget; the file is on the SD card.
4. **Done - firmware cat:** animation with transparency and the faster redraw.
5. **Done - PC push:** `WeatherStation.cs` in the PC widget sends in the background when something changes and every 30 s,
   and tries again 10 s after an error. The board address is `WeatherStation` in
   `%USERPROFILE%\.claude-widget\settings.json`. Limits older than 25 minutes are left out, so the bars show `--`.
6. **Full test:** every mood with real sessions, PC off, WiFi loss, and an overnight run.

Steps 1 to 4 were checked with made-up values and screenshots read back from the board: all five moods, 28%, 86%, 97% and
100%, an expired reset, a missing limit, an unknown mood, and no data for 90 s.

The firmware code is in `claudeWidget.cpp/.h`, with small edits to `CSensors`, `ui` and the `.ino`.

## Problems found in the existing code

None of these stop the widget.

| Priority | Problem | Suggested fix |
|---|---|---|
| Done | The WiFi password was in the `.ino` | Moved to the git-ignored `secrets.h`; `secrets.h.example` shows the format |
| High | The OpenWeather API key is now in `secrets.h` too, but the first two commits on GitHub still contain it | Replace the key if the repository is or was public |
| Done | The memory pool was told it has 3.95 MB but only 3.92 MB is allocated, so a nearly full pool would have written about 31 KB past the end | Both now use `PSRAM_POOL_SIZE` |
| Medium | A missing SD file is reported as "ok" at boot, because the `qbkGf` loaders return 0 when a file cannot be opened | A missing weather background now gives a plain gray one; the other files are still not checked |
| Done | The forecast task changed text (`String`) values while the screen code read them, which could occasionally crash | The task only downloads; the main loop copies the values when it is finished |
| Low | `TFT_RST` is GPIO 35, which is input-only. This causes the `gpio` error at boot, and the reset line is never driven | Use -1 if reset is tied to the board's reset |
| Done | Night fog (`50n`) showed the daytime sun and night snow (`13n`) showed the fog icon | Both have the right icon now |

## Decisions made

1. The radiation reading moves up to make room for the strip.
2. The PC widget project is changed too, for the frame export and the push.
3. The board has a fixed address: `http://192.168.50.10`.

# Part 2: AI-generated weather backgrounds

## Goal

Show a background picture that matches the current weather, time of day and season, set in nature, a village or a city.
The board asks for and downloads the picture itself, without a PC.

## What was there before

- Nine 480 x 320 backgrounds on the SD card, but the firmware uses only six: clear, cloudy and rainy, each for day and
  night. Snow, thunderstorms and fog all show the rain picture. There is nothing for dawn or dusk; `clearsunset.gbm`,
  `clearnight2.gbm` and `landscape.gbm` are never shown.
- The firmware chooses by OpenWeather's icon code, which is coarse. The same reply also has a precise condition number
  (such as 500 light rain, 601 snow, 741 fog), cloud cover, wind, temperature, sunrise and sunset. No extra weather
  request is needed.
- The "current" weather is the first 3-hour forecast slot, so it can be up to 3 hours ahead of what is outside.

## Chosen service: Pollinations, "Free API Classic"

`GET https://image.pollinations.ai/prompt/{description}?width=480&height=360&seed={number}`

| Service | Free use | Works directly on the ESP32 | Verdict |
|---|---|---|---|
| **Pollinations Classic** | No account or key. One picture per 45 s per network, up to 768 x 768 | Yes: one GET request returns a baseline JPEG in the size we ask for | **Chosen** |
| Cloudflare Workers AI (FLUX.1 schnell) | 10,000 units a day, far more than needed. Needs an account and a token | Yes, with more work: the JPEG comes as Base64 text inside JSON, and the documentation gives no way to set the size | Backup |
| AI Horde | No account needed, run by volunteers | Poorly: a job queue, with waits of 40 s to 6 min when checked | Rejected |
| Pollinations main API | Needs a key and credit; no recurring free credit found in its documentation | Yes | Rejected |

Checked on 2026-12-22 from this PC:

- Pictures arrive in 3 to 5 s, as 24 to 32 KB files.
- Asking too soon gives error 402. When the service is busy it gives error 503, and that try still counts towards the
  45 s limit.
- **Only 4 of 8 tries that were within the limit gave a picture;** the other 4 got the busy error. This was a short test
  at one time of day, but the board has to expect several tries per picture.
- Rain in a village, snow in a city and a storm over a city all matched their descriptions. One picture had thin black
  bars at the top and bottom.
- **Each picture has a "pollinations.ai" mark in the bottom right corner,** about 135 x 20 pixels, and `nologo=true` does
  not remove it. It takes the bottom 25 rows, so the board asks for a picture 360 pixels high and shows only the top
  320.

Risk: this is a free service with no guarantee, and it may change or stop. The board must therefore always work without
it; see "When something fails". If it turns out too unreliable, Cloudflare is the backup.

Sources: [Pollinations API docs](https://gen.pollinations.ai/docs),
[Cloudflare pricing](https://developers.cloudflare.com/workers-ai/platform/pricing/),
[Cloudflare FLUX.1 schnell](https://developers.cloudflare.com/workers-ai/models/flux-1-schnell/).

## Design

### 1. Describing the scene

The board builds one English sentence from five parts:

| Part | Taken from | Examples |
|---|---|---|
| Weather | Condition number | clear sky, scattered clouds, overcast, drizzle, light or heavy rain, thunderstorm with lightning, sleet, snow, fog |
| Time of day | Clock compared with sunrise and sunset | night, dawn, morning, midday, afternoon, sunset, dusk |
| Season | Month | bare trees in winter, blossom in spring |
| Setting | Changes with every new picture | nature, small village, old city |
| Style | Fixed | wide landscape photo, soft muted colors, no text, no people |

Example: *Light rain on a winter evening after dark, small central European village, wet road, glowing windows, wide
landscape photo, realistic, soft muted colors, no text, no people*

Snow on the ground is mentioned only when it is snowing. Only this sentence is sent: no coordinates, town name or sensor
readings.

### 2. When to get a new picture

- When the kind of weather or the time of day changes, and otherwise once an hour. That is roughly 25 to 40 a day.
- After an error, wait at least 60 s, or longer if the service asks for it. The 10 s that the busy error suggests is too
  short, because of the 45 s limit.
- After 5 failed tries in a row, use a saved picture and try again after 15 minutes. If half the tries fail, as in the
  test, 5 tries give a picture about 97% of the time.

### 3. Download and display

1. A background task on the other processor core downloads the JPEG into PSRAM (limit 200 KB).
2. The JPEG decoder built into the ESP32 chip (`tjpgd`) unpacks the top 320 rows into a second background buffer (307 KB).
3. When the whole picture is ready, the main loop swaps the two buffers and does one full redraw. The clock and the cat
   keep running until then.

About 1.8 MB of PSRAM is still free, and this needs about 0.5 MB. Pictures are darkened slightly while unpacking, so the
white text stays readable on snow and bright sky.

The server's certificate is checked. Weather descriptions that do not fit on the screen use a smaller font.

### 4. Keeping pictures on the SD card

Each good picture is saved as `/ai/{weather}-{time}-{season}-{setting}.jpg`, replacing the older one of the same kind. The
whole set is at most 924 pictures, about 30 MB; the card has 7.5 GB free. Broken files are deleted, and so are older
480 x 320 pictures with the mark, when the board next tries to use them.

### 5. When something fails

The board uses the first of these that works:

1. A new picture from the service
2. A saved picture from the SD card with the same weather and time of day
3. Today's `.gbm` backgrounds

A broken, wrongly sized or unfinished download is thrown away, and the current background stays.

## Steps

1. **Done - weather details:** condition number, sunrise and sunset; both icons; safe handover from the forecast task.
2. **Done - scene description:** tested on the PC for every condition number and all 924 combinations.
3. **Done - download and decode**
4. **Done - SD card copies and fallbacks**
5. **Done - readability:** pictures brighter than an average level of 95 (of 255) are darkened to that level.
6. **Left - long run:** 24 hours, checking the hourly change, the number of pictures, free memory and restarts.

The code is in `aiBackground.cpp/.h` and `aiScene.cpp/.h`.

Measured on the board:

| What | Result |
|---|---|
| Download | 4 to 5 s |
| Decode and darken | 0.21 to 0.30 s, in the background |
| Longest pause of the cat | About 0.4 s normally, 1.3 s once in a run that saved a new picture to the SD card |
| Lowest free internal memory | 109 KB |

Tested with real downloads (light rain at sunset, snow at midday) and with simulated failures: busy service, saved picture
used, no saved picture, and broken files on the card. Not tested: a real internet outage and the hourly change.

## Decisions made

1. Pollinations, with its corner mark cropped off, and despite its busy periods. Cloudflare stays the backup.
2. The setting changes with every new picture: nature, village, city.
3. Realistic photos.
