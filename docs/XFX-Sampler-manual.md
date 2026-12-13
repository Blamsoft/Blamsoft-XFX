# XFX Sampler

XFX Sampler is a 24 HP looper and performance sampler in the Blamsoft XFX plugin. This alpha plays a shared stereo loop on up to 16 voices. The full Stretch, Grain, and BLUR engines, the Echoplex editing set, WAV files, and the paged buffer are still ahead in the build order.

## Polyphony

Playback follows XFX Wave and XFX F-35.

- XFX Wave sets the channel count from its pitch input, uses one voice when that input is empty, and turns pitch volts into a note with `60 + 12 * volts`.
- XFX F-35 allocates one state block per channel, up to 16, and reads a per-channel CV when that channel exists, otherwise channel 0.
- Sampler playback uses the wider of V/OCT and the PLAY gate, at least 1 channel, and at most 16. Each channel is one voice, created when the module is created. Outputs use `setChannels` for the same count.
- The right-click item "Sum outputs to mono" adds the voices into one stereo pair. XFX Wave and XFX F-35 do not have this switch. It is here because a sampler patch often wants a single output.
- The recorder is shared. Polyphonic cables on IN I and IN II are summed. They are not one loop per channel.

0 V on V/OCT is MIDI note 60, which is unity playback speed before the Pitch knob. 1 V is one octave up.

## Key zones

Zones are edited from the right-click menu, under "Key zones", and they are stored in the patch. Each zone has a key range, a velocity range, a root note, and a pitch-tracking flag. A voice sounds only when its note and its velocity fall inside a zone. Pitch tracking plays that voice relative to the zone's root. Tracking off holds the root.

Velocity is 0 to 10 V. Assign one of the four CV inputs to Velocity. A polyphonic velocity cable is read per channel, with the same channel-0 fallback as XFX F-35. If no velocity CV is assigned, every voice is treated as 10 V, so a zone's full velocity range matches.

An optional second velocity layer can lower the gain inside a narrower velocity range. It is off unless its low end is at or below its high end.

With no zones, every voice plays the whole loop. That is the default.

## What this alpha does

- Record and Play on one shared loop, up to 10 seconds at 48 kHz.
- Tape playback, linear interpolation, per voice, including reverse.
- Key zones, velocity, and sum-to-mono.
- The three panel tabs, the function strip, and the jacks.

## What is not in this build yet

Paged copy-on-write buffers, the worker thread, overdub, multiply, divide, insert, undo, swap, sync and quantize, Replace and Dynamic record, the Stretch, Grain, and BLUR engines, WAV load and save, and sample-rate resampling. Those follow the spec's build order after this step.
