# XFX Sampler, XFX Looper, and XFX Granular

This manual describes version 2.0.7. The former all-in-one sampler is three 24 HP modules in the Blamsoft XFX plugin for VCV Rack 2:

- XFX Sampler, slug `Sampler`
- XFX Looper, slug `Looper`
- XFX Granular, slug `Granular`

They share one recorder, two stereo buffers A and B, and the same WAV load and save path. Each panel is 360 by 380 pixels. Transport and mode controls sit in an LCD strip. There are no panel tabs and no pill buttons.

A downloadable copy of this manual is [XFX-Sampler-manual.pdf](XFX-Sampler-manual.pdf).

## Overview

![XFX Sampler panel](images/xfx-sampler/full-panel.png)

![XFX Looper panel](images/xfx-looper/full-panel.png)

![XFX Granular panel](images/xfx-granular/full-panel.png)

- XFX Sampler is a keyboard sampler. One-shot and Gated notes play one voice per GATE and V/OCT channel, up to 16. Loop cycles the Start to Length region, or the selected slice.
- XFX Looper records, overdubs, multiplies, divides, and swaps two loop slots. SPEED, FEEDBACK, and clock sync stay on the panel.
- XFX Granular plays a polyphonic grain cloud from POSITION, SCAN, SIZE, DENSITY, and SPRAY. FREEZE holds the cloud.

A new Sampler opens in One-shot, with slot A active and an empty sample. A new Looper opens in Loop. A new Granular opens in Loop, with the Hann window.

## Quick Start

![XFX Sampler header](images/xfx-sampler/header.png)

Load or record a sample

1. On Sampler or Granular, click LOAD on the LCD strip and choose a WAV. The file goes into the slot that is playing. The right-click menu can load WAV into A or B on every module.
2. To record, patch a sound source to IN L and IN R, then click REC. Click REC again to stop. On Looper, REC/DUB records a new take, then overdubs once the loop is playing.

Play Sampler from a keyboard

1. Patch V/OCT and GATE from a keyboard or MIDI-CV module, and patch OUT L and OUT R to a mixer or audio interface.
2. Leave the play-mode cell on ONE-SHOT. Each gate plays the sample once, and the pitch follows V/OCT. 0 V is the original pitch.
3. For polyphonic playing, use a polyphonic cable on GATE or V/OCT. The voice count follows the wider of those two inputs, up to 16.

Loop Sampler

1. Click the play-mode cell until it shows LOOP.
2. Click PLAY, or send a gate to GATE. The sample cycles through START and LENGTH. In Loop, a single GATE channel toggles playback on each rising edge.
3. SLICES divides that region. SLICE chooses which slice plays.

Live loop on Looper

1. Leave PLAY off, then click REC/DUB to record the first loop into slot A. Click REC/DUB again to stop. The finished take starts playing.
2. With PLAY on and slot A holding audio, the next REC/DUB records into slot B while A keeps playing.
3. Press A/B SWAP to arm the switch. Slot B crossfades in at the next loop wrap.

Play Granular

1. Load or record a sample, then patch V/OCT and GATE. Patch OUT L and OUT R.
2. Click PLAY, or send a gate. POSITION sets where a new grain begins. SIZE and DENSITY set the grain length and how often a new grain starts.
3. FREEZE holds the cloud. The window cell cycles HANN, GAUSS, TRI, and RECT.

## Shared buffers

Audio is stored in pages of 16384 stereo frames. The page table addresses 120 seconds at the host rate, and it stops at 11,520,000 frames, which is 120 seconds at 96 kHz.

A worker thread keeps spare pages ready. The audio thread never allocates. If the spare pool is empty, recording stops and the module reports NO MEMORY.

SLOT A on Sampler and Granular selects the buffer that is playing. On Looper, A/B SWAP arms a switch to the other slot. Load WAV into A, Load WAV into B, Save A as WAV, and Save B as WAV are on the right-click menu. Saved files are 32-bit float stereo at Rack's engine sample rate. A mono file is copied to both channels, and extra channels keep the first two. Metadata before the format chunk is skipped, so a Broadcast WAV from Pro Tools opens. If the file rate differs from the host, the buffer is resampled with an 8-point windowed sinc before the 120-second cap. The same resampler runs when the host sample rate changes, so pitch stays put.

The patch stores each buffer in the module JSON, so deleting the module and undoing that delete restores the audio. Opening a patch does not add another undo step.

Rack's Edit > Undo and Redo restore a user edit: the end of a recording or overdub, a file load, a crop, a swap, multiply, divide, insert, a clear, or Initialize. A module keeps up to 256 MB of undo audio. When a newer edit would pass that, the oldest steps lose their audio and are renamed "(not undoable)".

One patched audio input is copied to both channels. Polyphonic cables on IN L and IN R are summed into one stereo take. Audio is +/-10 V full scale. Outputs are limited to +/-11 V. A save name without an extension gains `.wav`.

## XFX Sampler

![XFX Sampler panel and jacks](images/xfx-sampler/full-panel.png)

From the top, the panel has the waveform, two rows of knobs, the LCD strip, a row of control inputs, and a row of audio inputs and outputs.

![XFX Sampler knobs](images/xfx-sampler/knobs.png)

The knobs are PITCH, START, LENGTH, and LEVEL, then SLICES, SLICE, ATTACK, and RELEASE.

| Control | Range | Default | Description |
| --- | --- | --- | --- |
| PITCH | -24 to +24 semitones | 0 | Pitch offset added to the played note. |
| START | 0 to 100% | 0% | Start of the played region. |
| LENGTH | 0 to 100% | 100% | Length of the played region, as a fraction of the sample after START. |
| LEVEL | 0 to 100% | 100% | Level of the sample in the output. |
| SLICES | 0 to 63 | 8 | Number of slices in the Start to Length region. 0 plays the whole region. |
| SLICE | 0 to 63 | 0 | Which slice plays, counting from 0. |
| ATTACK | 1 ms to 2 s | 1 ms | Fade-in of a note. The minimum stays on when the knob is at zero. |
| RELEASE | 2 ms to 5 s | 2 ms | Fade-out of a note. The minimum stays on when the knob is at zero. |

![XFX Sampler LCD strip](images/xfx-sampler/lcd-strip.png)

The LCD strip is PLAY, REC, REV, the play-mode cell, SLOT A, LOAD, and CLEAR. The play-mode cell cycles ONE-SHOT, GATED, and LOOP. A cell lights while it is on.

| Cell | Type | Description |
| --- | --- | --- |
| PLAY | Toggle | In Loop, starts and stops loop playback. In the other modes, it is a manual key for voice 1 while GATE is unpatched. |
| REC | Toggle | Starts recording, and stops it on the next press. |
| REV | Toggle | Reverses the play direction. |
| ONE-SHOT | Cycle | Cycles One-shot, Gated, and Loop. |
| SLOT A | Button | Selects the other slot. The label shows SLOT A or SLOT B. |
| LOAD | Button | Opens a WAV file into the slot that is playing. |
| CLEAR | Button | Clears the slot that is playing. |

![XFX Sampler control inputs](images/xfx-sampler/control-inputs.png)

![XFX Sampler audio inputs and outputs](images/xfx-sampler/audio-io.png)

| Port | Type | Description |
| --- | --- | --- |
| V/OCT | Input | Pitch input, 1 V per octave. In V/Oct Mode Pitch, 0 V is MIDI note 60 (C4). A polyphonic cable plays one voice per channel, up to 16. |
| GATE | Input | Gate or trigger. In One-shot and Gated, and in Loop with a polyphonic cable, each channel is a key and is high at 1 V. In Loop with a mono cable, each rising edge toggles PLAY. |
| START | Input | Moves the start of the region. 10 V covers the full START range. |
| LEN | Input | Moves LENGTH. 10 V covers the full LENGTH range. |
| SLICE | Input | Selects the slice. The jack stays on 0 to 10 V. The slice count only subdivides that range. |
| REV | Input | Each rising edge flips reverse, the same as the LCD cell. |
| REC | Input | Each rising edge toggles REC, the same as the LCD cell. |
| CLEAR | Input | Each rising edge clears the slot that is playing. |
| IN L, IN R | Inputs | Left and right audio, used for recording. |
| OUT L, OUT R | Outputs | Left and right audio. Polyphonic, one channel per voice, unless Sum outputs to mono is on. |
| EOC | Output | End of cycle. A 10 V pulse, 5 ms long. |

Hovering a knob or an LCD cell shows its name and value.

### Waveform

![XFX Sampler waveform with slice boundaries](images/xfx-sampler/waveform.png)

The waveform shows the sample in the slot that is playing. Start and end lines mark START and the end of the played region. Each sounding voice has a playhead. Interior slice boundaries are drawn, and the slice that is playing is highlighted. Hovering a boundary shows a resize cursor, and dragging it moves that boundary.

Right-click the waveform for Add slice here, Remove nearest slice, and Reset custom slices.

### Play modes

![Play-mode cell on the XFX Sampler LCD strip](images/xfx-sampler/lcd-strip.png)

- One-shot: each rising gate plays the region, or the selected slice, once. Gate low does not stop it. The note fades out over the RELEASE time at the end.
- Gated: like One-shot, but a falling gate starts RELEASE. ATTACK and RELEASE shape that rise and fall.
- Loop: the region cycles until playback stops. With a mono GATE cable, each rising edge toggles PLAY, and gate low does not stop the loop. A mono gate that is already high when the module switches to Loop starts playback. With a polyphonic GATE cable, each channel plays its own voice and releases when its gate goes low.

When GATE is unpatched, PLAY is the key: in Loop it starts and stops the loop, and in the other modes it plays voice 1 while it is on.

A retrigger while a note is still sounding parks the previous tail in a spare voice. A gated retrigger keeps the level already sounding, so the restart does not snap to silence.

Sampler playback is varispeed. PITCH and V/OCT change pitch and time together.

### Direction

![REV on the XFX Sampler LCD strip](images/xfx-sampler/lcd-strip.png)

Direction is on the right-click menu. The active choice shows a checkmark.

- Forward plays from the start of the region toward the end.
- Reverse plays from the end toward the start.
- Ping-pong reverses at each end of the region. Leaving ping-pong forgets the reverse leg, and the next ping-pong starts forward.

REV on the LCD strip flips the current direction. Reverse and Direction reverse together play forward again. Reverse playback wraps at the start of the window, and that wrap fires EOC.

### Polyphony

![V/OCT and GATE on XFX Sampler](images/xfx-sampler/control-inputs.png)

Sampler playback uses the wider of V/OCT and GATE, at least 1 channel, and at most 16. Each input channel is one voice. A release tail that is still sounding when the next note arrives is parked in a spare internal voice. Those spare voices are not extra output channels.

One-shot outputs stay at the input channel count. A parked release tail is summed onto the channel that started the note. The right-click item "Sum outputs to mono" adds the voices into one stereo pair.

A cable with fewer channels than the voice count uses its channel 0 for the missing channels.

In V/Oct Mode Pitch, 0 V on V/OCT is MIDI note 60. Playback ratio is `2^(note / 12)` from that root, plus PITCH. With V/OCT unplugged, every voice is 0 V, so the buffer plays at the pitch it was recorded.

### V/Oct Mode

![V/OCT input on XFX Sampler](images/xfx-sampler/control-inputs.png)

V/Oct Mode is on the right-click menu. The default is Pitch. The active choice shows a checkmark.

Pitch is ordinary keyboard tracking. V/OCT transposes the sample, and PITCH adds semitones on top.

Slice plays slices from the keyboard. While V/OCT is connected, V/OCT chooses the slice and does not change pitch. PITCH still transposes. Each semitone is the next slice. The root note is slice 1:

- Slice Root: C4 (0V), the default
- Slice Root: C3 (-1V)
- Slice Root: C2 (-2V / MIDI 36)
- Slice Root: C1 (-3V / MIDI 24)

A note below the root, or at or above the slice count, does not start a voice. With V/OCT unplugged, Slice mode falls back to the SLICE knob.

Each polyphonic voice latches its own slice when its gate rises. A chord can play several slices at once. The display highlights the most recently latched slice, and each playhead follows the slice that voice is reading.

Slice mode uses the current slice boundaries, including Equal slices, Transient slices, and slices that were dragged or edited on the waveform.

### Slices

![Waveform with slice boundaries and the selected slice highlighted](images/xfx-sampler/waveform.png)

SLICES sets how many slices divide the Start to Length region. SLICE selects which slice plays. The SLICE jack stays on 0 to 10 V. The slice count only subdivides that range.

Slice mode is on the right-click menu. Transient is the default. Transient places boundaries on the strongest hits inside the region, and raising SLICES adds the next strongest hit. A steady tone with no hits falls back to equal slices. Equal divides the region evenly.

The waveform draws the interior slice boundaries and highlights the slice that is playing. Dragging a boundary moves it and turns the current boundaries into custom slices. A dragged boundary stays at least 8 frames from its neighbors. The region start and end are not slice markers.

Adding or removing a slice updates SLICES to the new count and keeps the other custom boundaries. Changing SLICES clears custom slices and rebuilds Equal or Transient boundaries for the new count. Reset custom slices restores the automatic boundaries for the current count and slice mode.

### Recording

![REC and the audio inputs on XFX Sampler](images/xfx-sampler/audio-io.png)

REC captures into the active buffer. If a loop is already playing, the new take is recorded into the other slot. LOAD opens a WAV into the slot that is playing. CLEAR clears that slot.

Crop silence is on the right-click menu. If START or LENGTH is away from its default, Crop keeps the region between the start and end lines and resets START and LENGTH. Otherwise Crop removes leading and trailing silence below -60 dBFS and keeps a 5 ms fade.

### End of cycle

![EOC output on XFX Sampler](images/xfx-sampler/audio-io.png)

EOC sends a 10 V pulse, 5 ms long.

In Loop, EOC fires when the played region wraps. Reverse playback wraps at the start of the window, and EOC fires there. If slices are in use, that wrap is the end of the slice being played, not the end of the whole buffer. This holds for Equal slices, Transient slices, custom or dragged slices, and V/Oct Slice mode. A queued slot swap follows the same wrap.

In One-shot and Gated, EOC fires when a voice reaches the end of its region or slice. The EOC channel count matches the input channel count: 1 for a mono V/OCT and GATE, and N for an N-channel polyphonic input. A release tail parked in a spare voice still fires EOC on the input channel that started that note. Two endings from the same input channel combine on that channel. EOC does not jump to a spare voice channel because a release tail used that slot.

When outputs are summed to mono, EOC is one channel.

### Right-click menu

Besides the standard Rack options, Sampler contains:

- Crop silence
- Slice mode: Equal or Transient
- V/Oct Mode: Pitch or Slice, and the slice root
- Sum outputs to mono
- Direction: Forward, Reverse, or Ping-pong
- Load WAV into A, Load WAV into B, Save A as WAV, Save B as WAV

## XFX Looper

![XFX Looper panel and jacks](images/xfx-looper/full-panel.png)

![XFX Looper knobs](images/xfx-looper/knobs.png)

The knobs are SPEED, FEEDBACK, START, and LENGTH, then XFADE, MIX, LEVEL A, and LEVEL B.

| Control | Range | Default | Description |
| --- | --- | --- | --- |
| SPEED | -2x to +2x | 1x | Playback speed. Negative values play backwards. With SPEED CV, the rate is limited to +/-8x. A speed within +/-0.02 of 1x plays at 1x. |
| FEEDBACK | 0 to 100% | 100% | How much of the existing loop is kept when overdubbing. |
| START | 0 to 100% | 0% | Start of the played region. |
| LENGTH | 0 to 100% | 100% | Length of the played region, as a fraction of the sample after START. |
| XFADE | 1 to 50 ms | 7.07 ms | Crossfade of a wrap and of a slot swap. A shrinking loop keeps that crossfade. A window shorter than the fade uses half the window. A length of zero stays on a two-sample window at Start. |
| MIX | 0 to 100% | 100% | Level of the loop in the output. |
| LEVEL A | 0 to 100% | 100% | Level of slot A. |
| LEVEL B | 0 to 100% | 100% | Level of slot B. |

![XFX Looper LCD strip](images/xfx-looper/lcd-strip.png)

The LCD strip is PLAY, REC/DUB, A/B SWAP, REV, 2X, /2, UNDO, CLEAR, and SYNC.

| Cell | Type | Description |
| --- | --- | --- |
| PLAY | Toggle | Starts and stops loop playback. |
| REC/DUB | Button | Records a new take, then overdubs the loop that is playing. |
| A/B SWAP | Toggle | Arms a switch to the other slot when the sounding loop wraps. Pressing it again cancels the wait. |
| REV | Toggle | Reverses the play direction. |
| 2X | Button | Doubles the loop. |
| /2 | Button | Halves the loop. |
| UNDO | Button | Restores the last buffer edit from Rack's undo history. |
| CLEAR | Button | Clears the slot that is playing. |
| SYNC | Toggle | Turns beat quantize on. With CLK patched, record and overdub wait for the next beat. |

![XFX Looper control inputs](images/xfx-looper/control-inputs.png)

![XFX Looper audio inputs, clock, and outputs](images/xfx-looper/audio-io.png)

The upper jacks are REC, PLAY, DUB, SWAP, REV, 2X, /2, and CLEAR. Each rising edge is the same action as the matching LCD cell. The lower jacks are CLR ALL, CLK, SPEED, IN L, IN R, OUT L, OUT R, and EOC.

| Port | Type | Description |
| --- | --- | --- |
| CLR ALL | Input | Each rising edge clears both slots and leaves the knobs where they are. |
| CLK | Input | Clock input. Each rising edge through 1 V is one beat. |
| SPEED | Input | Adds to SPEED. 10 V covers 4x. |
| IN L, IN R | Inputs | Left and right audio, used for recording and overdub. |
| OUT L, OUT R | Outputs | Left and right audio. |
| EOC | Output | End of cycle. A 10 V pulse, 5 ms long, when the loop wraps. |

![XFX Looper waveform display](images/xfx-looper/waveform.png)

The display stacks the A and B waveforms and shows which slot is active, standing by, playing, or recording. The caption shows SYNC CLK or SYNC OFF. A take recorded against the clock remembers its beat length, and the caption shows SYNC for that take.

### Recording and overdub

![REC/DUB on the XFX Looper LCD strip](images/xfx-looper/lcd-strip.png)

REC/DUB records a new take when the slot is empty or playback is stopped. Clicking it again stops the take and starts playback. While a loop is playing, REC/DUB overdubs.

Overdub mixes the input onto the loop you are hearing: new audio = old audio x FEEDBACK + input. At 100%, the old loop is kept and the input is added. At 0%, the input replaces the loop. Turning overdub off leaves the playhead where it is. The playhead does not jump back to the start.

If a loop is already playing, a new take records into the other slot while the active slot keeps playing. By default, finishing that take arms A/B SWAP. Quantized auto-swap on record end is on the right-click menu. When SYNC and CLK are both on, that swap waits for the next beat.

Dynamic threshold recording is on the right-click menu. Dynamic waits until the input rises above -30 dBFS, writes a short pre-roll, and stops after 400 ms of silence. In Dynamic mode, overdub writes only while the input is above the threshold. Turning overdub off during that silence still finishes the fade.

### Multiply and divide

![2X and /2 on the XFX Looper LCD strip](images/xfx-looper/lcd-strip.png)

2X doubles the loop. /2 halves it. The right-click menu selects multiply 2X, 3X, or 4X and divide 1/2, 1/3, or 1/4. Choosing a factor applies it and stores that selection in the patch. The 2X and /2 cells and jacks always use 2X and 1/2.

Multiply repeats the current buffer in place, up to the 120-second limit, with a short crossfade at each join. Divide keeps the slice of the buffer that contains the playhead.

UNDO restores the last overdub or other buffer edit. CLEAR clears the active slot. CLR ALL clears both slots.

### Direction and end of cycle

![REV and EOC on XFX Looper](images/xfx-looper/audio-io.png)

Direction is on the right-click menu, and the active choice shows a checkmark. REV flips the current direction. Negative SPEED plays reverse even when Reverse is off, and playback starts at the end of the window.

EOC fires when the loop wraps. Reverse playback wraps at the start of the loop, and a queued A/B swap follows that wrap.

### Right-click menu

Besides the standard Rack options, Looper contains:

- Quantized auto-swap on record end
- Dynamic threshold recording
- Clear both slots
- Multiply: 2X, 3X, or 4X
- Divide: 1/2, 1/3, or 1/4
- Direction: Forward, Reverse, or Ping-pong
- Load WAV into A, Load WAV into B, Save A as WAV, Save B as WAV

## XFX Granular

![XFX Granular panel and jacks](images/xfx-granular/full-panel.png)

![XFX Granular knobs](images/xfx-granular/knobs.png)

The knobs are POSITION, SCAN, SIZE, DENSITY, and SPRAY, then PITCH, DETUNE, SPREAD, and MIX.

| Control | Range | Default | Description |
| --- | --- | --- | --- |
| POSITION | 0 to 100% | 0% | Where in the buffer a new grain begins, before spray. |
| SCAN | -2x to +2x | 1x | How fast the grain playhead moves. 0 holds it still. Negative plays backwards. |
| SIZE | 5 to 500 ms | 50 ms | Length of one grain. |
| DENSITY | Depends on SIZE | Middle | How often a new grain starts. The rate also follows the grain size. |
| SPRAY | 0 to 50% | 5% | Random start offset on either side of POSITION. |
| PITCH | -24 to +24 semitones | 0 | Transposes the grains. |
| DETUNE | 0 to 85 cents | 0 cents | Peak random pitch of a grain. |
| SPREAD | 0 to 100% | 50% | 0% keeps grains centered. 100% pans each grain at random. |
| MIX | 0 to 100% | 100% | Level of the grain output. |

![XFX Granular LCD strip](images/xfx-granular/lcd-strip.png)

The LCD strip is FREEZE, PLAY, REC, REV, the window cell, SLOT A, LOAD, and CLEAR. The window cell cycles HANN, GAUSS, TRI, and RECT.

![XFX Granular control inputs](images/xfx-granular/control-inputs.png)

![XFX Granular audio inputs and outputs](images/xfx-granular/audio-io.png)

The upper jacks are V/OCT, GATE, POS, SCAN, SIZE, DENS, SPRAY, and FREEZE. The lower jacks are VEL, REC, IN L, IN R, OUT L, and OUT R.

| Port | Type | Description |
| --- | --- | --- |
| V/OCT | Input | Pitch input, 1 V per octave. 0 V is unity pitch. A polyphonic cable plays one voice per channel, up to 16. |
| GATE | Input | Gate or trigger. With a mono cable in Loop, each rising edge toggles PLAY. With a polyphonic cable, each channel is a key. |
| POS, SCAN, SIZE, DENS, SPRAY | Inputs | Move the matching grain knob. |
| FREEZE | Input | Each rising edge toggles FREEZE. |
| VEL | Input | Velocity, 0 to 10 V, one channel per voice. With VEL unpatched, notes play at full volume. |
| REC | Input | Each rising edge toggles REC. |
| IN L, IN R | Inputs | Left and right audio, used for recording. |
| OUT L, OUT R | Outputs | Left and right audio. Polyphonic, one channel per voice, unless Sum outputs to mono is on. |

![XFX Granular waveform and grain start marker](images/xfx-granular/waveform.png)

Granular playback uses the widest of V/OCT, GATE, and VEL, at least 1 channel, and at most 16. Each voice can overlap up to 16 grains.

POSITION is where a new grain begins. The POS jack moves that start. The display draws a start marker at the current position, including POS CV. SPRAY is a random offset on either side of that start. SCAN is how fast the playhead moves through the region. FREEZE holds the grain cloud and sets SCAN to 0. Turning FREEZE off restores the SCAN value from before the freeze.

PITCH transposes the grains. V/OCT uses `60 + 12 * volts`, so 0 V is unity pitch. Direction is on the right-click menu, and the active choice shows a checkmark. REV flips the current direction.

REC records into the active buffer. LOAD opens a WAV. CLEAR clears the slot that is playing. The right-click item "Sum outputs to mono" adds the voices into one stereo pair.

Besides the standard Rack options, Granular contains Sum outputs to mono, Direction, and the WAV load and save items.

## Signal Flow and Technical Specifications

| Specification | Value |
| --- | --- |
| Width | 24 HP, each module |
| Sample slots | 2 (A and B), stereo |
| Maximum sample length | 120 seconds per slot |
| Polyphony | Up to 16 voices on Sampler and Granular |
| Grains | Up to 16 per voice on Granular |
| Audio level | +/-10 V is full scale. Outputs are limited to +/-11 V. |
| Sample rate | Each module runs at Rack's engine sample rate. |
| WAV files | Load PCM, float, and Broadcast Wave. Save 32-bit float stereo. |
| Undo memory | Up to 256 MB per module |

## Tips

- On Sampler, drag a slice boundary on the waveform, or right-click the waveform to add or remove a slice.
- Use V/Oct Slice mode when each key should fire one slice instead of transposing the sample.
- On Looper, record a new take into the other slot while a loop plays, then let A/B SWAP bring it in at the next loop wrap.
- For sound-on-sound overdubbing, keep FEEDBACK at 100%. Lower FEEDBACK to let earlier layers fade on each pass.
- Patch a clock to CLK and turn SYNC on so Looper record and overdub wait for the beat.
- On Granular, turn SPRAY up for a cloud, or set SCAN to 0 and FREEZE the grains in place.

Source code: these modules are open source under the MIT license. View them on GitHub.
