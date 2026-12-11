# Blamsoft-XFXOrbit
Blamsoft XFX Orbit

XFX Orbit 2.0.0 is an alpha build of a 20 HP tabbed multi-effect for VCV Rack 2. Seven effects — compressor, EQ, chorus, phaser, distortion, delay and reverb — share one panel. The tab row shows one effect's knobs at a time. The CHAIN display bypasses an effect on click and reorders the chain on drag. Sidechain, clock sync and three assignable CV inputs stay on the panel.

The effect code is Blamsoft's own, brought over from Expanse (compressor, EQ, phaser, distortion, delay, reverb), VK-2 (chorus) and Zero (delay width). It is adapted to Rack's sample rate and to ±5 V audio.

## Building

This is a [VCV Rack](https://vcvrack.com) plugin. It is built with the Rack plugin Makefile framework: set `RACK_DIR` to the Rack SDK (it defaults to `../..`, i.e. this folder is placed two levels below the Rack SDK, such as in `plugins/`) and run `make`. `make dist` packages the plugin.

A headless audio check lives in `tests/harness.cpp`. It links the effect sources without the Rack SDK.

## License

Released under the [MIT License](LICENSE). Copyright (c) 2026 Blamsoft, Inc.

Panel lettering uses [Barlow](res/fonts/OFL-barlow.txt) and [Lexend Exa](res/fonts/OFL-lexendexa.txt), both under the SIL Open Font License. The text is outlined in the panel SVGs. The chain display uses Segment14, as in the other XFX modules.
