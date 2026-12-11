# VVST — Vibe-Coding VST3 Plugin for FL Studio

**VVST** is a native C++ / JUCE **VST3 audio effect (`VVST.vst3`)** and **polyphonic MIDI synthesizer (`VVST Synth.vst3`)** for FL Studio that can **vibe-code itself in real time** via the **Google Gemini API**.

Chat with Gemini inside the hideable right-side panel to create, redesign, or tweak the plugin's live DSP signal chain, modulation matrix, GUI layout, and visual theme — with **instant lock-free audio hot-swapping** and **full FL Studio parameter automation**.

---

## Features

- **In-Plugin Gemini Vibe Coding**:
  - Hideable right-side AI chat sidebar (`Hide Chat` / `Show Chat`).
  - Automatic JSON schema validation + **self-healing retry loop** if a generated patch has any invalid node or parameter reference.
  - Preserves existing VST3 parameter slot indices during iterative edits so FL Studio automation clips don't break.
- **Two-Tier AI Behavior Manuals (Saved as JSON)**:
  1. **Default Global Manual** — saved globally to `%APPDATA%\VVST\config.json` and applied across all instances and projects.
  2. **Local Plugin Manual** — scoped strictly to the current plugin instance (persisted inside FL Studio `.flp` saves and exported `.vvst.json` presets).
- **Full FL Studio Automation**:
  - 64 dynamically named, host-exposed VST3 automation parameter slots + global `Bypass`, `Input Gain`, `Global Mix`, and `Output Gain`.
  - Full support for FL Studio *Last tweaked → Create automation clip*, *Browse parameters*, *Link to controller*, and native VST3 right-click parameter menus.
- **Pitch-Locked 5-Period Oscilloscope (Auto-Zoom)**:
  - McLeod Pitch Method (NSDF) + parabolic interpolation + rising zero-crossing sub-sample trigger lock.
  - Always displays **exactly 5 periods** (`1T`–`5T` markers) with smooth automatic vertical zoom, detected frequency, musical note readout, and window duration.
- **6 Built-In GUI Theme Presets**:
  - *Studio Slate*, *Vintage Analog*, *Cyberpunk Neon*, *Minimal Braun*, *Retro CRT*, and *Aurora Glass*.
- **State-of-the-Art Studio Extras**:
  - Real-time 22-node modular DSP engine (`osc`, `noise`, `adsr`, `lfo`, `env_follower`, `svf`, `biquad`, `comb`, `formant`, `saturator`, `bitcrush`, `waveshaper`, `delay`, `chorus`, `phaser`, `reverb` with shimmer & freeze, `granular`, `compressor`, `gate`, `stereo`, `gain`, `ringmod`) + modulation matrix.
  - 15 ms equal-power click-free DSP hot-swap crossfading + NaN/Inf/DC blocker + ear-protection safety limiter.
  - Logarithmic FFT spectrum analyzer + stereo IN/OUT peak meters.
  - Undo/Redo version history stack, A/B comparison slots, live `{ }` JSON/DSP Inspector, `.vvst.json` export/import, and 6 starter presets.

---

## Installing in FL Studio (Windows)

After building, copy both generated VST3 bundles into FL Studio's VST3 folder:

- `build/VVST_FX_artefacts/Release/VST3/VVST.vst3` → `C:\Program Files\Common Files\VST3\VVST.vst3`
- `build/VVST_Synth_artefacts/Release/VST3/VVST Synth.vst3` → `C:\Program Files\Common Files\VST3\VVST Synth.vst3`

Then in **FL Studio**:
1. Open **Options → Manage plugins** and click **Find installed plugins**.
2. Load **VVST** on any Mixer Track (effects) or **VVST Synth** in the Channel Rack (MIDI instruments).
3. Click **Settings** in the top bar, enter your **Gemini API Key** (or set the `GEMINI_API_KEY` environment variable), customize your **Default Global Manual** and **Local Plugin Manual**, and start vibe-coding!

---

## Installing in FL Studio (macOS — No Xcode Required!)

Because macOS VST3/AU plugins require Apple's macOS SDK to compile, this branch (`macos-support`) includes:
- Native macOS HTTPS networking (`NSURLSession` via JUCE) in `Source/AI/GeminiClient.cpp`
- Universal Binary (`arm64` Apple Silicon + `x86_64` Intel) **VST3 + AU + Standalone** targets
- Automated **GitHub Actions cloud builds** (`.github/workflows/build.yml`) using free GitHub `macos-15` runners

### Zero-Setup Steps for macOS
1. Push this repo to a free GitHub repository (public or private):
   ```powershell
   git remote add origin https://github.com/<your-username>/VVST.git
   git push -u origin macos-support
   ```
2. Open your repo on GitHub → **Actions** tab → click the finished **Build VVST (macOS Universal & Windows x64)** run → download **`VVST-macOS-Universal.zip`**.
3. On your Mac, unzip `VVST-macOS-Universal.zip` and double-click **`Install_VVST_macOS.command`** (or right-click → Open if macOS asks). It automatically clears quarantine, ad-hoc signs, and installs:
   - `~/Library/Audio/Plug-Ins/VST3/VVST.vst3` & `VVST Synth.vst3`
   - `~/Library/Audio/Plug-Ins/Components/VVST.component` & `VVST Synth.component`
4. Open **FL Studio → Options → Manage plugins → Find installed plugins**.

---

## Building from Source

```powershell
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
.\build\VVSTTests_artefacts\Release\VVSTTests.exe
```
