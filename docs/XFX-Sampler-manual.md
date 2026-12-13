# XFX Sampler

XFX Sampler is a 24 HP looper and performance sampler in the Blamsoft XFX plugin. The module slug is Sampler. One shared recorder fills two stereo buffers, A and B. Up to 16 voices play the active buffer.

The panel is 360 by 380 pixels. LOOP, PLAY, and GRAIN are the three tabs. The function strip is REC, PLAY, ODUB, MULT, INS, REV, UNDO, and SWAP. A function fires on mouse release. Shift-click MULT to divide. Right-click UNDO to redo.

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

## Buffers

Audio is stored in pages of 16384 stereo frames. The page table addresses 120 seconds at the host rate, and it stops at 11,520,000 frames, which is 120 seconds at 96 kHz. The module keeps two buffers, A and B.

A worker thread keeps spare pages ready. The audio thread never allocates. If the spare pool is empty, recording stops and the module reports NO MEMORY. Writing a page that undo still holds copies that page first, so undo stays bit-exact.

SWAP arms a switch to the other buffer. It happens at the next loop start, and the two buffers crossfade with an equal-power curve for the Fade time. Fade is `50` to the power of the knob, from 1 ms to 50 ms.

The screen draws the active buffer and a playhead. It is the loop overview, not a decorative waveform.

## Looper

REC captures the first loop into the active buffer. While that buffer is already playing, REC writes the other buffer instead, and the screen shows A READY or B READY until SWAP. A second press, or a REC gate, closes the recording. With Quantize set to Beat or Bar, the start, the overdub, and the end wait for the clock. Bars are counted from the loop start. The REC and PLAY gates are Schmitt triggers, low at 0.1 V and high at 2 V.

Overdub mixes the input with the existing audio: new = old × Feedback + input. Feedback is 0 to 100 percent. The rising edge of ODUB pushes an undo point.

Multiply keeps layering whole cycles onto the end of the loop, using the same feedback mix. Divide, on Shift-click MULT or a Divide CV, keeps the half of the loop that contains the playhead. Insert records a section and splices it in at the playhead when INS is released. Reverse flips the play direction.

Undo and Redo keep 8 levels per buffer. Undo is the UNDO cell. Redo is a right-click on that cell, or a Redo CV. Levels past 8 drop the oldest one.

Record mode selects Overdub, Replace, or Dynamic. Overdub is the ODUB cell above. Replace punches new audio into the current loop without clearing it. Dynamic waits until the input crosses Threshold, writes a 20 ms pre-roll, and stops after 400 ms of silence.

SYNC follows a clock the way XFX Chain does: a rising edge through 1 V, with a period from about 15 ms to 2 seconds. Quantize Off closes a recording immediately. Beat and Bar hold the recording until the next clock, and Bar also waits for the Bars count.

TRIG sends a 10 V pulse, 5 ms long, when the loop wraps. Phasor is a CV target: 0 to 10 V places the playhead in the window. Start and Length choose that window. Speed near 1× snaps to 1×. Speed is clamped to ±8×. The Pitch knob is in semitones, and each voice adds its own V/OCT.

## Engines

The Engine knob selects Tape, Stretch, or Grain. BLUR is the Blur knob, and it is applied after the engine. At 0, BLUR is a straight copy of the engine output.

Tape is a linear read, or cubic from the right-click menu. Stretch is an overlap-add of 1024-sample frames with a hop of 512, so time and pitch can move separately. Grain runs 16 grains per voice. Size runs from 5 ms to 500 ms. The grain positions come from an xorshift generator seeded per voice, not from Rack's random source. BLUR is a 512-point FFT with a Hann window and 50 percent overlap. At 0 it is a straight copy of the engine output.

On this machine, BLUR costs about 0.3 µs per sample for one voice and about 3.1 µs per sample for 16 voices. Grain costs about 0.4 µs and 5.0 µs for the same counts.

## CV, WAV, and sample rate

Each of the four CV inputs can target any knob, any function cell, or Redo, Divide, Phasor, and Velocity. The trim is −100 to +100 percent. A bipolar Speed, Pitch, or Scan control uses its full span. Other continuous knobs move by the raw volts, scaled by the trim. Assignments are stored in the patch.

Load WAV into A, Load WAV into B, Save A as WAV, and Save B as WAV are on the right-click menu. Files are 32-bit float. A mono file is copied to both channels, and extra channels keep the first two. If the file rate differs from the host, the buffer is resampled with an 8-point windowed sinc before the 120 second cap. The same resampler runs when the host sample rate changes, so pitch stays put. Saving the patch writes bufferA.wav and bufferB.wav next to the module, and opening the patch loads them back. One undo level is pushed when a file lands.

## What this build does not do yet

The original single-voice budget of a few microseconds per frame was for one Tape voice. Sixteen voices of the reduced Stretch, Grain, and BLUR engines are in this build and covered by the headless checks. A 2048-point WSOLA, 32 grains on every voice, and a 2048-point BLUR STFT are not. The loop audio is not embedded in the patch. Click-to-set start, MIDI mapping, and a sanitizer job in CI are not in this branch.
