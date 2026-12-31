<br>

<a href="https://github.com/Baio1977">
  <img src="https://img.shields.io/badge/Repositories-Baio1977-informational?style=for-the-badge&logo=apple&logoColor=white&color=2ea44f" alt="Repositories" />
</a>
<a href="https://t.me/Baio1977">
  <img src="https://img.shields.io/badge/Telegram-Baio1977-informational?style=for-the-badge&logo=telegram&logoColor=white&color=26A5E4" alt="Telegram" />
</a>
<a href="https://paypal.me/Baio1977">
  <img src="https://img.shields.io/badge/PayPal-Supportami-informational?style=for-the-badge&logo=paypal&logoColor=white&color=00457C" alt="PayPal" />
</a>

[![CI](https://github.com/Baio1977/AlpsHID/actions/workflows/main.yml/badge.svg)](https://github.com/Baio1977/AlpsHID/actions/workflows/main.yml)

# AlpsHID

Modernized macOS HID satellite kernel extension built on **VoodooInput** (and **VoodooI2C** / **VoodooI2CHID** for I2C-attached devices) to deliver native Apple Magic Trackpad 2 multitouch gestures, TrackPoint (StickPointer) support with middle-button scrolling, and reliable Sleep/Wake recovery for **ALPS** (`0x044E`) and **Cirque** (`0x0488`) T4/U1 touchpads.

**Languages:** English (this file) | [Italiano](README_IT.md) &nbsp;|&nbsp; **Changes:** [`CHANGELOG.md`](CHANGELOG.md) &nbsp;|&nbsp; **Contributing / release process:** [`CONTRIBUTING.md`](CONTRIBUTING.md)

| Version | Status |
|---|---|
| `2.0.0` | Stable release (`main`) |
| `2.1.0` | In development (`dev`, pre-releases `pre-2.0.N`) |

> **Technical Deep Dive:** See [`Docs/AlpsHID_Code_Modernization_Guide.md`](Docs/AlpsHID_Code_Modernization_Guide.md) for the full architectural and code-level breakdown.

---

<details>
<summary><strong>What's New & Fork Modernization (v2.0.0)</strong></summary>

<br>

**v2.0.0 - stability (validated on Dell Latitude 5280):**
- Fixed the sleep/wake race that made the post-wake reinit fail (`0xe00002d5`); 0 failures in the test cycles, including lid close/open after 5 minutes.
- Teardown hardening: timers no longer act on a removed HID interface.
- Better diagnostics: start banner with build date, `Wake reinit ok in N ms`, `-alpshidverbose` boot-arg and `DebugStats` in the I/O Registry.
- T4/USB fixes are included but **not tested** on hardware. Full list: [`CHANGELOG.md`](CHANGELOG.md).

**v2.0.0 - modernization:**

Since taking over this fork (**Baio1977/AlpsHID**), the driver has been modernized from the ground up following **Acidanthera** (`Lilu`, `VoodooPS2`, `VoodooInput`) kernel conventions:

- **Sleep/Wake Power Management & Precision Mode Recovery (`I2C` & `USB`):**
  - Attached `AlpsHIDEventDriver` to the `hid_interface` Power Management tree (`PMinit()` -> `hid_interface->joinPMtree(this)` -> `registerPowerDriver()`) only after hardware initialization and `publishMultitouchInterface()` succeed.
  - Added an explicit `U1_DISABLE_DEV` -> `U1_TP_ABS_MODE` reset transition during `u1_device_init()` so ALPS U1 firmware cleanly restarts its capacitive scan engine after soft-wake cycles.
  - Added hardware input FIFO draining (`getReport(..., kIOHIDReportTypeInput, ...)`) at the end of `t4_device_init()` and `u1_device_init()` to release stuck `ATTN`/`INT` lines after feature register writes.
  - Enforced single-shot asynchronous post-wake reinitialization (`wake_timer` + `needs_wake_reinit`) while filtering spurious `report_id == 0x00` / `0x01` packets to prevent re-trigger loops.
  - **Adaptive 100 Hz Post-Wake I2C Fallback Polling (`poll_timer`):** Automatically engages at 10 ms (100 Hz) on I2C transports when post-wake GPIO interrupt delivery degrades (`> 35 ms`), immediately pauses during keyboard typing (`QuietTimeAfterTyping`), and returns to zero-overhead idle after 400 ms of inactivity.
- **Acidanthera-Style Subsystem Logging (`-alpshiddbg`):**
  - Dedicated `os_log` subsystem (`com.baio1977.AlpsHID`) with `SYSLOG` for essential lifecycle/hardware events and `DBGLOG` gated behind `-alpshiddbg` (Debug builds only).
- **Modern VoodooInput (1.1.6+) & TrackPoint Integration:**
  - Native `TrackpointReport` (`kIOMessageVoodooTrackpointMessage`), customizable `VoodooInput Trackpoint` parameters in `Info.plist`, and native T4 palm rejection (`kMT2FingerTypePalm`).
- **Two-Finger Scroll Calibration (`PhysicalScale`):**
  - Configurable `PhysicalScale` property in `Info.plist` (default `100%`, accepted range `50`-`400`; add the key to the personality in `Info.plist` to enable it) to tune two-finger scroll travel without distorting the X/Y aspect ratio.
- **Clean IOKit Matching, Keyboard Fn Toggle & Static Analysis Hardening:**
  - Explicit `VendorID` matching (`1102` ALPS / `1160` Cirque), `ApplePS2Keyboard` touchpad-toggle (`Fn`) and palm-rejection message handling, `willTerminate()` teardown, and zero Clang Static Analyzer warnings.

</details>

<details>
<summary><strong>Installation & Configuration (Info.plist)</strong></summary>

<br>

1. Inject **`AlpsHID.kext`** via **OpenCore** or **Clover** alongside the latest official **`VoodooInput.kext`** (and **`VoodooI2C.kext`** + **`VoodooI2CHID.kext`** for I2C touchpads).
2. Optional tuning keys inside `AlpsHID.kext/Contents/Info.plist` (`IOKitPersonalities`):
   - **`PhysicalScale`** (`Number`, not present in the shipped `Info.plist`; add it manually; default `100`, range `50`-`400`): Scales reported physical sensor dimensions (`[0.01 mm]`) to adjust two-finger scroll distance on compact touchpads.
   - **`QuietTimeAfterTyping`** (`Number`, default `500` ms): Suppresses accidental touchpad input and post-wake fallback polling while typing.
   - **`VoodooInput Trackpoint`** (`Dictionary`): Configures `Button Count`, `Deadzone`, `Mouse Multiplier/Divisor`, and `Scroll Multiplier/Divisor`.

</details>

<details>
<summary><strong>Debugging & Diagnostic Commands</strong></summary>

<br>

### Boot Arguments
- **`-alpshiddbg`**: Enables `DBGLOG` diagnostics in **Debug** builds (key-press timestamps and adaptive post-wake polling transitions).
- **`-alpshidverbose`**: Together with `-alpshiddbg`, also logs every HID report (report IDs, finger coordinates, TrackPoint `dx`/`dy`). Very noisy: it can fill the kernel message buffer within seconds of use, so enable it only for short captures.
- **`DebugStats`**: AlpsHIDEventDriver publishes counters (`SleepCount`, `WakeCount`, `ReinitOk`, `ReinitFail`, `PollStarts`, `LastReinitMs`) in the I/O Registry, readable with `ioreg -l -w0 -r -c AlpsHIDEventDriver | grep -A8 DebugStats` (all builds).

### Terminal Verification & Diagnostic Commands
- **Check loaded kext & version:**
  ```bash
  kextstat | grep -iE "AlpsHID|VoodooI2C|VoodooInput"
  ```
- **Inspect essential `AlpsHID` lifecycle & Sleep/Wake logs (works on both Release & Debug):**
  ```bash
  log show --last 10m --predicate 'subsystem == "com.baio1977.AlpsHID"' --info --style compact
  ```
- **Inspect kernel `dmesg` output for `AlpsHID` and `VoodooI2C`:**
  ```bash
  sudo dmesg | grep -iE "AlpsHID|VoodooI2C"
  ```
- **Inspect IORegistry Power Management & VoodooInput properties:**
  ```bash
  ioreg -l -w0 | grep -A 35 -E "AlpsHIDEventDriver|VoodooInput"
  ```
- **Automated Sleep/Wake diagnostic test (sleeps immediately and saves post-wake log to Desktop after 65s):**
  ```bash
  OUT=~/Desktop/ALPSHID_SLEEP_WAKE_TEST.txt; sudo -v && ( echo "=== TEST $(date) ===" > "$OUT"; sudo dmesg -c >/dev/null 2>&1 || true; pmset sleepnow; sleep 65; { pmset -g log | tail -n 30; sudo dmesg | grep -iE "AlpsHID|VoodooI2C"; } >> "$OUT"; open "$OUT"; ) &
  ```

</details>

<details>
<summary><strong>Supported & Tested Hardware</strong></summary>

<br>

### Confirmed Laptops
- **Dell:** Latitude 5280, 5288, 5480, 5488, 5580, 7280, 7380, 7480, 7490, Precision 3520
- **HP:** ZBook Studio G3/G4, Elite x2 1012 G1/G2, EliteBook 1040 G3, EliteBook Folio G1 / 1030 G1

### Supported Product IDs (`VendorID: 0x044E` ALPS / `0x0488` Cirque)
- **Confirmed:** `0x120B` (U1 Dual), `0x120C` (T4 Btnless), `0x120D` (G1), `0x1209` (U1), `0x1216` (T4 USB)
- **Experimental / Supported in Driver:** `0x1207`, `0x120A`, `0x120F`, `0x1215`, `0x1217`, `0x1218`, `0x121E`, `0x121F`, `0x1220`, `0x1222`
- **Defined but not handled (rejected by the driver):** `0x1202`, `0xD0C0`

</details>

<details>
<summary><strong>Investigation Log: Sleep/Wake Reinit Race (Dell Latitude 5280, U1/I2C)</strong></summary>

<br>

**Scope.** Validated only on a Dell Latitude 5280 (ALPS U1, PID `0x120B`, I2C via VoodooI2C 2.9.1, macOS with OpenCore, boot-args `-v debug=0x100 keepsyms=1 -liludbgall -alpshiddbg msgbuf=1048576`). The T4/USB changes in the same branch are **not tested** on hardware.

**Symptom.** In roughly 2 of 3 sleep/wake cycles the post-wake precision-mode reinit failed and the pad stayed unresponsive until the next input or wake:

```text
AlpsHID: AlpsHIDEventDriver (ALPS): Going to sleep
VoodooI2CControllerDriver::pci8086,9d60 Going to sleep
AlpsHID: AlpsHIDEventDriver (ALPS): Post-wake timer firing (I2C), reinitializing precision mode (fn_enabled=1)
VoodooI2CHIDDevice::DLL07A6 Going to sleep
AlpsHID: AlpsHIDEventDriver (ALPS): Could not read sen_line_num_x (0xe00002d5, val=0)
AlpsHID: AlpsHIDEventDriver (ALPS): Wake reinit retry 1/3
AlpsHID: AlpsHIDEventDriver (ALPS): Could not read device mode (0xe00002d5)
AlpsHID: AlpsHIDEventDriver (ALPS): Wake reinit failed after 3 attempts, will retry on next input
```

**Diagnosis.** `setPowerState(0)` cancels `wake_timer`, but a stray U1 mouse report (report id `0` / `U1_MOUSE_REPORT_ID`) that arrives during the sleep transition went through `u1_raw_event`, which re-armed the 50 ms `wake_timer` even though the device was already going to sleep. The timer then fired while VoodooI2C was powering the bus down, so every register read returned `0xe00002d5`. The next real wake recovered, which is why the failure looked intermittent.

**Fix (`5331e61`).**
- `onWakeTimer` returns right after clearing `reinit_pending` when `!awake`.
- `u1_raw_event` schedules the wake timer only if `awake && needs_wake_reinit && !reinit_pending && wake_timer`.

No change to polling, register initialization, physical scale or locking.

**Validation (Dell 5280, kext UUID `68CC8EEF-DC15-3FA5-A759-53CC14871A7C`, the build containing the fix).** Three consecutive sleep/wake cycles, 0 occurrences of `Wake reinit failed`, no AlpsHID errors:

```text
[  194.493977]: AlpsHID: AlpsHIDEventDriver (ALPS): Going to sleep
[  218.395008]: AlpsHID: AlpsHIDEventDriver (ALPS): Awake (I2C), scheduling async reinit
[  218.545380]: AlpsHID: AlpsHIDEventDriver (ALPS): Post-wake timer firing (I2C), reinitializing precision mode (fn_enabled=1)
[  218.672854]: AlpsHID: U1 init (ALPS, PID 0x120b, I2C): sens(24 x 13) pitch(41 x 41) res(32) -> logical(2944 x 1536) phys(94300 x 49200 [0.01mm], scale=100%) sp(0)
...
[  312.772130]: AlpsHID: AlpsHIDEventDriver (ALPS): Going to sleep
[  376.447262]: AlpsHID: AlpsHIDEventDriver (ALPS): Awake (I2C), scheduling async reinit
[  376.727101]: AlpsHID: U1 init (ALPS, PID 0x120b, I2C): ... scale=100% ...
...
[  429.811321]: AlpsHID: AlpsHIDEventDriver (ALPS): Going to sleep
[  449.432992]: AlpsHID: AlpsHIDEventDriver (ALPS): Awake (I2C), scheduling async reinit
[  449.711986]: AlpsHID: U1 init (ALPS, PID 0x120b, I2C): ... scale=100% ...
```

**Known residual (non-blocking).** After wake `post_wake_i2c` is not cleared, so the first IRQ always counts as "degraded" and enables the 100 Hz adaptive fallback poll. The pad works normally; it only costs extra I2C reads:

```text
AlpsHID: [DBG] AlpsHIDEventDriver (ALPS): Post-wake I2C IRQ interval degraded (~2575 ms), enabling 100Hz adaptive fallback poll
```

This is audit item M-3 and lives in the polling logic, which was deliberately left untouched until it can be re-tested on hardware.

**How to verify on your machine.**
1. `kextstat | grep -i alps` and check the UUID matches your fresh build.
2. Run 2-3 sleep/wake cycles.
3. `sudo dmesg | grep -i alps` and confirm every `Going to sleep` is followed by `Awake (I2C)` and `U1 init`, with no `Wake reinit failed`.

</details>

<details>
<summary><strong>Repository &amp; CI work (2.1.0 development)</strong></summary>

<br>

Work done on top of the 2.0.0 release (details in [`CHANGELOG.md`](CHANGELOG.md)):

- **Versioning:** official release `V2.0.0` published from `main`; `dev` now targets `2.1.0`. Pre-releases are numbered `pre-2.0.1`, `pre-2.0.2`, ... until the official `V2.1.0`.
- **CI (`.github/workflows/main.yml`):**
  - Builds only when `AlpsHID/**` or `AlpsHID.xcodeproj/**` change; docs, workflow and other changes never start a build.
  - Push to `dev`: Debug + Release build, Clang analyzer, new pre-release `pre-2.0.N` with the zips.
  - Push to `main`: official release `V<version>` with the zips.
- **VoodooInput:** the old submodule was removed; builds use the official acidanthera VoodooInput downloaded by its `Scripts/bootstrap.sh`.
- **Repository cleanup:** user-specific Xcode files (`xcuserdata`) untracked; `CHANGELOG.md`, both READMEs and `CONTRIBUTING.md` aligned with the new flow.

</details>

<details>
<summary><strong>Release process</strong></summary>

<br>

Work on `dev` -> CI refreshes the pre-release `pre-2.0.N` -> test on hardware -> merge `dev` into `main` only at the end -> stable release `V<version>` published by the CI from `main`. Full step-by-step guide (Italian version in a collapsible section): [`CONTRIBUTING.md`](CONTRIBUTING.md). Release notes: [`CHANGELOG.md`](CHANGELOG.md).

</details>

<details>
<summary><strong>Building from Source</strong></summary>

<br>

```bash
git clone https://github.com/Baio1977/AlpsHID.git
cd AlpsHID
git clone https://github.com/acidanthera/MacKernelSDK.git
# VoodooInput headers: run VoodooInput's Scripts/bootstrap.sh from the repo root (see .github/workflows/main.yml)
```

Build **Debug** and **Release** configurations via Xcode or `xcodebuild`:
```bash
xcodebuild -project AlpsHID.xcodeproj -scheme AlpsHID -configuration Release build
```

</details>

<details>
<summary><strong>Credits</strong></summary>

<br>

Derived and adapted from [VoodooI2C / VoodooI2CHID](https://github.com/alexandred/VoodooI2C) and the Linux kernel [`hid-alps.c`](https://github.com/torvalds/linux/blob/master/drivers/hid/hid-alps.c) driver:
- **[@Baio1977](https://github.com/Baio1977)** - Fork maintainer, Acidanthera modernization, VoodooInput 1.1.6+ TrackPoint/Palm support, Sleep/Wake recovery & adaptive 100Hz I2C fallback polling
- **[@blankmac](https://github.com/blankmac)** - Original AlpsHID author
- **[@kprinssu](https://github.com/kprinssu)** - Initial VoodooInput integration
- **[Acidanthera](https://github.com/acidanthera)** - `MacKernelSDK` & `VoodooInput`
- **[@juico](https://github.com/juico)**, **[@Lorys89](https://github.com/Lorys89)**, **[@Svilen88](https://github.com/Svilen88)**, **[@QuanTrieuPCYT](https://github.com/QuanTrieuPCYT)**, **[@mbarbierato](https://github.com/mbarbierato)** - U1/I2C testing and sensitivity calibration

</details>
