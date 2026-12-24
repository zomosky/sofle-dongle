# Sofle-Dongle v1 Implementation Plan

> **For agentic workers:** Execute stage-by-stage on isolated branch `feat/dongle-v1` (worktree `.worktrees/dongle-v1`), keeping `main` completely untouched. Verify each stage with real build/DRC/BVH evidence before moving to the next.

**Goal:** Deliver a complete, production-ready `Sofle-Dongle v1` subsystem inside `sofle-stack` on branch `feat/dongle-v1`: ZMK dual-mode USB/BLE Dongle firmware (with 1-to-2 split sync for existing RGB/OLED/Soft-Off features, adaptive USB 20 FPS / battery low-refresh 1.3" SH1106 UI, dual zero-leakage PWM RGB LEDs, 10 min shallow idle + 1 h battery-only deep sleep + hardware key wakeup), JLC 2-layer EasyEDA Pro carrier PCB (`47.0 × 56.0 mm`), and Bambu X2D parametric `build123d` enclosure (`~51.0 × 60.0 × 17.0 mm`) with Blender BVH zero-interference verification.

**Architecture:**
- **Firmware (`firmware/`)**: Decouple left/right identity from Central/Peripheral role in `sofle_oled_screen.c` and `sofle_rgb_engine.c`; generalize Central sync to `0 .. CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS - 1`; add `sofle_dongle` shield (`zmk,kscan-composite` + `row-offset = <5>` wrapping `zmk,kscan-gpio-direct` with `wakeup-source;`), `sofle_dongle_screen.c` (128×64 SH1106 4-page adaptive-refresh dashboard/pet/status/vibe), `sofle_dongle_led.c` (dual PWM0/PWM1 common-anode RGB + `sofle_dongle_vibe_set_state` V2 hook API), and 6-target `build.yaml` / `build_local.sh`.
- **PCB (`pcb/`)**: Single-source machine-readable spec (`generate_dongle_spec.py` → `sofle_dongle_v1_spec.json`), EasyEDA Pro schematic & PCB generator scripts (`eda_scripts/`), manufacturing BOM/CPL/Gerber/soldering guide & `DESIGN_SPEC.md`, strictly matching the `502535` + `ProMicro nRF52840` side-by-side `-Z` layout and `1.3" SH1106` + `Choc V1` + `3× microswitches` + `2× 1615 RGB` + `ALPS SSSS811101` + `J_EXP 8P` layout.
- **Mechanical CAD (`src/dongle_*.py`, `scripts/build_dongle.py`, `scripts/blender_verify_dongle.py`)**: Parametric `build123d` top/bottom wedge enclosure (`6°` tilt, FDM-safe convex power curves ≤ 40° overhang, internal 1.3" acrylic pocket, `Φ2.0 mm` light-pipe holes, Choc well, floating microswitch plungers, `ALPS` anti-shear power slider, recessed `RSW1` pin, TPU `J_EXP` plug, hidden `Φ6×2 mm` magnets) verified with Blender BVH (`0.00 mm` collision).

**Tech Stack:** ZMK / Zephyr RTOS (Docker `zmkfirmware/zmk-build-arm:stable`), C, Devicetree, Kconfig, Python (`uv`, `build123d`, `trimesh`, `numpy`), EasyEDA Pro JS/Python pipeline, Blender 4.x headless BVH & Cycles/EEVEE verification.

**Spec:** `docs/design/specs/2026-12-14-sofle-dongle-design.md`

## Global Constraints
- Branch isolation: ALL changes live exclusively inside `.worktrees/dongle-v1` (`feat/dongle-v1`); zero edits to `main`.
- Power & sleep: `CONFIG_ZMK_IDLE_TIMEOUT=600000` (10 min), `CONFIG_ZMK_SLEEP=y`, `CONFIG_ZMK_IDLE_SLEEP_TIMEOUT=3600000` (1 h battery-only deep sleep; USB never enters System OFF).
- Wakeup: `SW1..SW4` via `zmk,kscan-gpio-direct` with `wakeup-source;` inside `zmk,kscan-composite` (`row-offset = <5>`) so Dongle keys emit `RC(5,0)..RC(5,3)` with zero collision against Left `RC(0..4,0..5)` and Right `RC(0..4,6..11)`.
- Soft-off semantics: Keyboard `&sofle_soft_off` broadcasts peripheral soft-off to Left & Right halves (disabling keycap wake for Zippo case); Dongle itself stays awake (uses physical `ALPS SSSS811101` switch for storage).
- Hardware BOM lock: `ProMicro nRF52840` (`JP_BAT_RAW` default bridged + `PAD_BPLUS`), `502535` 500 mAh LiPo (`25×35×5.0 mm`), `ALPS SSSS811101` (`C109335`, 300 mA), `A1254WR-S-2P` (`C272975`), `TS-1088-AR02016` (`C720477`), `1.3" SH1106` (`JP_OLED_VCC/GND` dual pinout), `1× Kailh Choc V1` (`C5184524`), `3× Kailh 6×6×7.3 silent microswitches`, `2× XL-1615RGBC` common-anode RGB (`1.5kΩ/2.2kΩ`), `8P J_EXP`.
- Zero-leakage LEDs: Discrete common-anode PWM RGB LEDs driven by `pwm0`/`pwm1`, releasing PWM when off (`0.000 mA`).

## Review Focus
1. **Row/column collision between Dongle local keys and Left peripheral**: Verify `sofle_dongle` matrix transform maps `RC(5,0)..RC(5,3)` to keymap indices `60..63` and `kscan-composite` applies `row-offset = <5>`.
2. **Standalone Left/Right regression**: Verify `sofle_v21_left_studio` and `sofle_v21_right` still build cleanly with `IS_LEFT_HALF` / `CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS=1` and zero behavioral regression.
3. **Peripheral soft-off reliability**: Verify peripheral halves execute `zmk_pm_soft_off()` when receiving the custom `SOFLE_SYS_SOFT_OFF` behavior invocation from Central, while Central skips `zmk_pm_soft_off()` when `CONFIG_SOFLE_IS_DONGLE=y`.
4. **USB high-refresh vs battery adaptive low-refresh & blanking**: Verify `sofle_dongle_screen.c` runs `~55 ms` (~18 FPS) on USB, `125 ms → 625 ms` on battery, shows screensaver (not blank) on USB idle, and blanks OLED on battery idle (`10 min`).
5. **Mechanical clearance & zero overlap**: Verify `U1` (`18×33.3`), `502535` (`25×35`), `SW1` Choc hotswap socket, `SW_PWR`, `RSW1`, `CN1`, and `J_EXP` have `0.00 mm` collision in Blender BVH static + key travel checks.

---

### Task 1: Refactor ZMK Custom Modules for 1-to-N Split Sync + Dongle Shield, Adaptive 1.3" OLED & Dual PWM RGB LED

**Files:**
- Modify: `firmware/module/Kconfig`, `firmware/module/CMakeLists.txt`, `firmware/module/include/sofle_features.h`, `firmware/module/include/dt-bindings/zmk/sofle_custom.h`
- Modify: `firmware/module/src/sofle_rgb_engine.c`, `firmware/module/src/sofle_oled_screen.c`
- Create: `firmware/module/dts/bindings/behaviors/zmk,behavior-sofle-vibe.yaml`, `firmware/module/dts/bindings/behaviors/zmk,behavior-sofle-power.yaml`
- Create: `firmware/module/src/sofle_dongle_led.c`, `firmware/module/src/sofle_dongle_screen.c`, `firmware/module/src/sofle_dongle_vibe.c`
- Create: `firmware/config/boards/shields/sofle_dongle/{Kconfig.shield,Kconfig.defconfig,sofle_dongle.overlay,sofle_dongle.conf,sofle_dongle.keymap}`
- Create: `firmware/config/sofle_left_periph.conf`
- Modify: `firmware/config/sofle.conf`, `firmware/config/sofle_left.conf`, `firmware/config/sofle_right.conf`, `firmware/config/sofle_common.dtsi`, `firmware/config/sofle.keymap`, `firmware/build.yaml`, `firmware/build_local.sh`

**Verification:**
- Run `firmware/build_local.sh all` (builds all 6 targets: `sofle_v21_left_studio`, `sofle_v21_right`, `sofle_v21_dongle_studio`, `sofle_v21_left_periph`, `sofle_v21_right_periph`, `sofle_v21_settings_reset`).
- Inspect generated `.config` and `zephyr.dts` for `dongle` build to verify `CONFIG_ZMK_IDLE_TIMEOUT=600000`, `CONFIG_ZMK_SLEEP=y`, `CONFIG_ZMK_IDLE_SLEEP_TIMEOUT=3600000`, `CONFIG_ZMK_STUDIO=y`, `wakeup-source`, `sh1106`, `pwm0`/`pwm1`, and `row-offset = <5>`.

---

### Task 2: `Sofle-Dongle-v1` PCB Design Spec, Schematic/Layout Engine & Manufacturing Outputs

**Files:**
- Create: `pcb/DESIGN_SPEC.md`
- Create: `pcb/spec/generate_dongle_spec.py` → outputs `pcb/spec/sofle_dongle_v1_spec.json`
- Create: `pcb/eda_scripts/build_dongle_eda.py` (generates complete EasyEDA Pro library, schematic & 2-layer PCB jobs compatible with `pcb/eda_scripts/run_all_eda.py` + offline DRC/netlist/DFM/clearance verifier)
- Create: `pcb/manufacture/Sofle-Dongle-v1_Procurement_BOM.csv` & `pcb/docs/soldering_guide.html`

**Verification:**
- Run `uv run python pcb/spec/generate_dongle_spec.py` and `uv run python pcb/eda_scripts/build_dongle_eda.py --verify` — 0 DRC violations, 100% netlist match against spec pin table, 0 mechanical keepout overlap, `run_all_eda.py --dry-run` passes.

---

### Task 3: Parametric `build123d` 3D Enclosure, Small Parts & Blender BVH Interference Verification

**Files:**
- Create: `src/dongle_config.py`, `src/dongle_case.py`
- Create: `scripts/build_dongle.py`, `scripts/blender_verify_dongle.py`
- Output: `out/step/*.step`, `out/stl/*.stl`, `out/dongle_interference_report.md`, `renders/*.png`

**Verification:**
- Run `uv run python scripts/build_dongle.py` to export all STEP/STL parts (`dongle_top`, `dongle_bottom`, `dongle_power_slider`, `dongle_reset_pin`, `dongle_keycap_k23`, `dongle_keycap_k4`, `dongle_exp_plug`, `dongle_lightpipe_pair`).
- Run `/Applications/Blender.app/Contents/MacOS/Blender --background --factory-startup --python scripts/blender_verify_dongle.py` to verify `0.00 mm` static/travel BVH interference across PCB, ProMicro, `502535` battery, 1.3" SH1106, acrylic plate, Choc V1 switch/keycap, `SW2..SW4` microswitches/plungers, `ALPS` slider, `RSW1` pin, and `Φ6×2 mm` magnets, and render hero/cutaway/exploded views.
