# XFX Sampler, XFX Looper, and XFX Granular

This manual describes version 2.0.7-beta7. The former all-in-one sampler is three 24 HP modules in the Blamsoft XFX plugin:

- XFX Sampler, slug `Sampler`
- XFX Looper, slug `Looper`
- XFX Granular, slug `Granular`

They share one recorder, two stereo buffers A and B, and the same WAV load and save path. Each panel is 360 by 380 pixels. Transport and mode controls sit in an LCD strip. There are no panel tabs and no pill buttons.

## Shared buffers

Audio is stored in pages of 16384 stereo frames. The page table addresses 120 seconds at the host rate, and it stops at 11,520,000 frames, which is 120 seconds at 96 kHz.

A worker thread keeps spare pages ready. The audio thread never allocates. If the spare pool is empty, recording stops and the module reports NO MEMORY.

SLOT A on Sampler and Granular, and A/B SWAP on Looper, select the buffer that is playing. Load WAV into A, Load WAV into B, Save A as WAV, and Save B as WAV are on the right-click menu. Files are 32-bit float. A mono file is copied to both channels, and extra channels keep the first two. Metadata before the format chunk is skipped, so a Broadcast WAV from Pro Tools opens. If the file rate differs from the host, the buffer is resampled before the 120 second cap. The same resampler runs when the host sample rate changes. The patch stores each buffer in the module JSON, so deleting the module and undoing that delete restores the audio.

Rack's Edit > Undo and Redo restore a user edit: the end of a recording or overdub, a file load, a crop, a swap, or a clear. Opening a patch does not add another undo step.

## XFX Sampler

A new Sampler opens in One-shot. The knobs are PITCH, START, LENGTH, and MIX, then SLICES, SLICE, ATTACK, and RELEASE.

The LCD strip is PLAY, REC, REV, the play-mode cell, SLOT A, LOAD, and CLEAR. The play-mode cell cycles ONE-SHOT, GATED, and LOOP.

The upper jacks are V/OCT, GATE, START, LEN, SLICE, REV, REC, and CLEAR. The lower jacks are IN L, IN R, OUT L, OUT R, and EOC.

### Play modes

One-shot plays the Start to Length region, or the selected slice, once from the trigger. Gate low is ignored.

Gated plays that same region once. A falling gate starts the RELEASE envelope instead of waiting for the end. ATTACK and RELEASE shape that rise and fall. A retrigger during the release keeps the level already sounding.

Loop keeps cycling until the next trigger, stop, or a mode change. With nothing plugged into GATE, PLAY is a manual key for voice 1.

ATTACK and RELEASE shape the note. START is the start of the region. LENGTH is the length of the region after that start. PITCH is in semitones.

### Direction

Direction is on the right-click menu. The active choice shows a checkmark.

- Forward plays from the start of the region toward the end.
- Reverse plays from the end toward the start.
- Ping-pong reverses at each end of the region. Leaving ping-pong forgets the reverse leg, and the next ping-pong starts forward.

REV on the LCD strip flips the current direction. Reverse and Direction reverse together play forward again. Negative Speed plays reverse even when Reverse is off, and playback starts at the end of the window.

### Polyphony

Sampler playback uses the wider of V/OCT and GATE, at least 1 channel, and at most 16. Each input channel is one voice. A release tail that is still sounding when the next note arrives is parked in a spare internal voice. Those spare voices are not extra output channels.

One-shot outputs stay at the input channel count. A parked release tail is summed onto the channel that started the note. The right-click item "Sum outputs to mono" adds the voices into one stereo pair. The recorder sums polyphonic cables on IN L and IN R.

In V/Oct Mode Pitch, 0 V on V/OCT is MIDI note 60. Playback ratio is `2^(note / 12)` from that root, plus PITCH. With V/OCT unplugged, every voice is 0 V, so the buffer plays at the pitch it was recorded.

### V/Oct Mode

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

SLICES sets how many slices divide the Start to Length region. SLICE selects which slice plays. The SLICE jack stays on 0 to 10 V. The slice count only subdivides that range.

Slice mode is on the right-click menu. Transient is the default. Transient places boundaries on the strongest hits inside the region, and raising SLICES adds the next strongest hit. A steady tone with no hits falls back to equal slices. Equal divides the region evenly.

The waveform draws the interior slice boundaries and highlights the slice that is playing. Hovering a boundary shows a resize cursor. Dragging a boundary moves it and turns the current boundaries into custom slices. A dragged boundary stays at least 8 frames from its neighbors. The region start and end are not slice markers.

Right-click the waveform for Add slice here, Remove nearest slice, and Reset custom slices. Adding or removing a slice updates SLICES to the new count and keeps the other custom boundaries. Changing SLICES clears custom slices and rebuilds Equal or Transient boundaries for the new count. Reset custom slices restores the automatic boundaries for the current count and slice mode.

### Recording

REC captures into the active buffer. LOAD opens a WAV into the slot that is playing. Crop silence is on the right-click menu. CLEAR clears the slot that is playing.

### End of cycle

EOC sends a 10 V pulse, 5 ms long.

In Loop, EOC fires when the played region wraps. Reverse playback wraps at the start of the window, and EOC fires there. If slices are in use, that wrap is the end of the slice being played, not the end of the whole buffer. This holds for Equal slices, Transient slices, custom or dragged slices, and V/Oct Slice mode. A queued A/B swap follows the same wrap.

In One-shot and Gated, EOC fires when a voice reaches the end of its region or slice. The EOC channel count matches the input channel count: 1 for a mono V/OCT and GATE, and N for an N-channel polyphonic input. A release tail parked in a spare voice still fires EOC on the input channel that started that note. Two endings from the same input channel combine on that channel. EOC does not jump to a spare voice channel because a release tail used that slot.

When outputs are summed to mono, EOC is one channel.

## XFX Looper

The knobs are SPEED, FEEDBACK, START, and LENGTH, then XFADE, MIX, LEVEL A, and LEVEL B. XFADE sets the wrap crossfade as well as the slot swap. A shrinking loop keeps that crossfade, and a length of zero stays on a two-sample window at Start.

The LCD strip is PLAY, REC/DUB, A/B SWAP, REV, 2X, /2, UNDO, CLEAR, and SYNC.

The upper jacks are REC, PLAY, DUB, SWAP, REV, 2X, /2, and CLEAR. The lower jacks are CLR ALL, CLK, SPEED, IN L, IN R, OUT L, OUT R, and EOC.

The display stacks the A and B waveforms and shows which slot is active, standing by, or recording.

REC/DUB records a new take, then overdubs the loop that is playing. Overdub mixes the input with the existing audio. FEEDBACK is how much of the existing loop is kept. Turning overdub off leaves playback where it is. The playhead does not jump back to the start. Finishing an insert flattens that same take, and the playhead stays where it is.

A/B SWAP arms a switch to the other slot when the sounding loop wraps. Pressing it again cancels the wait. Quantized auto-swap on record end is on the right-click menu.

2X doubles the loop. /2 halves it. The right-click menu selects multiply 2X, 3X, or 4X and divide 1/2, 1/3, or 1/4, and those selections survive a patch. An assignable CV input can fire one fixed factor without changing the menu selection. UNDO restores the last overdub. CLEAR clears the active slot. CLR ALL clears both slots and leaves the knobs where they are.

SYNC follows a clock on CLK. With CLK patched, the loop locks to that clock. Dynamic threshold recording is on the right-click menu.

Direction is on the right-click menu, and the active choice shows a checkmark. REV flips the current direction.

EOC fires when the loop wraps. Reverse playback wraps at the start of the loop, and a queued A/B swap follows that wrap.

## XFX Granular

The knobs are POSITION, SCAN, SIZE, DENSITY, and SPRAY, then PITCH, DETUNE, SPREAD, and MIX.

The LCD strip is FREEZE, PLAY, REC, REV, the window cell, SLOT A, LOAD, and CLEAR. The window cell cycles HANN, GAUSS, TRI, and RECT.

The upper jacks are V/OCT, GATE, POS, SCAN, SIZE, DENS, SPRAY, and FREEZE. The lower jacks are VEL, REC, IN L, IN R, OUT L, and OUT R.

Granular playback uses the wider of V/OCT and GATE, at least 1 channel, and at most 16. VEL is a polyphonic 0 to 10 V velocity input. With VEL unpatched, notes play at full volume.

POSITION is where a new grain begins. The POS jack moves that start. The display draws a start marker at the current position, including POS CV. SPRAY is a random offset on either side of that start. SCAN is how fast the playhead moves through the region. 0 holds it still. A negative value plays backwards. FREEZE holds the grain cloud.

SIZE is the length of one grain. DENSITY is how often a new grain starts. DETUNE is the random pitch of each grain. SPREAD pans grains across the stereo field. MIX blends the grain output.

PITCH transposes the grains. V/OCT uses `60 + 12 * volts`, so 0 V is unity pitch. Direction is on the right-click menu, and the active choice shows a checkmark. REV flips the current direction.

REC records into the active buffer. LOAD opens a WAV. CLEAR clears the slot that is playing. The right-click item "Sum outputs to mono" adds the voices into one stereo pair.
