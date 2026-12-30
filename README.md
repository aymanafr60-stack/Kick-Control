# Kick Control V3

A rumble generator for techno kicks, as an effect (VST3 + standalone), with the same look as [Squelch](https://github.com/aymanafr60-stack/Juice-Acid). Put it on your kick's mixer track: the kick passes through untouched and the plugin builds a rumble from it.

**v0.3**
- Up to 3 rumble chains, each SPACE (reverb), ECHO (tempo-synced), DRIVE (6 types, 4x oversampled) and FILTER in any order
- GENERATE by style (peak time, hypnotic, hard techno, industrial, dub techno, rolling, hard trance), ROLL per chain, LOCK, UNDO
- Every roll is auto-levelled against your kick; the rumble never peaks above 3/4 of the kick
- Per-beat SHAPE: duck, swell, length with choke (reverb and echo are emptied before the next kick), 1/8 and 1/16 rolls, sync to the kick hits or the beat grid
- Band (low/high cut), align, flip, punch/rumble levels, soft clipper
- Scope: kick and rumble in two colours, where the rumble starts and stops, levels; live or preview

v0.1-v0.2 (synth kick instrument) are in the git history.

## Download
Every push to `main` builds the Windows plugin. Open **Actions**, click the latest green run, download **KickControl-Windows**. Install steps are in `INSTALL.txt`.

## Developer notes
- `Source/Dsp.h`, `Source/RumbleEngine.h`: the whole engine, plain C++ (no JUCE). `Source/Styles.h`: generator, styles, presets.
- `tools/render_test.cpp`: offline tests (untouched kick, hit detection, choke, roll safety, CPU):
  `g++ -O2 -std=c++17 -ISource tools/render_test.cpp -o render_test && ./render_test`
- `-DKC_TOOLS=ON` builds `KickShots`: plugin self-test + screenshots of every theme and page.
