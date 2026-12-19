# HyperDRM

Ambient Light for webOS, Hyperion and HyperHDR. An own webOS app and native ARM service that reads LG color histograms and sends spatial LED colors to a configurable Hyperion or HyperHDR receiver.

![HyperDRM logo](app/icon.png)

## License

The project adopts the [MIT License](LICENSE) for material the maintainer has the right to license and for new contributions submitted under MIT. Earlier third-party contributions are not covered by this grant unless their rights holders have authorized MIT licensing; see [license scope](LICENSE-NOTICE.md). Separately installed software and platform libraries retain their own licenses.

## Features

- Spatial colors from 16 LG histogram regions, rendered either as interpolated transitions along the screen perimeter or from measured region rectangles.
- Opt-in rectangle geometry computes histogram means and spatial blends in linear light.
- LED count, ordering and screen rectangles read from the receiver at startup and refreshed every five seconds without capture restart. No fixed 200-LED layout; layouts with 50 and 500 LEDs were tested.
- Automatic detection of top/bottom black bars on the calibrated LG G4.
- Bounded last-color hold on empty/failed histogram reads, real black detection and 500 ms source transitions using a raw receiver LED subscription.
- Guided full-screen video calibration for additional TV models, with review before saving and a four-color validation video.
- Original saturation and brightness (both gains 1.0).
- Start, stop, status and persistent boot autostart switch in the TV app.
- Configurable IPv4/IPv6 receiver and JSON TCP port, optional token authentication, priority 149, up to 10 updates per second.

## Requirements and limits

HyperDRM was developer-tested on a rooted LG G4 with Homebrew Channel. The table below lists the reported TV and firmware combinations and what was verified on each. Hyperion 2.0.16 and HyperHDR 22.0.0 were tested on that TV. The native service requires root elevation and the TV's Luna, GLib and JSON-C libraries.

Capture requires a working LG histogram API in `libvtcapture.so.1`. The service loads `vtCapture_initHistogram`, `vtCapture_setPresetHistogram`, `vtCapture_getHistogram` and `vtCapture_finalizeHistogram` from that library. The library can ship without these functions or export them with a stub initializer, as reported for the C2 on firmware 23.25.55. [Issue #7 diagnostics](https://github.com/matze19999/HyperDRM/issues/7#issuecomment-7667793421)

The bundled ARM service in HyperDRM 0.13.4 requires the `GLIBC_2.34` symbol version. If the TV's glibc does not provide it, the dynamic loader stops the service before it can check the capture libraries. This requirement applies to the shipped executable. Building against a compatible glibc can address the loader error. Capture still requires LG's histogram API.

| TV model | webOS / SDK | Firmware | Test source | Result |
| --- | --- | --- | --- | --- |
| LG OLED77C2PUA (C2, rooted) | 24 (SDK 9.2.2-61) | 23.25.55 | Community test by [venku122](https://github.com/venku122) in [issue #7](https://github.com/matze19999/HyperDRM/issues/7) | Incompatible on this firmware. HyperDRM 0.15.12 started as root, but histogram initialization failed and produced no samples. |
| LG OLED77C2PUA (C2, rooted) | 25 (SDK 10.2.1-5202) | 33.22.52 | Community test by [venku122](https://github.com/venku122) in [issue #7](https://github.com/matze19999/HyperDRM/issues/7#issuecomment-7667793421) | HyperDRM 0.15.12 captured all 16 histogram regions. Guided calibration and the four-corner check passed with HyperHDR v22 over JSON and 300 virtual LEDs. PS5 HDR10 color output was also verified. |
| LG OLED65G42LW (G4, rooted) | 25 (SDK 10.2.2-57) | 33.22.75 | Developer testing | Histogram capture and LED output with HyperHDR tested. |
| LG OLED65G42LW (G4, rooted) | 26 (SDK 11.2.0) | 43.21.71 | Developer testing on 2026-11-29 | HyperDRM 0.15.11 started successfully, and HyperHDR acknowledged histogram color updates over JSON. |
| LG OLED55C3LA | 26 | 43.21.71 | Community test by [megtomek](https://github.com/megtomek), reported on 2026-11-11 in [issue #2](https://github.com/matze19999/HyperDRM/issues/2) | User reports that HyperDRM works as expected, with no issues encountered |
| LG OLED65C5ELB (C5, rooted) | 26 (SDK 11.2.0) | 43.21.96 | Community test, reported on 2026-12-14 | HyperDRM 0.15.12 installed via Homebrew Channel. Histogram color output verified in DRM apps (including Disney+) and on HDMI with local HyperHDR (JSON, port 19444) and a physical LED strip. Guided calibration and all four corners passed. The required histogram API and `GLIBC_2.34` were available. |
| LG OLED65C6PSA (C6, rooted) | 26 (SDK 11.2.0) | 43.21.63 | Community test by [luisgcoss](https://github.com/luisgcoss) in [issue #6](https://github.com/matze19999/HyperDRM/issues/6) | Histogram color output during DRM playback on 0.15.11. Guided calibration and all four corners passed on 0.15.12. Tests used a software Hyperion receiver. [Calibration results](https://github.com/matze19999/HyperDRM/issues/6#issuecomment-7320252999) |
| LG OLED65G69LS (G6, rooted) | 26 (SDK 11.2.0) | 43.22.38 | Community test by [bruvv](https://github.com/bruvv) | Histogram capture and LED output with HyperHDR tested in the official LG Netflix app. The histogram output was dim; setting `blackCutoff=0` and raising the receiver luminance gain improved it. PicCap frame delivery over HDMI was not verified. |
| LG OLED65C11LB (C1) | SDK 6.5.3 | 03.53.45 | Community test by [Stopjak](https://github.com/Stopjak), reported on 2026-11-19 in [issue #3](https://github.com/matze19999/HyperDRM/issues/3) | Confirmed incompatible on this firmware. The bundled service failed to start and the required histogram API was unavailable. |

The early G4 tests recorded Rockhopper 10.2.2-57. LG maps 10.x to webOS 25 and 9.x to webOS 24. [LG SDK version mapping](https://webostv.developer.lge.com/develop/tools/sdk-introduction)

The LG OLED55C3LA entry is based on a single community report, not developer validation. The report does not specify the HyperDRM version, receiver setup, tested apps or individual features; it does not establish validation of DRM playback, spatial calibration, Auto PicCap or autostart on this TV. It is not a full compatibility guarantee and does not establish support for other LG models or firmware versions.

On the reported OLED65C11LB, the loader reported `GLIBC_2.34` missing. Separate checks with `nm -D` and `strings` found no histogram entries in `/usr/lib/libvtcapture.so.1`. The reporter confirmed that the required histogram functionality was unavailable. A rebuild for that TV's glibc would leave the capture requirement unmet.

Model and firmware combinations with no reported test are untested. If a report covers only part of the setup or feature set, compatibility outside that scope remains unknown. A webOS or SDK version alone cannot establish compatibility.

DRM playback color output was confirmed on the test TV. Support depends on LG's capture implementation; this does not guarantee support on other devices or apps. HyperDRM transmits colors, not captured video frames. The video preview does not show the TV picture. HyperHDR may show a generated histogram color plane instead.

The 16 histogram samples are independent measurements; interpolation produces smoother transitions without adding independently captured detail. Sample positions come from the selected model profile; the built-in profile contains approximate G4 calibration values. Auto uses uniform average colors on uncalibrated models. Top/bottom bar detection is supported; side bars, arbitrary bar thickness and HDR color calibration remain limited.

Only the own service is modified. Optional Auto PicCap can configure its receiver endpoint and start and stop the installed PicCap service through its existing API. No Hue, LG library, driver or firmware binaries are included. For histogram initialization, the service temporarily creates LG's developer marker and uses a guardian process to remove its own marker afterward; an existing marker is preserved.

## Installation

To browse and install HyperDRM from **Homebrew Channel**, open **Settings → Add repository** and enter the [raw repository URL](https://raw.githubusercontent.com/matze19999/HyperDRM/main/repo.json). Then return to the catalog and select **HyperDRM**. The TV needs root access and a compatible LG histogram implementation.

Download the ARM IPK from the [latest GitHub release](https://github.com/matze19999/HyperDRM/releases/latest) and install it using the TV's webOS/Homebrew package installation workflow.

Elevate the installed own service through Homebrew Channel:

```sh
luna-send -n 1 luna://org.webosbrew.hbchannel.service/elevateService '{"id":"org.webosbrew.histogramhyperion.service"}'
```

Perform elevation before first opening the app or calling its service. If the service was already started without root, elevation updates its launch permissions but does not restart the existing process: terminate only the own `histogram-service` process (verify its executable path first), then reopen the app or call start again. Closing the UI alone does not terminate the native service.

Open **HyperDRM** on the TV and select **Start**. Use the remote arrow buttons to move between controls and OK to activate the selected control. Magic Remote pointer input is also supported. The receiver's JSON TCP server must be enabled at the IP/port saved in Receiver settings (default 127.0.0.1:19444). The existing Hyperion LED device/output configuration remains responsible for controlling the hardware.

The internal app/service IDs remain `org.webosbrew.histogramhyperion` and `org.webosbrew.histogramhyperion.service` so existing installations and the autostart hook remain compatible. Hyperion displays the source as **HyperDRM**. After changing the LED layout, restart the service.

## Autostart

The app's **Autostart: On/Off** switch controls the own hook `/var/lib/webosbrew/init.d/60-histogramhyperion`. Homebrew Channel runs it during boot after service elevation. The boot hook waits until the native service accepts startup, then exits. With autostart enabled, the native service retries every five seconds without an attempt limit when startup fails or the Hyperion connection drops. It checks Hyperion before acquiring the LG capture resource. The Homebrew failsafe can suppress boot hooks.

**Stop** ends the current capture session and pauses retries until **Start** or the next service launch/boot; it leaves the saved autostart preference unchanged. The hook is a symlink to `boot.sh` inside the service container. Removal leaves a harmless dangling link; the script also exits when its service target is absent. Turning autostart off removes the own hook and cancels waiting boot attempts. A foreign file or symlink at that path will not be overwritten.

When webOS reports standby or screen off, HyperDRM pauses capture and releases its receiver priority for JSON and FlatBuffer output. Capture that was running or starting resumes when the display wakes. A manual **Stop** keeps capture stopped across the power transition.

Boot log: `/var/lib/webosbrew/histogramhyperion-boot.log`.

## Recent input preview

On supported LG TVs, the elevated background service enables the recent input
preview on the webOS Home screen and disables it while an app or HDMI input is
in the foreground. This avoids periodic thumbnail captures during viewing and
works with either HyperDRM or PicCap as the lighting source. The service checks
the foreground app about once a second and uses a runtime override. Enable
Autostart to apply the policy from boot.

The app diagnostics and the Home Assistant **Recent input preview** sensor show
the last acknowledged state as **Enabled**, **Disabled**, or **Unknown**.
If webOS cannot identify the foreground app, the service waits for a valid
response before changing the preview.

## Build

Use an ARM EABI cross-compiler and Python 3:

```sh
arm-linux-gnueabi-gcc -Wall -Wextra -Werror -O2 -rdynamic native/service.c -ldl -lm -o service/histogram-service
python3 build_package.py
python3 build_manifest.py
```

The package builder bundles only the own app, native executable, metadata and logo assets. A built executable and current IPK are included for the tested platform.

## Tests and calibration

The native tests cover histogram decoding, black bar classification, color boost, interpolation and dynamic layout validation. Build each `native/test_*.c` for ARM and run on the TV. The layout test needs the TV's JSON-C library and linking with `-ldl`.

Example:

```sh
arm-linux-gnueabi-gcc -Wall -Wextra -Werror -O2 native/test_layout.c -ldl -o test-layout
arm-linux-gnueabi-gcc -Wall -Wextra -Werror -O2 native/test_interpolation.c -o test-interpolation
```

The tests passed on the G4. Boot-hook invocation started a stopped service; an actual cold boot has not yet been tested. A real uninstall/reinstall cycle was tested on the G4: containers and running process were removed, the dangling startup link did not execute, and fresh installation plus root elevation and service restart restored color output. Isolated ARM tests also cover autostart deactivation, legacy-hook migration, foreign-hook protection and removal of the target container.

`calibration-gradient.mp4` is the own red/green coordinate ramp used for calibration. `spatial-calibration.json` and `spatial-interpolation.json` record the calibration and example layout. The offline mapping scripts require locally obtained `calibration-samples.jsonl` and `serverinfo.json`; these diagnostic snapshots are not distributed. Runtime mapping is implemented in `native/layout.h` and reads the actual Hyperion layout.

To regenerate the test video, install `imageio-ffmpeg` in your Python environment and run `python3 make_calibration.py`.

## Logo

The logo master is `app/logo.png`, with 80 px and 130 px installation icons.

## Publishing status

See [the publishing review](docs/publishing-review.md) for the requirements audit and unresolved submission conditions. This repository is not a claim that webOSbrew has approved the app.

Remote navigation regression tests: `node tests/remote-navigation.test.js`.

## Optional automatic PicCap handover

Version 0.7.0 adds **Auto PicCap**, disabled by default. The switch is available when PicCap is installed. Keep PicCap's own autostart disabled. From 0.9.0, HyperDRM manages PicCap's receiver address, FlatBuffer port and Unix socket setting when automatic handover is enabled; other capture preferences and the autostart preference are preserved.

When the session is started, the controller polls LG's active media resources. From 0.10.0, three consecutive foreground media-decoder samples over at least two seconds without a Secure Video Path resource allow PicCap to start. HyperDRM releases its histogram capture and clears priority 149 first, allowing PicCap's configured input priority to take over. Any `SVP_CPB` resource selects protected playback immediately. HDMI input resources such as `HDMI_INPUT` and `VHDMIRX` do not indicate whether HDCP is active and cannot trigger a handover on their own. Missing, stale, malformed or otherwise unknown states select the conservative HyperDRM fallback; an already active PicCap session gets at most 1.5 seconds of unknown-state grace for short playback pauses. PicCap must confirm that it has stopped before histogram capture resumes. Detection is specific to the tested G4 resource model, not a universal DRM-state API.

A C5 community tester first selected PicCap on HDMI inputs with an external Home Assistant automation (switching **Source mode** between **PicCap** and **Auto** on the webOS media player's `app_id`). This is now built in as an opt-in per input, see [PicCap per HDMI input](#piccap-per-hdmi-input); it is still not HDCP detection, and protected HDMI content is not guaranteed to be capturable with PicCap.

The switch is saved in the own service container and applies after reboot when Autostart is enabled. Stop pauses both managed capture paths until Start. Turning Auto PicCap off stops a PicCap session started by this controller and restores HyperDRM. Avoid starting another capture service independently while automatic handover is active.

The app displays the selected source and PicCap's Hyperion connection status. Histogram region swatches are hidden while PicCap supplies the colors. Playback classification and isolated controller tests are in `native/test_playback.c` and `native/test_handover.c`; link both with `-ldl`.

## PicCap per HDMI input

HDMI resources do not reveal whether HDCP is active, so HDMI never starts PicCap automatically. Instead, each HDMI input can be set to PicCap individually under **Overview → Automatic operation** (**HDMI 1–4: PicCap / HyperDRM**). All inputs default to HyperDRM. Example: a set-top box whose picture PicCap can capture (for example free-to-air TV) on HDMI 1 set to PicCap, a console on HDMI 2 left on HyperDRM. This setting does not bypass, weaken or work around HDCP or DRM; it only chooses which existing capture path runs.

The rule applies in **Source mode: Auto** and works with or without Auto PicCap. Manual HyperDRM and PicCap modes keep their meaning. While at least one input is set to PicCap, the service reads the foreground app about once per second. The app id names the physical input (`com.webos.app.hdmi1` to `com.webos.app.hdmi4`) regardless of the input's label. A change needs two identical consecutive readings in both directions, so a transient or alternating foreground app (for example a settings overlay opened over the input) cannot make the source flap; leaving an input therefore takes about one to two seconds. Failed or malformed readings keep the last confirmed input until it is older than 8 seconds, which covers one lost reply of the application manager; after that they count as "no HDMI input" and keep the histogram fallback. Readings continue in manual PicCap mode, so switching back to Auto while a PicCap input is on screen does not restart PicCap. Leaving the input restores the normal source policy (histogram, or Auto PicCap for unprotected playback if enabled). Leaving the input, turning the display off, calibration or manual HyperDRM mode stops a PicCap started for the input through the normal handover path, including its cooldowns. If PicCap cannot start or loses its receiver while a selected input stays on screen, the existing cooldowns apply (retry after about 10 or 35 seconds), as in manual PicCap mode. An input with HDCP content shows black in PicCap; set that input back to HyperDRM.

**PicCap delay on HDMI** (default 2 seconds, 0 to 15 seconds) is the time an input must be on screen before PicCap takes over, counted from the first reading of that input. It lets a freshly switched input settle and keeps a short visit from starting PicCap. During the delay HyperDRM keeps sending histogram colors, so the LEDs do not fall back to the receiver's background effect. The delay counts as passed only on a foreground reading taken after it ran out, so PicCap is never started for an input the user has already left; once passed, it stays passed for that input, and changing the delay does not stop a running PicCap. Switching between two PicCap inputs stops PicCap and restarts it after the new input's delay or the three-second handover cooldown, whichever is later; the histogram covers the gap. Status reports `hdmiPiccapPending` while a selected input waits for its delay. The overview button steps through 0, 1, 2, 3, 4, 5, 6, 8, 10 and 15 seconds; the Luna method `hdmiPiccapDelay` accepts `{"delayMs":0-15000}`, MQTT exposes it as the number **PicCap delay on HDMI**, and it is saved as `hdmiPiccapDelayMs` in `handover.json`.

**PicCap wait after histogram or DRM** (default 20 seconds, 0 to 30 seconds) applies only to a PicCap start for an HDMI input set to PicCap. Manual PicCap mode and the ordinary Auto PicCap handover keep their previous timing, and with all four inputs on HyperDRM nothing changes. On an LG C5 (webOS 26), PicCap started within about 15 to 18 seconds after HyperDRM initialized its histogram capture, or after protected (`SVP_CPB`) playback was last seen, reconnected to HyperHDR every one to two seconds for about twelve seconds, and the receiver showed its background effect. This also happened after several minutes of a protected streaming app with a long-running histogram, five seconds after leaving the app. Started later it connected at once; PicCap restarted on its own after five seconds was also stable. The histogram is initialized whenever HyperDRM takes over, for example on the home screen, and again after LG revokes it when a protected app closes. A selected input therefore gets PicCap only after this wait has passed since the later of the last successful histogram initialization and the last protected media reading, while HyperDRM keeps the LEDs alive. While an input is set to PicCap, the media probe runs once per second so the wait sees protected playback without Auto PicCap. The wait is bounded: it never exceeds the same time counted from the moment PicCap became due, even if either event repeats. A value of 0 disables it. The overview button steps through 0, 5, 10, 12, 15, 20, 25 and 30 seconds; the Luna method `piccapHistogramWait` accepts `{"delayMs":0-30000}`, MQTT exposes it as **PicCap wait after histogram or DRM**, it is saved as `piccapHistogramWaitMs`, and status reports `histogramStartedAgoMs` and `drmSeenAgoMs` (-1 before the first event) and `piccapWaitMs` (remaining wait of a due HDMI PicCap start).

The selection is saved as `hdmiPiccap` (a list of input numbers) in the own `handover.json` and restored after reboot. Older preference files without the field keep all inputs on HyperDRM. The Luna method `hdmiPiccap` accepts `{"input":1,"enabled":true}`; status reports `hdmiPiccap`, `foregroundHdmi` (0 when none is confirmed or the rule is inactive) and `hdmiPiccapActive`. Tests: `native/test_hdmi_input.c` (parsing, bounded polling, debounce, no flapping, stale and superseded replies, manual modes, display off) and `native/test_hdmi_api.c` (validation, persistence, status, MQTT); both also cover the settle delay and the wait after the histogram start or protected playback, and `test_hdmi_input.c` checks that an existing configuration keeps the previous Auto and manual PicCap timing.

## Capture interruption recovery

LG may revoke histogram capture during playback transitions. From 0.7.1, HyperDRM releases capture while leaving its last color update to expire normally after 1.5 seconds, then retries initialization after 200 ms and up to two additional 400 ms intervals. Successful recovery clears this rapid retry budget. Persistent failure returns to the existing five-second retry interval; manual Stop, PicCap handover and shutdown still explicitly clear the own color source. Status exposes `captureRecoveries` and `lastRecoveryMs` for diagnosis.

## Hyperion and HyperHDR receiver settings

Choose **Receiver: Hyperion/HyperHDR**, enter an IPv4 or IPv6 address and the JSON TCP port, then select **Save receiver**. Hyperion uses per-LED JSON color arrays; HyperHDR uses a synthetic spatial RGB image because HyperHDR 22 treats the color command as a solid color. Both use clear and serverinfo. Use the JSON port (usually 19444), not the FlatBuffer port (usually 19400) or web interface port; the FlatBuffer transport option uses that FlatBuffer port instead. Numeric IP addresses are supported; hostnames and scoped IPv6 addresses are not currently accepted. Layout and LED count come from the selected receiver, including remote receivers.

Settings are saved in `target.json` inside the own service container and loaded after service restart/boot. Saving valid settings switches a running session to the new receiver and clears the own priority at the old receiver. Invalid settings leave the current target intact. Saving while manually stopped does not start a session. Uninstalling removes the saved settings with the container.

For a receiver requiring authentication, enter its API token. The token file is mode 0600; status only reports whether a token is saved. Leaving the input blank retains it; **Remove saved token** deletes it when saving. A token login happens before requesting the layout or initializing LG capture. JSON TCP traffic is unencrypted, so use a trusted network. Receiver authorization rules are unchanged.

Auto PicCap uses the selected receiver IP and the separate **PicCap FlatBuffer port** (default 19400), including remote IPv4 receivers and custom ports. Enable the receiver FlatBuffer server. The tested PicCap client supports IPv4 only: local ::1 is mapped to 127.0.0.1 for PicCap, while remote IPv6 keeps histogram capture. API tokens authenticate JSON only; PicCap uses the receiver FlatBuffer protocol.

`native/test_target.c` verifies validation, token retention/removal, private persistence and TCP connection/refusal. `tests/receiver-proxy.py` is a test-only relay with synthetic token login and fragmented replies. Local HyperHDR 22.0.0 and a remote relay using a different IP/port were tested on the G4; the relay forwarded real color updates to HyperHDR without changing its configuration.

## HyperHDR spatial output (0.8.1)

HyperHDR 22's JSON `color` handler ultimately registers only the first RGB triplet as a solid color. Version 0.8.1 uses JSON `image` output for the HyperHDR receiver selection. A cached 160x90 geometry interpolates the calibrated histogram samples into a synthetic color plane; HyperHDR applies its configured LED rectangles to that plane. The payload contains generated colors, not captured or decrypted video frames. HyperHDR's image processing and color calibration affect the resulting LED colors. Select a spatial image mapping mode in HyperHDR; a global single-color mapping mode will still give uniform LEDs.

Hyperion retains its original per-LED color-array output. Receiver IP, JSON port, optional token, priority, timeout and reconnection behavior remain shared. Tests cover exact RGB base64 encoding, image command metadata and spatial edge variation. Output must be verified through the receiver's LED stream, not solely a successful command acknowledgment.

A custom profile can render its samples as **region rectangles** instead of perimeter
cones. The mode is chosen with **Geometry** in the TV calibration panel, survives
recalibration and can be switched back for an A/B comparison; without imported
rectangles one block per measured rim anchor is derived, and measured rectangle
data always takes precedence. See [profiles/README.md](profiles/README.md).

## HyperHDR output for every LED hardware instance

HyperHDR runs one pipeline per LED hardware instance, and its JSON API binds an
instance to the connection: `color`, `image` and `clear` act on the instance that
connection selected, and the schema rejects a per-command `instance` field. A
second instance therefore never received HyperDRM colors; only the first one did.

Select **Output: FlatBuffer, all instances** and save. HyperDRM then sends the
same 160x90 synthetic plane to HyperHDR's FlatBuffer server (the **PicCap
FlatBuffer port**, default 19400) instead of the JSON port. A Register request
declares origin `HyperDRM` and priority 149. HyperHDR decodes each plane once and
broadcasts it through `GlobalSignals::SignalSetGlobalImage` to every running
instance, so every LED hardware instance follows the histogram from a single
connection. Keep the receiver's FlatBuffer server enabled; PicCap and HyperDRM
can share it because only one of them sends at a time.

**Output: JSON** keeps the previous behavior, including API-token authentication,
`tan` transaction matching and the LED layout probe. FlatBuffer traffic carries
no token and is restricted by HyperHDR's own network-origin rules. Both outputs
use priority 149 with a 1.5 s duration, so the receiver lists one input per
instance and falls back when HyperDRM stops; a disconnect also clears the
priority server side. In JSON mode the handover can fade on the first instance.
In FlatBuffer mode the senders take turns without a separate JSON fade.

`native/test_flatbuffer.c` validates the request layout (alignment, vtables, union
tags and the image plane) and `native/test_flatbuffer_output.c` validates framing,
registration, newest-frame coalescing and server error propagation. The wire
format was accepted by a live HyperHDR 22 FlatBuffer server at an invisible test
priority; per-instance LED output still needs verification on the TV.

## Diagnostics and connection test (0.9.0)

Save the receiver settings, then select **Test connection**. The test opens a separate nonblocking JSON connection, logs in with the saved token when present, and validates the LED layout. With **FlatBuffer** selected, it also opens the configured FlatBuffer port and waits for the receiver to confirm registration. HyperHDR can clear the connection's priority on disconnect, so the test checks every running instance before using a temporary priority. It requires the server's initial priority 140 and at least one of 235–249 to be unused. No test frames are sent. The result shows the tested transport, LED count, elapsed time and any error.

The diagnostic line reports service version/root status, capture transition, playback classification, capture recovery count/time, age of the last histogram output and scheduled retry timing. PicCap reports its own connection status; histogram output age is not PicCap frame age. Color calibration, brightness and LED smoothing belong in Hyperion/HyperHDR; HyperDRM keeps neutral gains unless an optional color mode is selected (see [Color modes](#color-modes-and-scene-cut-smoothing)).

Before PicCap starts, its endpoint is read through getSettings. Matching settings are reused. Otherwise setSettings updates only address, port and unix-socket:false; the official implementation restarts PicCap itself, so the controller checks status rather than issuing another start. Endpoint changes are saved by PicCap and remain after disabling handover. Changing the receiver stops the managed PicCap session before configuring the new endpoint. Settings errors/timeouts stop PicCap before histogram fallback, with a cooldown to avoid rapid restarts.

Feature tests are native/test_diagnostics.c, native/test_target.c, native/test_handover.c and tests/receiver-ui.test.js. The native tests cover fragmented replies, rejected authentication, invalid layout, refused connection, timeout, custom PicCap endpoint, configuration failure and exclusive capture ownership. Test-only JSON and FlatBuffer relays allow a real receiver to be reached through another IP and ports without changing receiver configuration.

## Capture resilience and live layout (0.10.0)

If managed PicCap reports disconnected for five seconds, HyperDRM requests its stop, waits for confirmed stopped status and resumes histogram output. Reconnection inside that window clears the loss timer. A 30-second cooldown prevents immediate PicCap restart after a connection failure; normal capture transitions have a three-second reentry delay. Manual Stop, disabling handover, changing the receiver and secure playback take precedence over unknown-state grace.

While a capture session runs, a separate nonblocking authenticated JSON connection checks the LED layout every five seconds. Changed LED count, positions or order replace the validated mapping between frames. Invalid or timed-out responses retain the last good mapping and report a layout error; capture continues. Profile changes cancel obsolete probes. Receiver JSON streaming and the user connection test have independent sockets. HyperHDR continues to apply its own current LED rectangles to the generated color plane.

## TV model profiles (0.10.0)

In **TV calibration**, choose **Measure LED positions** and keep the test video full-screen. The wizard measures 28 edge positions and five interior positions using the TV's native histogram capture. It checks five separate fields before offering **Save profile**. The independent fields use different positions and colors. A failed measurement leaves the saved profile active.

When **Auto** uses average colors, Overview explains why all LEDs receive the same color. Select **Set up spatial lighting** to reach the measurement. After saving, run **Validate profile** to check that the LED layout in Hyperion or HyperHDR matches the four corners.

**Measured LED positions** uses the measured response on that exact TV model with HyperHDR or Hyperion. **Auto** prefers that profile, then an exact custom model profile, then the built-in G4 profile. Uncalibrated TVs use average colors if there is no suitable model profile. The TV needs a supported webOS histogram API that exposes spatial regions. Whole-screen histograms cannot measure separate LED positions.

Custom imports accept measured model JSON with 2-16 sorted clockwise perimeter points and histogram region indices 0-15. Profiles persist privately in the own service container and apply to the current session without restarting capture. See [profile format and calibration guidance](profiles/README.md). Only G4 hardware has been validated by the developer; the LG OLED55C3LA community report above does not validate a spatial profile. Importing a profile does not guarantee histogram support on another TV. Color calibration remains in Hyperion/HyperHDR.

**LG G4 (experimental edge correction)** is an opt-in test profile for HyperHDR.
It fits up to two highlights on dark backgrounds against the combined response
of the 16 regions. Intermediate positions use responses interpolated between
measured fields. Broader or poorly matched scenes use perimeter mapping. At an
ambiguous lower corner, only the two adjoining corner sections are eligible.
The measurements are from one OLED65G42LW. Use **Auto** for the regular G4 profile.

The model-specific wizard's H.264 stimulus can be rebuilt with `python build_response_calibration_video.py --ffmpeg /path/to/ffmpeg`. **Measure rim anchors** is available for custom perimeter profiles.

## Color modes and scene-cut smoothing

LG reports, for each of 16 picture regions, how many sampled pixels have each
red, green and blue level (three separate 256-bin histograms), refreshed about
every 150 ms. HyperDRM turns them into one color per region. By default it uses
the plain per-channel average, exactly as before. Everything below is optional
and off by default.

**In the app:** open **Receiver** and use **HyperDRM capture**. Changes apply
immediately and are kept after a restart.

| Color mode | What it does | Compared with PicCap* |
|---|---|---|
| Original (default) | Plain average of each region | ΔE 20, brightness 86 %, saturation 83 % |
| Natural | Dark pixels dim a region a little less, 15 % more saturation | ΔE 20, brightness 92 %, saturation 101 % |
| Bright | Averages in linear light, so mixed regions do not turn murky; dark parts dim a region half as much; 20 % more saturation | ΔE 25, brightness 131 %, saturation 119 % |
| Vivid | Bright pixels count more, 30 % more saturation | ΔE 33, brightness 173 %, saturation 139 % |

**Smoothing with instant scene cuts** softens color changes with a 150 ms time
constant but jumps at once when the histograms change sharply (a hard cut).
Lower the receiver's own smoothing when you use it, otherwise colors are
smoothed twice.

**Home Assistant:** with MQTT enabled, **Color mode** and **Scene-cut
smoothing** appear on the HyperDRM device, so an automation can switch modes by
content, for example Vivid while a cartoon channel or kids app is on and
Natural otherwise.
For fine tuning, the device also has **Color average**, **Color dark
ignore**, **Color saturation**, **Color smoothing** and **Scene-cut threshold**
(the `colorTuning` keys below). They are disabled by default; enable them under
the device's configuration entities in Home Assistant. Values set there are
saved on the TV like any other setting and show as **Custom** in the app.
The last custom combination is kept when you switch to a preset: the app's
**Color mode** button cycles Original, Natural, Bright, Vivid, Custom, and
Home Assistant can select **Custom** to restore it.

\*Measured once on an LG OLED65C5 with a 70-second demo clip, 247 LEDs,
against PicCap on the same TV and HyperHDR settings, with the "Measured LED
positions" profile (linear averages), by recording the LED colors HyperHDR
sends and aligning the recordings in time. Brightness and saturation are CIE
lightness (L\*) and chroma relative to PicCap = 100 %. ΔE is the mean CIE76
color difference per LED: below 2 is invisible, above 10 clearly visible. Much
of the remaining ΔE comes from timing (LG refreshes the histograms only every
~150 ms), and fitted color corrections did not clearly beat Original. So the
modes change the look, not the per-LED accuracy; Natural is the closest look
to PicCap.

**Service API** (all keys optional, the app uses the same method):

```sh
S=luna://org.webosbrew.histogramhyperion.service
luna-send -n 1 $S/colorTuning '{}'    # settings, last change score, detected cuts
luna-send -n 1 $S/colorTuning '{"mean":"encoded","darkIgnore":25,"saturation":115}'
luna-send -n 1 $S/colorTuning '{"smoothing":150,"cut":20}'
```

| Key | Values (default) | Effect |
|---|---|---|
| `mean` | `encoded` (default), `linear`, `highlight` | Average of the encoded levels; average in linear light; linear average weighted towards bright pixels |
| `darkIgnore` | 0-100 (0) | Percent by which pixels darker than level 20 stop diluting a region |
| `saturation` | 50-200 (100) | Saturation in percent at constant luminance, without clipping the hue |
| `smoothing` | 0-2000 (0) | Smoothing time constant in ms, in linear light |
| `cut` | 0-255 (0) | Histogram change score that counts as a scene cut and skips smoothing; about 20 suits movies |
| `customMean`, `customDarkIgnore`, `customSaturation` | as above (none) | The saved Custom mode. Updated automatically whenever `mean`, `darkIgnore` and `saturation` match no preset |

Settings are saved in `color-tuning.json`. Black bar detection, the status and
the calibration wizard always use the plain averages; color modes pause while
calibration runs. The measured-rectangle profile keeps its linear
averages when `mean` is `encoded`. Because LG reports the three channels
separately, `darkIgnore` and `highlight` pair them by rank (darkest red with
darkest green and blue). This is exact for neutral, single-colored and dark
parts of a region and an estimate elsewhere.

## Color continuity and guided calibration

A populated histogram containing black pixels is a valid dark scene and is sent
immediately. Empty channel populations and failed reads are missing data, not
black. The last good colors are held for at most 1.5 seconds while capture remains
available; a longer failure triggers bounded capture recovery. Receiver failure
cannot be hidden by color holding. Real black does not wait for a recovery fade.

Source handovers retain the previous output briefly instead of clearing it before
PicCap connects. An independent nonblocking raw LED subscription provides the
previous PicCap colors for the return to HyperDRM, and a fresh PicCap target for
the forward transition. The transition lasts 500 ms, with a three-second overall
handover bound. Conversion from LED samples to histogram regions is approximate;
receiver color correction and configured smoothing remain in the receiver. If
streaming is unavailable, ordinary bounded source selection still works.

In **TV calibration**, select **Calibration** then **Start Auto Calibration**. The bundled H.264 video
shows a black reference and 32 white patches around all four edges. Keep the app
visible and the picture full-screen without zoom or bars. The service temporarily
disables PicCap handover and bar detection for this measurement, then restores
normal operation. Cancellation, Back, playback errors and a 110-second service
lease protect against leaving calibration active after the app closes.

Fresh measurements identify responsive edge regions. Global-only, absent or
ambiguous responses are rejected without overwriting a saved profile. Successful
measurements fill the Custom profile editor; choose **Save profile** to apply.
Select **Validate profile** afterwards: the top-left quadrant is red, top-right
green, bottom-right blue and bottom-left yellow. Check LED positions on every
edge. The measured profile is specific to the exact reported model; other models
still require their own measurement. This does not add HDR color calibration or
more independently captured regions.

An explicit app launch with `{"action":"calibrate"}` starts the same visible
wizard. The calibration video can be reproduced with
`python build_calibration_video.py --ffmpeg /path/to/ffmpeg`.

The TV UI separates Overview, Receiver and Calibration. Auto Calibration is also
linked from Overview. Fields use focusable selection frames; highlighting or
hovering a frame never focuses its input. OK or a click starts editing and opens
the TV keyboard. Keyboard dismissal or Back returns to the selection frame.
Only visible controls participate in arrow navigation. Custom profile JSON is
available through Edit profile JSON after selecting a custom profile.

If an update leaves an old process running without root, Overview shows Enable
Root Access. Changing autostart also handles a root-required reply automatically:
the app asks Homebrew Channel to elevate only its own service, restarts that
service, verifies UID 0, and retries the switch. Root and boot-hook failures have
separate messages. The explicit launch action `{"action":"repairRoot"}` invokes
the same visible repair flow. Homebrew Channel must be installed and permit the
request; denied elevation is reported without changing autostart.

### Development and releases

`VERSION` is the single source for app, package and native runtime versions.
Run `python sync_version.py` after editing it; `--check` rejects stale metadata.
Run `python release.py` to execute every JavaScript and portable native test,
compile the ARM service, build a reproducible IPK and verify its embedded versions,
ARM architecture, size and SHA-256 against the manifest. On Windows this requires
Node.js and Debian WSL with GCC, JSON-C and arm-linux-gnueabi-gcc; on Linux the
same tools must be on PATH. No TV connection or installation occurs.

After reviewing the working tree, `python release.py --push` also commits changes,
creates a new version tag and atomically pushes main and the tag to origin.
An existing tag or a branch other than main is rejected. Attach the exact verified
IPK to the matching Gitea release using an authorized session, then compare the
downloaded attachment's size and SHA-256. Git access does not authorize web uploads.
See [runtime architecture](docs/architecture.md) for module boundaries.

### Receiver resilience and updates

The main receiver socket stays nonblocking during connect, authentication, layout
loading, color output and acknowledgements. Only one command is in flight and the
newest unsent frame replaces older unsent frames. Timed-out or invalid replies
close the connection and use the existing retry policy. Start returns a Connecting
state; Stop cancels startup and sends a bounded asynchronous clear when needed.
LG capture initialization itself remains dependent on the vendor library.

Receiver, profile and PicCap preferences share an atomic writer with private
permissions, interrupted/partial-write handling, file sync, rename and directory
sync. Failures before rename preserve the previous preference. A directory-sync
failure after rename is reported as committed with uncertain crash durability;
it is not represented as a rollback.

The UI compares its generated version against the running service. Mismatches
block settings and startup actions while keeping Stop and status available. After
installing the matching package, Reload service explicitly restarts only HyperDRM
and briefly interrupts ambient lighting; it never runs automatically.

`python release.py --sanitizers` additionally checks protocol, atomic-file,
receiver-output and simulated service-lifecycle tests with ASan/UBSan. These host
tests do not replace real LG capture and remote-control validation on a TV.

Set **Black cutoff** in the Receiver panel from 0 to 64 (default 16). A value of 0 disables the filter. With a positive cutoff, values at or below it become black and fade in up to twice that value, above which colors stay unchanged. This applies only to histogram output; PicCap, receiver calibration and raw calibration samples are unchanged.

Rectangle geometry computes histogram means and spatial blends in linear light (IEC 61966-2-1). This can raise the output of mixed dark and bright samples. Rim geometry preserves the existing color response.

**Receiver → HyperDRM capture → Black bar detection** switches HyperDRM's detection on or off. Home Assistant exposes the same setting as **Black bar detection** on the HyperDRM MQTT device. The setting defaults to off on a fresh installation and is saved on the TV. Updates preserve the saved choice. Older configurations without the setting retain their original enabled behavior. Turning it off returns HyperDRM to full-screen sampling. The separate **Black bars** sensor reports detected bars, and HyperHDR manages its own detection setting.

Thin letterbox detection compares both edges against lit interior histogram samples and requires a consistently dark upper edge for at least two seconds. Histogram probes cannot determine the exact bar height or guarantee detection on every scene.

Histogram capture defaults to 50 ms. The Receiver panel provides a saved Capture interval (ms) setting from 25 to 1000 in steps of 25. Existing settings without this field use 50 ms. PicCap capture timing is unchanged. Overview shows the measured histogram cadence and the latest fresh frame timing through the JSON or FlatBuffer receiver acknowledgment. The breakdown separates capture and rendering, queue and send, and waiting for confirmation. It includes service polling delays and does not measure TV display processing or physical LED latency. Fresh frames are sent immediately when the connection is free. The service checks for receiver replies every 5 ms while streaming or connecting and uses a slower timer when inactive.

### Home Assistant over MQTT

Open **Receiver → Home Assistant MQTT**, enter the broker IP and TCP port (default
1883), optionally enter a username and password, enable MQTT and save. The
Home Assistant MQTT integration must use the same broker and have discovery
enabled with its default `homeassistant` prefix. If an update resets service permissions, HyperDRM tries to restore previously configured MQTT when the app opens or during TV boot with the existing MQTT boot hook. If Homebrew Channel refuses the request, use **Restore Root Access** in the MQTT panel to retry. MQTT is optional and disabled
until configured. It reconnects automatically and starts at TV boot independently
of the ambient-lighting autostart setting.

This connection is MQTT 3.1.1 over plain TCP and accepts a numeric IPv4 or IPv6
address. Use a trusted LAN or VPN and a dedicated broker user. Grant the TV
permission to publish `homeassistant/+/hdr-<id>/+/config` and its own
`hyperdrm/hdr-<id>/#`, and to subscribe to its `hyperdrm/hdr-<id>/set/+` topics.
Only trusted controllers should be able to publish commands to this device.

**Source mode** selects **Auto**, **HyperDRM** or **PicCap** and is saved. Auto
honors the automatic PicCap handover setting. The manual PicCap choice requires
PicCap installed and a compatible FlatBuffer destination. Selecting a manual
source resumes a stopped session and can take over PicCap if it was started
separately. A switch to HyperDRM waits for PicCap to stop. If its receiver
connection fails, HyperDRM can take over while PicCap is retried. **Sending
source** reports recent acknowledged histogram output, a connected PicCap
managed by HyperDRM, or **None**. It describes this app's output and may differ
from the receiver's displayed priority if another app overrides it.

For a HyperHDR receiver, **Displayed source** reports the input selected by
HyperHDR and shows **Mixed** when running instances use different sources.
The sensor's `instances` attribute lists each LED instance by ID and name,
with its source, visible priority and, for other sources, the receiver's origin
label. An instance can report **HyperDRM**, **PicCap**, **Other**, **None** or
**Stopped**. The service refreshes this data about every five seconds while
MQTT is connected. The sensor reports **Unknown** if it cannot read the
receiver and **Not supported** for Hyperion. The same data is available as
`displayedSource` and `displayedInstances` in the retained MQTT state.

The app shows the base topic `hyperdrm/hdr-<id>`. Home Assistant discovers
lighting, autostart, handover, PicCap per HDMI input, the confirmed foreground
HDMI input, source, receiver settings, capture interval, calibration profile,
color mode and connection diagnostics. The retained `state` JSON
contains current settings, the custom calibration, source and connection state,
and black-bar status. The retained `availability` topic uses `online` and
`offline`. There are no per-frame values or diagnostic counters.

Publish commands without retention to `<base>/set/<key>`. The non-retained
`<base>/result` topic reports whether a command was accepted. A broker change
may close the old connection before returning a result.

| Key | Payload |
| --- | --- |
| `running`, `autostart`, `piccapHandover` | `ON` or `OFF` |
| `sourceMode` | `Auto`, `HyperDRM` or `PicCap` |
| `hdmi1Piccap` to `hdmi4Piccap` | `ON` (PicCap on that HDMI input in Auto) or `OFF` |
| `hdmiPiccapDelayMs` | Milliseconds an HDMI input must be on screen before PicCap is used, 0 to 15000 |
| `piccapHistogramWaitMs` | Milliseconds after the histogram start or protected playback before PicCap starts for a selected HDMI input, 0 to 30000 |
| `receiver`, `host`, `port`, `piccapPort`, `captureIntervalMs` | Receiver name, numeric IP or integer value, respectively |
| `profile` | `auto`, `g4`, `average` or `custom` |
| `blackCutoff` | Integer 0–64, where 0 disables the filter |
| `output` | `json` or `flatbuffer` (HyperHDR only) |
| `geometry` | `rim` or `rectangles` |
| `colorMode` | `Original`, `Natural`, `Bright`, `Vivid` or `Custom` (the last saved custom values; rejected until there are some) |
| `sceneCuts` | `ON` or `OFF` (smoothing with instant scene cuts) |
| `colorMean`, `colorDarkIgnore`, `colorSaturation`, `colorSmoothing`, `colorCut` | One `colorTuning` value each: `encoded`/`linear`/`highlight` or a whole number in its range |
| `calibration` | JSON with `profile` and optional `model`, `points`, `geometry` and `rectangles`, using the same format as app settings |
| `receiverSettings` | JSON with `host`, `port`, `receiver` and optional `output`, `piccapPort`, `captureIntervalMs`, `blackCutoff`, `token` and `clearToken` |
| `token`, `clearToken` | New receiver API token or `PRESS` to clear |
| `mqttSettings` | JSON with fields to change: `enabled`, `host`, `port`, `username`, `password`. An empty password clears it. |
| `test` | `PRESS` to test the receiver connection |

Configure the initial broker in the TV app. Use the TV app to re-enable a
disabled connection or recover from invalid broker settings. Passwords and API
tokens are write-only and omitted from discovery and state messages.
