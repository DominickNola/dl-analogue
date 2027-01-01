# DL Analogue

**Lightning-fast analogue stereo console VU meter VST3 / AU / Standalone** with physically modeled D'Arsonval moving-coil action, 3 switchable console palettes, full resizing, meters-only collapse mode, and native macOS always-on-top pinning.

**Live iPad / Browser Interactive Prototype:** https://dominicknola.github.io/dl-analogue/

---

## Features

- **Authentic SSL-Style Physical Action (C++20 DSP):**
  - Full-wave rectifier calibrated to sine form factor ($\frac{\pi}{2\sqrt{2}}$) driving a true **2nd-order damped harmonic oscillator** (`300 ms` ANSI C16.5 / IEC 60268-17 rise & fall time, `~1.1%` natural overshoot, soft mechanical end-stop bumper rebound, sample-rate invariant from `44.1 kHz` to `384 kHz`).
  - Dual-needle console readout: primary tapered VU needle with soft cast drop shadow + secondary razor-thin red Peak/Hold needle (`Auto 2s`, `Infinite Hold`, or `Off` via right-click).
  - Recessed top-right Peak/Overload LED with warm incandescent bloom + `current` and `max` digital readouts (click either meter or `max` to reset).
  - Switchable **Mode** (`VU`, `VU Fast`, `PPM`), **LineUp** (`+4 dBu`, `0 dBu`, `+6 dBu`, `-10 dBV`), **Ref** (`-20` to `-9 dBFS`, default `-18.0 dBFS`), and **Routing** (`Stereo`, `Mid / Side`, `Mono`).
  - Zero-latency bit-exact audio pass-through, zero audio-thread allocations, and HiDPI cached static faceplates for ultra-low CPU at 60+ fps.
- **3 Switchable Palettes (Top-Bar Swatch Button):**
  - **A · Console Slate** (Default) — Matte charcoal console + cool-white recessed dials.
  - **B · Warm Tungsten** — Dark brushed espresso-bronze chassis + glowing amber vintage dials.
  - **C · Midnight Phosphor** — Stealth obsidian dark-mode dials + luminous ice-white scales & coral peaks.
- **Resizable + Meters-Only Collapse + Screen Pinning:**
  - Drag to resize smoothly from a slim pinned strip (`320 × 128`) up to a wide console meter bridge (`1800 × 1100`), persisted per Ableton session.
  - **Collapse button** hides the outer top bar, channel labels, and numeric readouts to show **purely the dual meters** edge-to-edge (hover top-right or double-click the bezel to restore).
  - **Pin button** (off by default) elevates the plugin window above Ableton Live and other apps using native macOS `NSWindow` floating level + `hidesOnDeactivate = NO`, cleanly restoring host window flags when unpinned.

---

## Install on Your Mac Mini (Ableton Live)

### Option 1 — Download Pre-Built Universal macOS Artifact from GitHub Actions
1. Open the **Actions** tab on GitHub → latest **Build DL Analogue VST3 / AU / Standalone** run → download **`DL-Analogue-macOS-Universal`**.
2. Copy into your plug-in folders:
   - `DL Analogue.vst3` → `~/Library/Audio/Plug-Ins/VST3/`
   - `DL Analogue.component` → `~/Library/Audio/Plug-Ins/Components/`
3. Rescan plug-ins in **Ableton Live** and drop **DL Analogue** onto your Master or Mix Bus.

### Option 2 — Build Locally in One Command
Requires Xcode Command Line Tools (`xcode-select --install`) and CMake (`brew install cmake`):

```bash
git clone https://github.com/DominickNola/dl-analogue.git
cd dl-analogue
./scripts/build-macos.sh
```

This fetches JUCE 8 via CMake `FetchContent`, builds Universal (`arm64` + `x86_64`) **VST3**, **AU**, and **Standalone**, runs the C++20 DSP physics test suite, and installs directly into `~/Library/Audio/Plug-Ins/`.

---

## Architecture

- [`source/dsp/AnalogMeterPhysics.h`](source/dsp/AnalogMeterPhysics.h) — Header-only C++20 2nd-order D'Arsonval moving-coil ODE, rectifier, mechanical stops, PPM mode, and overload LED.
- [`source/dsp/StereoMeterEngine.h`](source/dsp/StereoMeterEngine.h) — Lock-free stereo / Mid-Side / Mono engine bridging audio and UI threads via atomics.
- [`source/ui/AnalogVuMeterComponent.cpp`](source/ui/AnalogVuMeterComponent.cpp) — Cached HiDPI faceplate + fast per-frame needle/shadow/LED renderer.
- [`source/ui/PlatformPin_mac.mm`](source/ui/PlatformPin_mac.mm) — Native macOS `NSWindow` always-on-top pinning helper.
- [`tests/MeterPhysicsTests.cpp`](tests/MeterPhysicsTests.cpp) — Automated C++20 tests verifying 300 ms rise time, 1.0–1.5% overshoot, fall time, sample-rate invariance, and M/S routing.
- [`web/`](web/) — Live interactive iPad/browser prototype running the exact same 2nd-order physics with built-in Web Audio test signals and live mic input.
