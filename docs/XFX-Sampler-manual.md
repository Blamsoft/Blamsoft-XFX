# XFX Sampler

XFX Sampler is a 24 HP sampler in the Blamsoft XFX plugin. The module slug is Sampler. It plays one-shot and gated notes from a keyboard, and it can still loop. One shared recorder fills two stereo buffers, A and B. Up to 16 voices play the active buffer.

The panel is 360 by 380 pixels. PLAY, LOOP, and GRAIN are the three tabs, top to bottom. The function strip is REC, PLAY, ODUB, LOAD, CROP, REV, UNDO, and SWAP. A function fires on mouse press. Right-click UNDO to redo. LOAD opens a WAV into the active buffer, and dropping a WAV on the module does the same. CROP trims leading and trailing silence below the crop threshold (default −60 dBFS), keeps a 5 ms fade, and can be undone. If Start or Length is off its default, CROP keeps that window instead. The cell flashes when pressed. Right-click sets the threshold.

The PLAY tab is MODE, START, LENGTH, ROOT, and PITCH, then ATTACK, RELEASE, SPEED, and GLIDE. ENGINE sits on the GRAIN tab. Slices, Slice, Direction, Multiply, and Divide are on the right-click Playback menu. Insert stays a CV target. A new module opens on PLAY, in ONE-SHOT. CV 1, CV 2, and CV 3 default to Speed, Start, and Length. This alpha does not load cables or play mode from an older Sampler patch.

A and B, above the display, select the two buffers. The highlighted tab follows the active buffer, and clicking the other one swaps with the same crossfade as SWAP. On the upper jack row, V/OCT, GATE, and VEL come first, then CV 1, CV 2, and CV 3. VEL is a polyphonic 0 to 10 V velocity input, sampled when the gate goes high. The trim beside VEL sets how much that voltage changes the note's volume. At 0 the velocity is ignored. At 100 percent it scales fully. The default is 100 percent. With VEL unpatched, notes play at full volume. On the audio row, REC stays between SYNC and TRIG.

## Polyphony

Playback follows XFX Wave and XFX F-35.

- XFX Wave sets the channel count from its pitch input, uses one voice when that input is empty, and turns pitch volts into a note with `60 + 12 * volts`.
- XFX F-35 allocates one state block per channel, up to 16, and reads a per-channel CV when that channel exists, otherwise channel 0.
- Sampler playback uses the wider of V/OCT and the GATE jack, at least 1 channel, and at most 16. Each channel is one voice, created when the module is created. Outputs use `setChannels` for the same count. A cable that drops while a release tail is still sounding keeps those channels until the tail ends.
- The right-click item "Sum outputs to mono" adds the voices into one stereo pair. XFX Wave and XFX F-35 do not have this switch. It is here because a sampler patch often wants a single output.
- The recorder is shared. Polyphonic cables on IN I and IN II are summed. They are not one loop per channel.

0 V on V/OCT is MIDI note 60. Playback ratio is `2^((note - ROOT + PITCH) / 12)`. ROOT defaults to C4, which is note 60, so 0 V is unity before the Pitch knob. 1 V is one octave up. With V/OCT unplugged, the voice plays at ROOT. A matching key zone's root and tracking replace ROOT.

## Key zones

Zones are edited from the right-click menu, under "Key zones", and they are stored in the patch. Each zone has a key range, a velocity range, a root note, and a pitch-tracking flag. A voice sounds only when its note and its velocity fall inside a zone. Pitch tracking plays that voice relative to the zone's root. Tracking off holds the root.

Velocity is 0 to 10 V on the VEL jack, one channel per voice, sampled when that voice's gate goes high. The trim beside the jack sets the amount. With the jack unpatched, every note is full volume. A CV input can still be assigned to Velocity. If no velocity source is connected, every voice is treated as 10 V, so a zone's full velocity range matches.

An optional second velocity layer can lower the gain inside a narrower velocity range. It is off unless its low end is at or below its high end.

With no zones, every voice plays the whole loop. That is the default.

## Buffers

Audio is stored in pages of 16384 stereo frames. The page table addresses 120 seconds at the host rate, and it stops at 11,520,000 frames, which is 120 seconds at 96 kHz. The module keeps two buffers, A and B.

A worker thread keeps spare pages ready. The audio thread never allocates. If the spare pool is empty, recording stops and the module reports NO MEMORY. Writing a page that undo still holds copies that page first, so undo stays bit-exact.

SWAP arms a switch to the other buffer. It happens at the next loop start, and the two buffers crossfade with an equal-power curve for the Fade time. Fade is `50` to the power of the knob, from 1 ms to 50 ms.

The screen draws the active buffer and a playhead. It is the loop overview, not a decorative waveform.

## Looper

MODE selects LOOP, GATE, or ONE-SHOT.

LOOP is the previous transport. The GATE jack toggles PLAY on a rising edge, and every voice shares one loop clock. GATE plays while the key is held and loops Start to End if the sample ends first. "Gate stops at end" in the right-click menu turns that sustain loop off, and the release envelope runs instead. ONE-SHOT starts at Start on the rising edge and plays to End. The gate length is ignored. With nothing plugged into GATE, the PLAY cell is a manual key for voice 1 at ROOT.

ATTACK runs from 1 ms to 2 s, and RELEASE runs from 2 ms to 5 s. Both minimums stay on when the knobs are at zero, so a note does not click. ONE-SHOT fades across the last Release of the sample. A retrigger fades the previous tail over 32 samples. VEL is velocity amount, `1 - VEL × (1 - velocity / 10)`. With no velocity cable every voice is 10 V, so VEL does nothing. In GATE and ONE-SHOT the output is the sample only. In LOOP the dry input is added to channel 1.

REC captures into the active buffer. While that buffer is already playing, REC writes the other buffer instead, and the screen shows A READY or B READY until SWAP. A second press, or a REC gate, closes the recording. With Quantize set to Beat or Bar, the start, the overdub, and the end wait for the clock. Bars are counted from the loop start. The REC gate is a Schmitt trigger, low at 0.1 V and high at 2 V. In LOOP the GATE jack is the same kind of trigger and toggles PLAY. In GATE and ONE-SHOT each channel of that jack is a key, high at 1 V.

Overdub mixes the input with the existing audio: new = old × Feedback + input. Feedback is 0 to 100 percent. The rising edge of ODUB pushes an undo point.

Multiply, Divide, and Insert stay in the module. Multiply and Divide are on the Playback menu. Divide is also a CV target. Insert is a CV target. Multiply keeps layering whole cycles onto the end of the loop. Divide keeps the half of the loop that contains the playhead. Insert records a section and splices it in at the playhead when the Insert control is released. Reverse flips the play direction.

Undo and Redo keep 8 levels per buffer. Undo is the UNDO cell. Redo is a right-click on that cell, or a Redo CV. Levels past 8 drop the oldest one.

Record mode selects Overdub, Replace, or Dynamic. Overdub is the ODUB cell above. Replace punches new audio into the current loop without clearing it. Dynamic waits until the input crosses Threshold, writes a 20 ms pre-roll, and stops after 400 ms of silence.

SYNC follows a clock the way XFX Chain does: a rising edge through 1 V, with a period from about 15 ms to 2 seconds. Quantize Off closes a recording immediately. Beat and Bar hold the recording until the next clock, and Bar also waits for the Bars count.

TRIG sends a 10 V pulse, 5 ms long, on each voice. LOOP fires it when the loop wraps. GATE and ONE-SHOT fire it at the end of the sample. Phasor is a CV target: 0 to 10 V places the playhead in the window. Start and Length choose that window. Speed near 1× snaps to 1×. Speed is clamped to ±8×. The Pitch knob is in semitones.

The screen shows the mode, the bank, the root note, the waveform, Start and End, and one playhead per sounding voice.

## Engines

The Engine knob, on the GRAIN tab, selects Tape, Stretch, or Grain. BLUR is the Blur knob, and it is applied after the engine. At 0, BLUR is a straight copy of the engine output.

Tape is a linear read, or cubic from the right-click menu. Stretch is an overlap-add of 1024-sample frames with a hop of 512, so time and pitch can move separately. Grain runs 16 grains per voice. Size runs from 5 ms to 500 ms. The grain positions come from an xorshift generator seeded per voice, not from Rack's random source. BLUR is a 512-point FFT with a Hann window and 50 percent overlap. At 0 it is a straight copy of the engine output.

On this machine, BLUR costs about 0.3 µs per sample for one voice and about 3.1 µs per sample for 16 voices. Grain costs about 0.4 µs and 5.0 µs for the same counts.

## CV, WAV, and sample rate

Each of the three CV inputs can target any knob, any function cell, or Redo, Divide, Phasor, and Velocity. The trim is −100 to +100 percent. A bipolar Speed, Pitch, or Scan control uses its full span. Other continuous knobs move by the raw volts, scaled by the trim. Assignments are stored in the patch.

Load WAV into A, Load WAV into B, Save A as WAV, and Save B as WAV are on the right-click menu. Files are 32-bit float. A mono file is copied to both channels, and extra channels keep the first two. If the file rate differs from the host, the buffer is resampled with an 8-point windowed sinc before the 120 second cap. The same resampler runs when the host sample rate changes, so pitch stays put. Saving the patch writes bufferA.wav and bufferB.wav next to the module, and opening the patch loads them back. One undo level is pushed when a file lands.

## What this build does not do yet

The original single-voice budget of a few microseconds per frame was for one Tape voice. Sixteen voices of the reduced Stretch, Grain, and BLUR engines are in this build and covered by the headless checks. A 2048-point WSOLA, 32 grains on every voice, and a 2048-point BLUR STFT are not. The loop audio is not embedded in the patch. Click-to-set start, MIDI mapping, and a sanitizer job in CI are not in this branch.
