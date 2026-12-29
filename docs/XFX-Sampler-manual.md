# XFX Sampler User Manual

XFX Sampler is a 24 HP sampler in the Blamsoft XFX plugin for VCV Rack 2. This manual describes version 2.0.7 (release). The module slug is Sampler.

A downloadable copy of this manual is [XFX-Sampler-manual.pdf](XFX-Sampler-manual.pdf).

## Overview

![XFX Sampler panel, PLAY tab](images/xfx-sampler/full-panel.png)

XFX Sampler works as a keyboard sampler and as a live looper.

- Keyboard sampler: in the one-shot modes, each GATE channel plays the sample once, pitched by V/OCT. Up to 16 voices play at once.
- Live looper: in the loop modes, the sample cycles, and you can record, overdub, multiply, divide, insert, and crop while it plays.
- Two sample slots: A and B each hold a stereo sample of up to 120 seconds. You can record a new take into one slot while the other plays, and switch with SWAP.
- Three engines: ENGINE selects OFF (tape-style varispeed), RESAMPLE (pitch and time change separately), or GRANULAR (grains).

PLAY, LOOP, and GRAIN are panel tabs on this same module. They show different knobs. They are not separate modes. Switching tabs does not change the play mode, the engine, the buffer, or the recording. Knobs on a hidden tab stay active at their current values.

A new module, and a module after Initialize, opens on the PLAY tab, in One-shot, with slot A active, ENGINE at OFF, and an empty sample.

## Quick Start

![XFX Sampler panel used for loading, playing, and looping](images/xfx-sampler/header.png)

Load or record a sample

1. To load a WAV file, click LOAD on the LCD strip and choose a file, or drag a WAV file onto the module. The file goes into the active slot.
2. To record, patch a sound source to IN I and IN II, then click REC. Click REC again to stop. If a loop is already playing, the new take is recorded into the other slot.

Play it from a keyboard

1. Patch V/OCT and GATE from a keyboard or MIDI-CV module, and patch OUT I and OUT II to a mixer or audio interface.
2. Leave MODE on One-shot. Each gate plays the sample once, and the pitch follows V/OCT. Set ROOT to the note at which the sample should play at its original pitch.
3. For polyphonic playing, use a polyphonic cable on GATE or V/OCT. The voice count follows the widest of V/OCT, GATE, and VEL, up to 16.

Loop it

1. Turn MODE to Loop.
2. Click PLAY, or send a gate to GATE. The sample cycles through the START and LENGTH region. In Loop, a single GATE channel toggles playback on each rising edge.
3. To layer sound on the loop, click ODUB while it plays, then click ODUB again to stop.

Live looping with both slots

1. Set MODE to Loop and leave PLAY off, then click REC to record the first loop into slot A. Click REC again to stop.
2. Click PLAY. Because PLAY is on and slot A has audio, the next REC records into slot B while A keeps playing.
3. Press REC to start that take, and press REC again when it is finished.
4. Press SWAP, or click the B tab, to arm the switch. Slot B crossfades in at the next loop wrap. Click the B tab again while SWAP is lit to switch immediately.

## Panel and Inputs/Outputs

![XFX Sampler panel and jacks](images/xfx-sampler/full-panel.png)

From the top, the panel has the ENGINE switch and the A and B tabs, the PLAY, LOOP, and GRAIN tabs beside the waveform, two rows of knobs, the LCD strip, a row of control inputs, and a row of audio inputs and outputs.

| Port | Type | Description |
| --- | --- | --- |
| V/OCT | Input | Pitch input, 1 V per octave. In V/Oct Mode Pitch, 0 V is MIDI note 60 (C4). A polyphonic cable plays one voice per channel, up to 16. |
| GATE | Input | Gate or trigger. In One-shot, One-shot gated, and Loop gated, and in Loop with a polyphonic cable, each channel is a key and is high at 1 V. In Loop with a mono cable, each rising edge toggles PLAY. |
| VEL | Input | Velocity, 0 to 10 V, one channel per voice. Sampled when the gate goes high. With VEL unpatched, notes play at full volume. |
| VEL trim | Knob | Sets how much velocity changes the note volume, from 0% to 100%. The default is 100%. |
| CV 1, CV 2, CV 3 | Inputs | Assignable modulation inputs, each with a bipolar trim. See CV Inputs. |
| IN I, IN II | Inputs | Left and right audio, used for recording, overdubbing, insert, and LISTEN. One patched input is copied to both channels. A polyphonic cable is summed. |
| LISTEN | Switch | When on, the input passes to the outputs in every play mode, with a 15 ms crossfade. Off by default. |
| SYNC | Input | Clock input. Each rising edge through 1 V is one beat. Patching SYNC turns on tempo-fit for Loop and Loop gated. |
| REC | Input | Record trigger. Each rising edge toggles REC, the same as the LCD cell. |
| EOC | Output | End of cycle. A 10 V pulse, 5 ms long, when a loop wraps or a one-shot note reaches the end of its region. |
| OUT I, OUT II | Outputs | Left and right audio. Polyphonic, one channel per voice, unless Sum outputs to mono is on. |

Hovering a knob or an LCD cell shows its name and value. Hovering a CV input shows the assigned target.

## Waveform Display

![Waveform display with caption, slice highlight, and playhead](images/xfx-sampler/waveform.png)

The waveform shows the sample in the slot that is playing.

- Caption: the top row shows the play mode (ONE-SHOT, ONE-SHOT GATE, LOOP, or LOOP GATE), the engine (OFF, RESAMPLE, or GRANULAR), the current speed, and the active slot with the root note.
- Start and end lines mark START and the end of the played region. LENGTH is a fraction of the sample after START, so the region runs from START through LENGTH times the remainder.
- Each sounding voice has a playhead. The playhead is the sample the engine is reading, as a fraction of the whole buffer, including Start, Length, slices, and direction.
- Interior slice boundaries are drawn on the waveform. The slice that is playing is highlighted. Hovering a boundary shows a resize cursor, and dragging it moves that boundary.
- On the GRAIN tab, and whenever the engine is GRANULAR, a marker shows the grain start position.

Right-click the waveform for Add slice here, Remove nearest slice, and Reset custom slices.

## LCD Strip

![LCD strip: REC, PLAY, ODUB, LOAD, CROP, REV, and SWAP](images/xfx-sampler/lcd-strip.png)

The LCD strip has seven cells: REC, PLAY, ODUB, LOAD, CROP, REV, and SWAP. A cell lights while it is on. Each cell acts when it is pressed.

| Cell | Type | Description |
| --- | --- | --- |
| REC | Toggle | Starts recording, and stops it on the next press. See Recording. |
| PLAY | Toggle | In Loop, starts and stops loop playback. In the other modes, it is a manual key for voice 1 while GATE is unpatched. |
| ODUB | Toggle | Overdubs the input onto the loop you are hearing. FEEDBACK sets how much of the existing loop is kept. |
| LOAD | Button | Opens a WAV file into the active slot. |
| CROP | Button | Trims the active slot. See Editing, Undo, and Persistence. |
| REV | Toggle | Reverses the play direction. |
| SWAP | Button | Arms a switch to the other slot at the next loop wrap. It stays lit while the switch is waiting. Shift-click SWAP clears the slot that is playing. |

## Tabs and Knobs

![PLAY, LOOP, and GRAIN tabs](images/xfx-sampler/tabs.png)

Ranges and defaults are the values shown in the knob tooltip.

### PLAY Tab

![PLAY tab knobs](images/xfx-sampler/play-tab.png)

| Control | Range | Default | Description |
| --- | --- | --- | --- |
| MODE | One-shot, One-shot gated, Loop, Loop gated | One-shot | How notes and gates play the sample. |
| START | 0 to 100% | 0% | Start of the played region. |
| LENGTH | 0 to 100% | 100% | Length of the played region, as a fraction of the sample after START. |
| ROOT | C-1 to G9 | C4 | Note at which the sample plays at its original pitch. |
| PITCH | −24 to +24 semitones | 0 | Pitch offset added to the played note. |
| ATTACK | 1 ms to 2 s | 1 ms | Fade-in of a note. The minimum stays on when the knob is at zero. |
| RELEASE | 2 ms to 5 s | 2 ms | Fade-out of a note. The minimum stays on when the knob is at zero. |
| SPEED | −2x to +2x | 1x | Playback speed. Negative values play backwards. With CV, speed is limited to ±8x. A speed within ±0.02 of 1x plays at 1x. |
| GLIDE | 0 to 1 | 0 | Portamento time for pitch changes. |

In V/Oct Mode Pitch, the played pitch is 2^((note − ROOT + PITCH) / 12). With V/OCT unpatched, every voice is 0 V, so ROOT at C4, PITCH at 0, and SPEED at 1x plays the sample at its original pitch. In OFF, SPEED is varispeed. In RESAMPLE and GRANULAR, SPEED sets time only.

### LOOP Tab

![LOOP tab knobs](images/xfx-sampler/loop-tab.png)

| Control | Range | Default | Description |
| --- | --- | --- | --- |
| INPUT | −60 to +12 dB | 0 dB | Gain on the input before recording, overdubbing, insert, and LISTEN. |
| FEEDBACK | 0 to 100% | 100% | How much of the existing loop is kept when overdubbing or appending. |
| FADE | 1 to 50 ms | 7.07 ms | Crossfade of a swap at a loop wrap. A window shorter than the fade uses half the window. |
| THRESHOLD | −60 to 0 dBFS | −30 dBFS | Level at which Dynamic recording starts and stops. |
| MIX | 0 to 100% | 50% | Level of the loop in the output, in Loop mode only. The other modes play at full level. |
| QUANTIZE | Off, Beat, Bar | Off | Aligns record start and end, and overdub start, to the SYNC clock. |
| BARS | Off (1 bar) to 8 bars | Off (1 bar) | Bar length when QUANTIZE is Bar. Off is treated as 1. |
| REC MODE | New take, Punch-in, Dynamic | New take | How REC records. |
| SLICES | 0 to 63 | 0 | Number of slices in the Start to Length region. 0 plays the whole region. |
| SLICE | 0 to 63 | 0 | Which slice plays, counting from 0. |

### GRAIN Tab

![GRAIN tab knobs](images/xfx-sampler/grain-tab.png)

The GRAIN knobs shape the GRANULAR engine. BLUR is applied after every engine.

| Control | Range | Default | Description |
| --- | --- | --- | --- |
| DENSITY | Depends on SIZE | Middle | How often a new grain starts. The rate also follows the grain size. |
| POSITION | 0 to 100% | 0% | Where in the buffer a new grain begins, before spray. |
| SPRAY | 0 to 50% | 5% | Random start offset on either side of POSITION. |
| SCAN | −2x to +2x | 1x | How fast the grain playhead moves. Negative plays backwards. A value within ±0.02 plays at 1x. |
| SIZE | 5 to 500 ms | 50 ms | Length of one grain. |
| SHAPE | 0 to 100% | 0% | 0% is a Hann window. 100% is a rectangle. |
| DETUNE | 0 to 85 cents | 0 cents | Peak random pitch of a grain. |
| SPREAD | 0 to 100% | 50% | 0% keeps grains centered. 100% pans each grain at random. |
| BLUR | 0 to 100% | 0% | Mix of the dry engine and a 512-point spectral smear. |

### ENGINE Switch

![ENGINE switch](images/xfx-sampler/engine.png)

ENGINE selects OFF, RESAMPLE, or GRANULAR. Click or drag it, or right-click it to choose from a list. The waveform caption shows the selected engine.

## Play Modes

![MODE knob on the PLAY tab](images/xfx-sampler/play-tab.png)

- One-shot: each rising gate plays the region, or the selected slice, once. Gate low does not stop it. The note fades out over the RELEASE time at the end.
- One-shot gated: like One-shot, but a falling gate starts RELEASE.
- Loop: the region cycles until playback stops. With a mono GATE cable, each rising edge toggles PLAY, and gate low does not stop the loop. A mono gate that is already high when the module switches to Loop starts playback. With a polyphonic GATE cable, each channel plays its own voice and releases when its gate goes low.
- Loop gated: each voice cycles while its gate is high and starts RELEASE when its gate goes low. If the region ends while the gate is still high, it loops back to the start, unless Gate stops at end is on.

When GATE is unpatched, PLAY is the key: in Loop it starts and stops the loop, and in the other modes it plays voice 1 at ROOT while it is on.

A retrigger while a note is still sounding parks the previous tail in a spare voice and fades the new note in, so the restart does not click. A one-shot that reaches the end of the region fades across the last Release of the sample.

## Direction

![REV on the LCD strip](images/xfx-sampler/lcd-strip.png)

Direction is on the right-click Playback menu. The active choice shows a checkmark.

- Direction forward plays from the start of the region toward the end.
- Direction reverse plays from the end toward the start.
- Direction ping-pong reverses at each end. Leaving ping-pong forgets the reverse leg, and the next ping-pong starts forward.

REV flips the current direction. Reverse and Direction reverse together play forward again. A negative SPEED also plays backwards. Reverse playback wraps from the start of the region back to the end, and that wrap fires EOC and can complete an armed SWAP.

## Dual Slots (A and B), Double-Buffering, and SWAP

![A and B slot tabs](images/xfx-sampler/slots.png)

Only one slot plays at a time. The active tab is highlighted, and the waveform caption shows A or B.

- Recording while a loop plays: background recording into the other slot happens when the active slot already has audio and either PLAY is on or polyphonic GATE voices are sounding in Loop mode, unless Background recording is set to Same slot. The default waits for a manual SWAP. Opposite slot (auto-swap on stop) arms SWAP when recording stops.
- Switching: press SWAP, or click the other slot tab, to arm the switch. At the next wrap, the slots crossfade with an equal-power curve set by FADE, and the new slot starts from its beginning. Reverse playback wraps at the start of the region, and that wrap also completes the swap.
- Immediate switch: while SWAP is lit, click the tab of the slot you want. The slots switch with a 15 ms crossfade, and SWAP turns off.
- Cancel: while SWAP is lit, click the tab of the slot that is already playing.
- When playback is stopped, or the active slot is empty, an armed swap happens right away.

Swaps are added to Rack’s undo history.

## Recording

![REC and the audio inputs](images/xfx-sampler/audio-io.png)

REC starts and stops recording from the LCD cell or the REC input. Each rising edge on REC toggles recording. It does not record only while the trigger is high.

- Active slot empty, or no voices sounding and playback stopped: REC records into the active slot.
- Loop playing: with the default background mode, REC records into the other slot while the active slot keeps playing. The screen shows A READY or B READY until SWAP.
- Polyphonic Loop with PLAY off: when polyphonic GATE voices are sounding and the active slot already has audio, REC records into the other slot by default, even though PLAY is off. The sounding loop in the active slot stays intact. If Background recording is set to Same slot, REC records into the active slot.
- New take clears the target slot and records from the start.
- Punch-in writes into the loop you are hearing at the current position, with a short fade, and keeps the slot length.
- Dynamic waits until the input rises above THRESHOLD, writes a 20 ms pre-roll, and stops after the Dynamic silence release. That release is 50, 100, 200, or 400 ms. The default is 400 ms.

Recording stops at the 120-second limit. If QUANTIZE is Beat or Bar and SYNC has a clock, the start and end wait for the next beat or bar. After record chooses Stop (default), Play, or Overdub when a recording finishes.

### Overdub

![ODUB on the LCD strip and FEEDBACK on the LOOP tab](images/xfx-sampler/lcd-strip.png)

ODUB mixes the input into the loop you are hearing: new audio = old audio × FEEDBACK + input. At 100%, the old loop is kept and the input is added. At 0%, the input replaces the loop. Overdub writes the active slot. If QUANTIZE is on, overdub starts at the next beat or bar.

ODUB arms at the next loop boundary and fades in. Turning ODUB off fades the overdub out and leaves the playhead where it is.

In Dynamic record mode, overdub writes only while the input is above the threshold. Turning ODUB off during that silence still finishes the fade, so REC and ODUB go dark. A later input does not restart playback and does not write audio after overdub is off.

### Multiply, Append, Divide, and Insert

![Waveform of the sample](images/xfx-sampler/waveform.png)

- Multiply repeats the current buffer in place at 2x, 3x, or 4x, up to the 120-second limit, with a short crossfade at each join. The chosen factor is stored in the patch. A CV target of Multiply uses that stored factor. Divide 1/2X, Divide 1/3X, Divide 1/4X, Multiply 2X, Multiply 3X, and Multiply 4X are fixed-factor targets and do not depend on the stored factor.
- Append stays on until you choose it again. Each pass appends another copy of the loop, mixed with the input according to FEEDBACK, until the 120-second limit. Audio already added stays when Append is turned off.
- Divide keeps 1/2, 1/3, or 1/4 of the active slot. The kept part is the slice of the buffer that contains the playhead. The chosen divisor is stored in the patch. A CV target of Divide uses that stored divisor.
- Insert has no panel cell. A rising edge on a CV input assigned to Insert toggles it. While Insert is on, the input is recorded. Turning Insert off splices that recording in at the playhead where Insert started. Later positions move forward by the inserted length, and the playhead does not jump back to the start.

## SYNC and Tempo-Fit

![SYNC input](images/xfx-sampler/audio-io.png)

Patch a clock to SYNC. Every rising edge through 1 V is one beat. Periods from about 15 ms to 2 seconds are used, and the tempo is the average of the last four beats.

Patching SYNC turns on tempo-fit. With SYNC patched, Loop and Loop gated, including PLAY, play so the Start-to-End region lasts the chosen number of beats, and the loop keeps that beat length when the tempo changes. One-shot and One-shot gated are not tempo-fitted.

Fit length is Off, Auto, or 1, 2, 4, 8, 16, 32, or 64 beats. The default is Off. The count applies to the played region, including a slice when Slices is above one. Auto chooses the power of two nearest that region’s length at the current tempo, and a tie keeps the longer count.

Fit mode:

- Varispeed (default): in OFF and GRANULAR, the playback rate changes, so pitch follows tempo. In RESAMPLE, the fit changes timing only.
- Keep pitch: musical pitch is kept, and OFF and GRANULAR play through the RESAMPLE reader so the region lasts the chosen number of beats.

The fitted rate is limited to 1/64x and 8x. A tempo change is smoothed over about 20 ms.

## Engines

![ENGINE switch and the engine name on the waveform caption](images/xfx-sampler/header.png)

- OFF: tape-style varispeed. SPEED, PITCH, and V/OCT change pitch and time together. The read is linear, or cubic when Interpolation is Cubic.
- RESAMPLE: pitch and time are separate. PITCH, a CV on PITCH, and V/OCT change pitch only. SPEED and tempo-fit change the loop period, the one-shot length, the playhead, and EOC. RESAMPLE uses an overlap-add reader. A loop shorter than the stretch grain uses a grain fitted to that loop, so a length sweep stays continuous.
- GRANULAR: up to 16 overlapping grains per voice, shaped by the GRAIN knobs.

BLUR is applied after the engine in all three settings. Interpolation applies to the OFF reader.

## Polyphony

![V/OCT, GATE, and VEL inputs](images/xfx-sampler/control-inputs.png)

The voice count is the widest of V/OCT, GATE, and VEL, at least 1 and at most 16. Each input channel is one voice. A release tail that is still sounding when the next note arrives is parked in a spare internal voice. Those spare voices are not extra output channels.

Audio outputs use the input channel count. A release tail stays on the input channel that started the note. A cable that drops while a tail is still sounding keeps those audio channels until the tail ends. Sum outputs to mono adds the voices into one stereo pair.

A cable with fewer channels than the voice count uses its channel 0 for the missing channels.

The recorder is shared. Polyphonic cables on IN I and IN II are summed into one stereo take.

If every voice plays the same thing, check that the GATE or V/OCT cable is polyphonic, and check the play mode.

## V/Oct Mode

![V/OCT input and the ROOT knob](images/xfx-sampler/control-inputs.png)

V/Oct Mode is on the right-click menu. The default is Pitch.

Pitch is ordinary keyboard tracking. V/OCT transposes the sample from ROOT, and PITCH adds semitones.

Slice plays one slice per semitone while V/OCT is connected. V/OCT chooses the slice and does not change pitch. PITCH still transposes. Slice 1 is at the chosen root:

- Slice Root: C4 (0V), the default
- Slice Root: C3 (−1V)
- Slice Root: C2 (−2V / MIDI 36)
- Slice Root: C1 (−3V / MIDI 24)

A note below the root, or at or above the slice count, does not start a voice. With V/OCT unplugged, Slice mode uses the SLICE knob.

Each voice latches its own slice when its gate rises. A chord can play several slices at once. The display highlights the most recently latched slice, and each playhead follows the slice that voice is reading. Slice mode uses Equal slices, Transient slices, and slices that were dragged or edited on the waveform.

## Slices

![Waveform with slice boundaries and the selected slice highlighted](images/xfx-sampler/waveform.png)

SLICES divides the Start to Length region into 1 to 63 slices. 0 plays the whole region. SLICE selects the slice, counting from 0. A CV assigned to Play - Slice stays on 0 to 10 V.

Slice mode is on the right-click menu, not inside Playback. Transient is the default. Transient places boundaries on the strongest hits, and raising SLICES adds the next strongest hit. A steady tone with no hits falls back to equal slices. Equal divides the region evenly.

Dragging a boundary turns the current boundaries into custom slices. A dragged boundary stays at least 8 frames from its neighbors. The region start and end are not slice markers. Adding or removing a slice updates SLICES and keeps the other custom boundaries. Changing SLICES clears custom slices and rebuilds Equal or Transient boundaries. Reset custom slices restores the automatic boundaries for the current count and slice mode.

## CV Inputs

![CV 1, CV 2, and CV 3 inputs and trims](images/xfx-sampler/control-inputs.png)

CV 1, CV 2, and CV 3 each have one target, chosen in the right-click menu. The defaults are Play - Speed, Play - Start, and Play - Length.

Each target menu lists Unassigned, Velocity, Phasor, Divide, Multiply, the fixed Divide and Multiply factors, and the panel parameters before the CV trims. Those parameters include the Loop, Play, and Grain knobs, Record, Play, Overdub, Append, Insert, Reverse, Swap, Engine, Slices, Slice, and Direction.

Each trim runs from −100% to +100% and defaults to 0%. A negative trim inverts the CV. A knob target has no effect until its trim is turned up. A polyphonic CV cable is summed for a knob target.

- Knobs: the CV is added to the knob and limited to the parameter range.
- Velocity: 0 to 10 V, one channel per voice, if VEL is unpatched.
- Phasor: 0 to 10 V places the playhead in the region, one channel per voice.
- Record, Play, Overdub, Insert, and Reverse toggle on each rising edge through 1 V. Swap arms a swap.
- Multiply multiplies by the stored factor. Divide divides by the stored divisor.
- Divide 1/2X, Divide 1/3X, and Divide 1/4X divide by that fixed factor on each rising edge.
- Multiply 2X, Multiply 3X, and Multiply 4X multiply by that fixed factor on each rising edge.

Phasor, Velocity, Divide, Multiply, and the fixed factors read the cable directly, so the trim does not scale them. Assignments and the stored Multiply and Divide factors are saved in the patch.

## Key Zones

![V/OCT, GATE, and VEL inputs](images/xfx-sampler/control-inputs.png)

Key zones are edited under Key zones and stored in the patch. With no zones, every voice plays the current region or slice. That is the default.

- Add zone adds a zone, up to 16. A new zone covers keys 0 to 127 and velocities 0 to 10 V, with root C4 and pitch tracking on.
- Clear zones removes all zones.
- Each zone has Key low, Key high, Root, Velocity low, Velocity high, and pitch tracking.

A voice sounds only when its note and velocity fall inside a zone. The first matching zone is used. Pitch tracking plays relative to the zone root. Tracking off holds the zone root.

Velocity comes from VEL, or from a CV input assigned to Velocity when VEL is unpatched. With no velocity source, every voice is treated as 10 V. An optional second velocity layer can lower the gain inside a narrower velocity range. It is off unless its low end is at or below its high end.

## End of Cycle

![EOC output](images/xfx-sampler/audio-io.png)

EOC sends a 10 V pulse, 5 ms long.

In Loop, EOC fires when the played region wraps, including a reverse wrap from the start back to the end. If Slices is above one, that wrap is the end of the slice being played. This holds for Equal, Transient, custom, and dragged slices, and for V/Oct Slice mode.

In One-shot, One-shot gated, and Loop gated, EOC fires when a voice reaches the end of its region or slice. The EOC channel count matches the input channel count. A release tail parked in a spare voice still fires EOC on the input channel that started that note. Two endings from the same input channel combine on that channel.

When outputs are summed to mono, EOC is one channel.

## Editing, Undo, and Persistence

![LOAD and CROP on the LCD strip](images/xfx-sampler/lcd-strip.png)

- CROP: if START or LENGTH is away from its default, CROP keeps the region between the start and end lines and resets START and LENGTH. Otherwise CROP removes leading and trailing silence below the crop threshold and keeps a 5 ms fade. The default threshold is −60 dBFS. The menu offers −72, −60, −48, −36, and −24 dBFS. The cell flashes when pressed.
- Undo and Redo in Rack’s Edit menu restore a recording or overdub, a file load, a crop, a swap, insert, multiply, divide, clear, or Initialize. Undoing a crop also restores START and LENGTH. Opening a patch does not add an undo step. A module keeps up to 256 MB of undo audio. When a newer edit would pass that, the oldest steps lose their audio and are renamed “(not undoable)”.
- The patch stores both slots as 16-bit stereo audio, the active slot, Reverse, Fit length, Fit mode, key zones, CV assignments, and the Multiply and Divide factors. REC, PLAY, ODUB, SWAP, Multiply, and Insert load off.
- Load WAV into A, Load WAV into B, Save A as WAV, and Save B as WAV are in the right-click menu. Saved files are 32-bit float stereo at Rack’s engine sample rate.

## WAV and Sample Rate

![LOAD on the LCD strip](images/xfx-sampler/lcd-strip.png)

LOAD, drag and drop, and the right-click load items accept PCM integer WAV, 32-bit float WAV, and Broadcast Wave files. A mono file is copied to both channels, and extra channels keep the first two. If the file rate differs from the host, the buffer is resampled with an 8-point windowed sinc before the 120-second cap. The same resampler runs when the host sample rate changes, so pitch stays put.

Loading and saving WAV files use ±10 V = 0 dBFS, matching Rack’s audio interface and VCV Recorder. A full-scale value of ±1.0 in a WAV file corresponds to ±10 V.

Patches saved with earlier versions load with their original levels. If an earlier version stored the patch audio at ±5 V full scale, XFX Sampler converts it automatically, so the audio plays at the same volume as before.

To save a slot, right-click the module and choose Save A as WAV or Save B as WAV. On Windows, XFX Sampler automatically appends `.wav` to the filename unless the filename already ends in `.wav` (in any case, such as `.wav`, `.WAV`, or `.Wav`).

## Right-Click Context Menu

![XFX Sampler panel](images/xfx-sampler/header.png)

Besides the standard Rack options, the module menu contains:

- Sum outputs to mono
- Key zones
- CV 1 target, CV 2 target, and CV 3 target, including the fixed Divide and Multiply factors
- Playback: Append, Multiply (2x, 3x, 4x), After record (Stop, Play, Overdub), Divide (1/2, 1/3, 1/4), Direction forward, Direction reverse, Direction ping-pong
- Slice mode: Equal or Transient
- V/Oct Mode: Pitch or Slice, and the slice root
- Fit length and Fit mode
- Gate stops at end
- Crop threshold
- Clear current slot, also Shift-click SWAP
- Clear all buffers (A & B)
- Background recording
- Dynamic silence release
- Interpolation: Linear or Cubic
- Load WAV into A, Load WAV into B, Save A as WAV, Save B as WAV

Initialize clears both slots, returns to the PLAY tab and One-shot, selects slot A, sets ENGINE to OFF, restores the CV assignments to Speed, Start, and Length, clears key zones, and resets the Multiply and Divide factors to 2x and 1/2.

## Signal Flow and Technical Specifications

![Audio inputs and outputs](images/xfx-sampler/audio-io.png)

| Specification | Value |
| --- | --- |
| Width | 24 HP |
| Sample slots | 2 (A and B), stereo |
| Maximum sample length | 120 seconds per slot |
| Polyphony | Up to 16 voices |
| Grains | Up to 16 per voice in GRANULAR |
| Key zones | Up to 16 |
| Audio level | ±10 V is full scale (0 dBFS). Outputs are limited to ±11 V. |
| Sample rate | The module runs at Rack’s engine sample rate. |
| WAV files | Load PCM, float, and Broadcast Wave. Save 32-bit float stereo. Loading and saving use ±10 V as full scale (0 dBFS). |
| Undo memory | Up to 256 MB per module |

The input passes through INPUT gain before recording, overdubbing, insert, and LISTEN. The engine reads the active slot, then BLUR, then the note envelope, velocity, and MIX. The listened input is added to the first output channel, or to the summed pair when Sum outputs to mono is on.

Audio is stored in pages of 16384 stereo frames. The page table addresses 120 seconds at the host rate, and it stops at 11,520,000 frames, which is 120 seconds at 96 kHz. A worker thread keeps spare pages ready. If the spare pool is empty, recording stops and the module reports NO MEMORY.

## Tips

![REC, PLAY, ODUB, LOAD, CROP, REV, and SWAP on the LCD strip](images/xfx-sampler/lcd-strip.png)

- Record a new take into the other slot while a loop plays, then use SWAP to bring it in at the next loop wrap.
- For sound-on-sound overdubbing, keep FEEDBACK at 100%. Lower FEEDBACK to let earlier layers fade on each pass.
- Set ROOT to the note of the recorded sample so V/OCT plays it in tune.
- Use RESAMPLE to change pitch without changing the length of a loop, or to change the length with SPEED without changing the pitch.
- Patch a clock to SYNC and set Fit length so loops stay in time with the rest of the patch.
- Use a CV input assigned to Phasor to scrub through the sample, or one assigned to Swap to switch slots from a trigger.
- Assign a CV input to Multiply 2X, or to Divide 1/2X, when the trigger should always use that factor.
- Turn up a CV trim before expecting modulation. With the default 0% trim, CV on a knob is silent.
- Drag a slice boundary on the waveform, or right-click the waveform to add or remove a slice.

Source code: XFX Sampler is open source under the MIT license. View it on GitHub.
