# Blamsoft-XFXOrbit
Blamsoft XFX Orbit

XFX Orbit 2.0.0 is a 21 HP tabbed multi-effect for VCV Rack 2. Seven effects — compressor, EQ, chorus, phaser, distortion, delay and reverb — share one panel. The tab row shows one effect's knobs at a time. The CHAIN display bypasses an effect on click and reorders the chain on drag. Sidechain, clock sync and three assignable CV inputs stay on the panel.

The effect code is Blamsoft's own, brought over from Expanse (compressor, EQ, phaser, distortion, delay, reverb), VK-2 (chorus) and Zero (delay width). It is adapted to Rack's sample rate and to ±5 V audio.

## Changelog

### Beta 3

- Chorus rate follows the SYNC clock with note divisions (`1/8 div`) and falls back to Hz when the clock is unpatched.
- Right-click a clocked knob, or open the module's Clock sync menu, to keep that control in Hz or ms while a clock is patched. Patches that don't store the choice stay synced when a clock is connected.
- Each chain slot shows a hover tip: click to bypass, drag to reorder.

## Building

This is a [VCV Rack](https://vcvrack.com) plugin. It is built with the Rack plugin Makefile framework: set `RACK_DIR` to the Rack SDK (it defaults to `../..`, i.e. this folder is placed two levels below the Rack SDK, such as in `plugins/`) and run `make`. `make dist` packages the plugin.

A headless audio check lives in `tests/harness.cpp`. It links the effect sources without the Rack SDK.

## License

Released under the [MIT License](LICENSE). Copyright (c) 2026 Blamsoft, Inc.

## Third-party code

Panel lettering is outlined from these fonts in the panel SVGs. The chain display uses Segment14, as in the other XFX modules.

- **Barlow** (`res/fonts/Barlow-ExtraBold.ttf`, [OFL](res/fonts/OFL-barlow.txt)) — Copyright 2017 The Barlow Project Authors, SIL Open Font License 1.1.
- **Lexend Exa** (`res/fonts/LexendExa-ExtraBold.ttf`, [OFL](res/fonts/OFL-lexendexa.txt)) — Copyright 2018 The Lexend Project Authors, with Reserved Font Name “RevReading Lexend”, SIL Open Font License 1.1.
- **Segment14** (`res/Segment14.ttf`) — Copyright (c) 2009 Paul Flo Williams (paul@frixxon.co.uk), with Reserved Font Name Segment14, SIL Open Font License 1.1. The license text is embedded in the font file.

These components keep their own licenses.
