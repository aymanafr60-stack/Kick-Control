# Kick Control

A VST3 kick designer for techno and trance, built to match [Squelch](https://github.com/aymanafr60-stack/Juice-Acid) (same themes, knobs and fonts).

**v0.1**: synth kick (sine with pitch drop), click layer (noise or snap), optional sample layer, transient punch, 4x oversampled drive (soft / hard / tube / fold / crush), EQ, compressor, clipper, live scope, and 7 starter presets (909 techno, driven techno, trance, psytrance).

**Next (v0.2)**: rumble section, note-length or tempo-based rumble cut, kick-only / rumble-only output modes, rumble presets.

## Download
Every push to `main` builds the Windows plugin automatically. Open the **Actions** tab, click the latest green run and download **KickControl-Windows** at the bottom. Install steps are in `INSTALL.txt`.

## Developer notes
- `Source/KickEngine.h` is the whole sound engine, in plain C++ (no JUCE).
- `tools/render_test.cpp` renders every preset to WAV and checks levels, pitch and stability:
  `g++ -O2 -std=c++17 -ISource tools/render_test.cpp -o render_test && ./render_test`
- `-DKC_TOOLS=ON` builds `KickShots`, which saves screenshots of every theme and page.
