# AlpsHID Code Modernization & Technical Guide

This technical guide documents all code-level modifications, architectural updates, bug fixes, and build system improvements made in this fork to align **AlpsHID** with modern **VoodooInput (1.1.6+)** and the current **VoodooI2C / VoodooI2CHID** architecture.

---

## 1. Summary of Modified Files

| File | Scope of Changes |
| :--- | :--- |
| `AlpsHID/AlpsHID.hpp` | Removed legacy Trackpoint header include, migrated `spInputMessage` to `TrackpointReport`, added `USBSpec.h`, declared `willTerminate`, added `ignore_all` flag and keyboard touch-toggle message IDs. |
| `AlpsHID/AlpsHID.cpp` | Migrated Trackpoint reporting to `kIOMessageVoodooTrackpointMessage`, enabled native T4 palm rejection (`kMT2FingerTypePalm`), aligned lifecycle to `willTerminate()`, scoped `VoodooI2CServices Supported` to non-USB transport on `hid_interface`, added keyboard touch-toggle handlers, fixed `u1_device_init()` return-code checks, and guarded `handleStop()`. |
| `AlpsHID/Info.plist` | Added `VoodooInput Trackpoint` personality dictionary (`Button Count`, `Deadzone`, multipliers/divisors) and removed strict `com.alexandred.VoodooI2C` dependency from `OSBundleLibraries`. |
| `AlpsHID.xcodeproj/project.pbxproj` | Updated `HEADER_SEARCH_PATHS` across `Debug` and `Release` to support both local SDK checkouts and Acidanthera CI `bootstrap.sh` paths. |
| `.github/workflows/main.yml` | Updated CI workflow with `BUILD_MODE: prebuilt` to bootstrap the latest `MacKernelSDK` and official `VoodooInput` release headers, run Clang static analysis, and package `Debug` and `Release` kext artifacts. |

---

## 2. VoodooInput 1.1.6+ Integration

### 2.1 Unified Trackpoint Reporting (`TrackpointReport`)
- **Files:** `AlpsHID/AlpsHID.hpp`, `AlpsHID/AlpsHID.cpp`
- **Previous Implementation:** Used `RelativePointerEvent` and sent packets via `kIOMessageVoodooTrackpointRelativePointer`, dividing rawStickPointer deltas (`dx / 4`, `dy / 4`) directly in C++ without VoodooInput's native middle-button scroll state machine.
- **New Implementation:**
  - Replaced `RelativePointerEvent spInputMessage;` with `TrackpointReport spInputMessage;` in `AlpsHIDEventDriver`.
  - Updated both `U1_ABSOLUTE_REPORT_ID` (physical button events during touchpad frames) and `U1_SP_ABSOLUTE_REPORT_ID` (StickPointer movement frames) in `u1_raw_event()` to send `TrackpointReport` via `kIOMessageVoodooTrackpointMessage`.
  - Removed hardcoded `/4` division in C++ so VoodooInput handles scaling dynamically.
- **Result:** Enables VoodooInput's native middle-button scroll state machine (`NOT_PRESSED` -> `PRESSED` -> `SCROLLED`), preventing unintended middle-click events while scrolling.

### 2.2 Dynamic Trackpoint Configuration (`Info.plist`)
- **File:** `AlpsHID/Info.plist`
- Added the `VoodooInput Trackpoint` dictionary under `IOKitPersonalities -> AlpsHIDEventDriver` (preserving the original `/4` scaling through divisors):
  - `Button Count`: `3`
  - `Deadzone`: `1`
  - `Mouse Multiplier X` / `Mouse Multiplier Y`: `1`
  - `Mouse Divisor X` / `Mouse Divisor Y`: `4`
  - `Scroll Multiplier X` / `Scroll Multiplier Y`: `1`
  - `Scroll Divisor X` / `Scroll Divisor Y`: `4`

### 2.3 Native Palm Rejection (`kMT2FingerTypePalm`)
- **File:** `AlpsHID/AlpsHID.cpp` (`t4_raw_event`)
- **Previous Implementation:** When the hardware palm bit (`reportData.contact[i].palm & 0x80`) was detected on any contact, `t4_raw_event()` immediately executed `return;`, dropping the entire HID frame and freezing active fingers.
- **New Implementation:** Individual contacts with `palm & 0x80` are now flagged with `transducer->fingerType = kMT2FingerTypePalm` and forwarded to `VoodooInput`, allowing macOS to smoothly reject palm contacts without interrupting active gestures.

---

## 3. VoodooI2C & VoodooI2CHID Architecture Alignment

### 3.1 Decoupled `OSBundleLibraries` Dependency
- **File:** `AlpsHID/Info.plist`
- Removed `<key>com.alexandred.VoodooI2C</key>` from `OSBundleLibraries`.
- `AlpsHID` binds directly to `IOHIDInterface` (`IOProbeScore = 1000`) and communicates upward with `VoodooInput`. Removing the hard version link prevents load failures across `VoodooI2C` updates (`2.9.x`, `3.x+`) and allows standalone operation on USB-attached Alps/Cirque touchpads.

### 3.2 HID Interface Teardown (`willTerminate`)
- **Files:** `AlpsHID/AlpsHID.hpp`, `AlpsHID/AlpsHID.cpp`
- Replaced `didTerminate()` with `willTerminate(IOService* provider, IOOptionBits options)` to match modern `VoodooI2CMultitouchHIDEventDriver`.
- Closes `hid_interface` and safely releases `voodooInputInstance` via `OSSafeReleaseNULL(voodooInputInstance)` prior to provider teardown during sleep, shutdown, or device unplug.

### 3.3 Transport-Scoped `"VoodooI2CServices Supported"` Property
- **Files:** `AlpsHID/AlpsHID.hpp`, `AlpsHID/AlpsHID.cpp`
- Added `#include <IOKit/usb/USBSpec.h>`.
- Moved `setProperty("VoodooI2CServices Supported", kOSBooleanTrue)` out of `start()` (on `this`) and placed it inside `handleStart()` directly on `hid_interface`, scoped strictly to non-USB transports (`strncmp(transport->getCStringNoCopy(), kIOHIDTransportUSBValue, strlen(kIOHIDTransportUSBValue)) != 0`).

### 3.4 Keyboard Touchpad Toggle Support (`Fn` Hotkeys)
- **Files:** `AlpsHID/AlpsHID.hpp`, `AlpsHID/AlpsHID.cpp`
- Added `kKeyboardSetTouchStatus` (`iokit_vendor_specific_msg(100)`) and `kKeyboardGetTouchStatus` (`iokit_vendor_specific_msg(101)`) alongside `kKeyboardKeyPressTime` (`110`) in `AlpsHIDEventDriver::message()`.
- Added `bool ignore_all` (initialized to `false` in `start()`) and early-exit guards (`if (ignore_all) return;`) at the entry of `t4_raw_event()` and `u1_raw_event()` to support hardware touchpad-disable keys via `VoodooPS2Keyboard`.

---

## 4. Driver Stability & Bug Fixes

- **U1 Register Initialization Error Handling (`u1_device_init`):** Fixed 8 consecutive calls to `u1_read_write_register()` where the `IOReturn` return value was not assigned to `ret` prior to checking `if (ret != kIOReturnSuccess)`.
- **Safe `handleStop()` Cleanup:** Added a null check (`if (command_gate)`) before removing `command_gate` from `work_loop` to avoid potential kernel panics if `start()` fails early before `command_gate` allocation.

---

## 5. Build System & CI Modernization

- **SDK Header Includes (`AlpsHID.hpp`):** Replaced frozen relative submodule paths (`../VoodooInput/VoodooInput/VoodooInputMultitouch/...`) with angle-bracket SDK includes (`<VoodooInputMultitouch/VoodooInputTransducer.h>` and `<VoodooInputMultitouch/VoodooInputMessages.h>`).
- **Xcode Search Paths (`project.pbxproj`):** Configured `HEADER_SEARCH_PATHS` across `Debug` and `Release` to resolve both local SDK checkouts and Acidanthera's `bootstrap.sh` SDK output directory (`$(PROJECT_DIR)/VoodooInput/$(CONFIGURATION)/VoodooInput.kext/Contents/Resources`).
- **GitHub Actions CI (`.github/workflows/main.yml`):** Configured `BUILD_MODE: prebuilt` to download the latest `MacKernelSDK` and official `VoodooInput` release headers automatically, run Clang static analysis, and package `Debug` and `Release` `.zip` artifacts.


---

## 6. Acidanthera-Style Logging, `PhysicalScale` & Build Hardening (Latest Update)

- **Dedicated `os_log` Subsystem & `-alpshiddbg`:** Replaced raw `IOLog` statements with `SYSLOG` and `DBGLOG` macros backed by `os_log_create("com.baio1977.AlpsHID", "AlpsHID")`. Verbose packet/touch/trackpoint logs only emit in `DEBUG` builds when `-alpshiddbg` is present in `boot-args`.
- **Two-Finger Scroll Calibration (`PhysicalScale`):** Compact U1 touchpads (such as the Dell Latitude 5280 at `94.3 mm x 49.2 mm`) report small `Physical Max X/Y` dimensions to `VoodooInputSimulatorDevice`, resulting in short two-finger scroll travel. `u1_device_init()` now reads `PhysicalScale` (default `100%`, range 50-400) from `Info.plist` and scales `Physical Max X/Y` isotropically while preserving the sensor aspect ratio.
- **Deployment Target & Static Analysis:** Updated `MACOSX_DEPLOYMENT_TARGET` from `10.11` to `10.13`, zero-initialized `alps_dev pri_data = {}` to resolve Clang Static Analyzer uninitialized field warnings, and added `VendorID` (`1102`) to `IOKitPersonalities` for clean `IOHIDInterface` matching.
