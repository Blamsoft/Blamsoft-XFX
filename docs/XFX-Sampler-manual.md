# XFX Sampler

XFX Sampler is a 24 HP sampler in the Blamsoft XFX plugin. This manual describes version 2.0.7-beta2. The module slug is Sampler. It plays one-shot and gated notes from a keyboard, and it can loop. One shared recorder fills two stereo buffers, A and B. Up to 16 voices play the active buffer.

PLAY, LOOP, and GRAIN are panel tabs. They show different knobs of this same module. They are not separate modes. Switching tabs does not change the play mode, the engine, the buffer, or the recording. A new module opens on the PLAY tab, in One-shot.

The function strip is REC, PLAY, ODUB, LOAD, CROP, REV, and SWAP. A function fires on mouse press. LOAD opens a WAV into the active buffer, and dropping a WAV on the module does the same. CROP trims leading and trailing silence below the crop threshold (default −60 dBFS) and keeps a 5 ms fade. If Start or Length is off its default, CROP keeps that window instead and resets Start and Length. The cell flashes when pressed. Shift-click SWAP clears the slot that is playing. Record, overdub, load, crop, swap, insert, multiply, divide, and clear are undone with Rack's Edit menu.

## Panel

The PLAY tab is MODE, START, LENGTH, ROOT, and PITCH, then ATTACK, RELEASE, SPEED, and GLIDE.

The LOOP tab is INPUT, FEEDBACK, FADE, THRESHOLD, and MIX, then QUANTIZE, BARS, REC MODE, SLICES, and SLICE.

The GRAIN tab is DENSITY, POSITION, SPRAY, and SCAN, then SIZE, SHAPE, DETUNE, SPREAD, and BLUR.

The ENGINE switch is on every tab. It is OFF, RESAMPLE, or GRANULAR.

A and B, above the display, select the two buffers. The highlighted tab follows the active buffer, and clicking the other one arms SWAP, which crossfades at the next loop wrap. If SWAP is already lit, clicking A or B switches to that buffer immediately with a 15 ms crossfade and turns SWAP off. Clicking the buffer that is already playing cancels the pending swap.

On the upper jack row, V/OCT, GATE, and VEL come first, then CV 1, CV 2, and CV 3. VEL is a polyphonic 0 to 10 V velocity input, sampled when the gate goes high. The trim beside VEL sets how much that voltage changes the note's volume. At 0 the velocity is ignored. At 100 percent it scales fully. The default is 100 percent. With VEL unpatched, notes play at full volume.

On the audio row, IN I and IN II stay at the left, then the LISTEN rocker, then SYNC, REC, and EOC, then OUT I and OUT II. LISTEN is off by default. When it is on, the input passes through to the output in every play mode, with a 15 ms crossfade. A cable in only one of IN I or IN II is copied to both sides.

CV 1, CV 2, and CV 3 default to Play - Speed, Play - Start, and Play - Length. Each trim is −100 to +100 percent.

## Play modes

MODE selects One-shot, One-shot gated, Loop, and Loop gated. The display shows those as ONE-SHOT, ONE-SHOT GATE, LOOP, and LOOP GATE.

One-shot plays the Start to Length region, or the selected slice, once from the trigger. Gate low is ignored.

One-shot gated plays that same region once. A falling gate starts the RELEASE envelope instead of waiting for the end.

Loop keeps cycling until the next trigger, stop, or a mode change. Gate low does not stop it. The GATE jack toggles PLAY on a rising edge, and every voice shares one loop clock. A gate that is already high when Loop starts raises Play. With several gate channels, each voice releases when its gate goes low.

Loop gated cycles while the gate is high and starts RELEASE when the gate goes low. If the region ends while the gate is still high, it loops back to the start of the region unless "Gate stops at end" is on, in which case the release envelope runs instead.

With nothing plugged into GATE, the PLAY cell is a manual key for voice 1 at ROOT.

ATTACK runs from 1 ms to 2 s, and RELEASE runs from 2 ms to 5 s. Both minimums stay on when the knobs are at zero, so a note does not click. One-shot, and One-shot gated while the gate stays high, fade across the last Release of the sample. A retrigger fades the previous tail over 32 samples.

START is the start of the region, as a percent of the buffer. LENGTH is the length of the region after that start, as a percent of what remains. ROOT defaults to C4. PITCH is −24 to +24 semitones. SPEED is −2× to +2× on the knob, and the played rate is clamped to ±8×. GLIDE slews pitch changes.

## Direction

Direction is on the right-click Playback menu. The active choice shows a checkmark.

- Direction forward plays from the start of the region toward the end.
- Direction reverse plays from the end toward the start.
- Direction ping-pong reverses at each end of the region. Leaving ping-pong forgets the reverse leg, and the next ping-pong starts forward.

REV on the function strip flips the current direction. Reverse and Direction reverse together play forward again.

## Polyphony

Playback follows XFX Wave and XFX F-35.

- XFX Wave sets the channel count from its pitch input, uses one voice when that input is empty, and turns pitch volts into a note with `60 + 12 * volts`.
- XFX F-35 allocates one state block per channel, up to 16, and reads a per-channel CV when that channel exists, otherwise channel 0.
- Sampler playback uses the widest of V/OCT, GATE, and VEL, at least 1 channel, and at most 16. Each input channel is one voice. A release tail that is still sounding when the next note arrives is parked in a spare internal voice. Those spare voices are not extra output channels.
- Audio outputs use the voice count while a release tail is still sounding, and otherwise the input channel count. A cable that drops while a release tail is still sounding keeps those audio channels until the tail ends.
- The right-click item "Sum outputs to mono" adds the voices into one stereo pair.
- The recorder is shared. Polyphonic cables on IN I and IN II are summed. They are not one loop per channel.

In V/Oct Mode Pitch, 0 V on V/OCT is MIDI note 60. Playback ratio is `2^((note - ROOT + PITCH) / 12)`. ROOT defaults to C4, so 0 V is unity before the Pitch knob. 1 V is one octave up. With V/OCT unplugged, every voice is 0 V, so the ratio is 1 and the buffer plays at the pitch it was recorded when Speed is 1×. In OFF, Speed is varispeed: pitch and time change together. In RESAMPLE and GRANULAR, Speed sets time only. A matching key zone's root and tracking replace ROOT.

## V/Oct Mode

V/Oct Mode is on the right-click menu. The default is Pitch. The active choice shows a checkmark.

Pitch is ordinary keyboard tracking. V/OCT transposes the sample from ROOT, and PITCH adds semitones on top.

Slice plays slices from the keyboard, in the manner of a chromatic slice player. While V/OCT is connected, V/OCT chooses the slice and does not change pitch. PITCH still transposes. Each semitone is the next slice. The root note is slice 1:

- Slice Root: C4 (0V), the default
- Slice Root: C3 (-1V)
- Slice Root: C2 (-2V / MIDI 36)
- Slice Root: C1 (-3V / MIDI 24)

A note below the root, or at or above the slice count, does not start a voice. With V/OCT unplugged, Slice mode falls back to the SLICE knob, the same as Pitch mode.

Each polyphonic voice latches its own slice when its gate rises. A chord can play several slices at once, and a later note on another channel does not move a slice that is already sounding. The display highlights the most recently latched slice, and each playhead follows the slice that voice is reading.

Slice mode uses the current slice boundaries, including Equal slices, Transient slices, and slices that were dragged or edited on the waveform.

## Slices

SLICES on the LOOP tab sets how many slices divide the Start to Length region, from 1 to 63. A value of 0 plays the whole region. SLICE selects which slice plays, counting from 0. A CV assigned to Play - Slice stays on 0 to 10 V. The slice count only subdivides that range.

Slice mode is on the right-click menu. Transient is the default. Transient places boundaries on the strongest hits inside the region, and raising SLICES adds the next strongest hit. A steady tone with no hits falls back to equal slices. Equal divides the region evenly.

The waveform draws the interior slice boundaries and highlights the slice that is playing. Hovering a boundary shows a resize cursor. Dragging a boundary moves it and turns the current boundaries into custom slices. A dragged boundary stays at least 8 frames from its neighbors. The region start and end are not slice markers.

Right-click the waveform for Add slice here, Remove nearest slice, and Reset custom slices. Adding or removing a slice updates SLICES to the new count and keeps the other custom boundaries. Changing SLICES clears custom slices and rebuilds Equal or Transient boundaries for the new count. Reset custom slices restores the automatic boundaries for the current count and slice mode.

## Key zones

Zones are edited from the right-click menu, under Key zones, and they are stored in the patch. Each zone has a key range, a velocity range, a root note, and a pitch-tracking flag. A voice sounds only when its note and its velocity fall inside a zone. Pitch tracking plays that voice relative to the zone's root. Tracking off holds the root.

Velocity is 0 to 10 V on the VEL jack, one channel per voice, sampled when that voice's gate goes high. The trim beside the jack sets the amount. With the jack unpatched, every note is full volume. A CV input can still be assigned to Velocity. If no velocity source is connected, every voice is treated as 10 V, so a zone's full velocity range matches.

An optional second velocity layer can lower the gain inside a narrower velocity range. It is off unless its low end is at or below its high end. The layer is stored in the patch.

With no zones, every voice plays the current region or slice. That is the default.

## Buffers

Audio is stored in pages of 16384 stereo frames. The page table addresses 120 seconds at the host rate, and it stops at 11,520,000 frames, which is 120 seconds at 96 kHz. The module keeps two buffers, A and B.

A worker thread keeps spare pages ready. The audio thread never allocates. If the spare pool is empty, recording stops and the module reports NO MEMORY. Writing a page that a history snapshot still holds copies that page first. The snapshot is copied into the Rack action off the audio thread.

SWAP arms a switch to the other buffer. It happens at the next loop start, and the two buffers crossfade with an equal-power curve for the Fade time. Fade is 1 ms to 50 ms.

The screen draws the active buffer and a playhead. It is the loop overview. The playhead is the sample the engine is reading, as a fraction of the whole buffer, including Start, Length, slices, and direction. In V/Oct Slice mode, each playhead follows that voice's latched slice. RESAMPLE follows the Speed clock, and GRANULAR follows the scan position. On the GRAIN tab, and whenever the engine is GRANULAR, a blue marker shows the grain start position. After SWAP the line is on the buffer that is now playing.

## Recording, overdub, and insert

REC captures into the active buffer. Background recording chooses where that take lands:

- Opposite slot (manual swap), the default. While the active buffer is playing, REC writes the other buffer, and the screen shows A READY or B READY until SWAP.
- Opposite slot (auto-swap on stop). When recording stops, SWAP arms and the new take becomes the playing buffer at the next loop wrap.
- Same slot (no background swap). REC writes the buffer that is playing.

A second press, or a REC gate, closes the recording. With Quantize set to Beat or Bar, the start, the overdub, and the end wait for the clock. Bars are counted from the loop start. Bars at Off waits one bar, the same as 1. The REC gate is a Schmitt trigger, low at 0.1 V and high at 2 V. In Loop the GATE jack is the same kind of trigger and toggles PLAY. In One-shot, One-shot gated, and Loop gated, each channel of that jack is a key, high at 1 V.

REC MODE is New take, Punch-in, or Dynamic. New take clears the buffer and records. Punch-in writes into the loop you are hearing. Dynamic waits until the input crosses THRESHOLD, writes a 20 ms pre-roll, and stops writing after the Dynamic silence release. That release is 50, 100, 200, or 400 ms. The default is 400 ms.

After record is on the Playback menu: Stop, Play, or Overdub. The default is Stop. Play starts the new take when recording ends. Overdub starts the take and then overdubs.

Overdub mixes the input with the existing audio: new = old × Feedback + input. Feedback is 0 to 100 percent. ODUB arms at the next loop boundary and fades in, so enabling overdub with no input does not click. Turning ODUB off fades the overdub out and leaves playback where it is. The playhead does not jump back to the start.

In Dynamic record mode, overdub writes only while the input is above the threshold. Silence stops the writes. Turning ODUB off during that silence still finishes the fade, so REC and ODUB go dark with the button. A later input does not restart playback and does not write audio after overdub is off.

Insert has no panel cell. It is a parameter, and a CV input can target it. While Insert is on, the input is recorded and spliced in at the playhead. Turning Insert off finishes the splice. Positions at or after the join move forward by the inserted length, so playback continues on the sample that was sounding. The playhead does not jump back to the start.

Append is on the Playback menu. While it is on, each pass appends another copy of the loop mixed with the input. Multiply repeats the buffer in place, at 2×, 3×, or 4×. The default ratio is 2×. Divide keeps a fraction of the loop: 1/2, 1/3, or 1/4. A Divide CV edge divides by 2. A Multiply CV edge uses the selected ratio.

Rack's Edit > Undo and Redo restore a user edit: the end of a recording or overdub, a file load, a crop, a swap, insert, multiply, divide, or Initialize. Opening a patch and undoing a module delete restore the audio from the module JSON and do not add another undo step. Record, overdub, multiply, and insert load off, so reopening a patch does not keep recording. A module keeps at most 256 MB of undo audio. A newer edit that would pass that drops the audio from the oldest actions and renames them "(not undoable)".

## Sync and tempo fit

SYNC follows a clock the way XFX Chain does: a rising edge through 1 V, with a period from about 15 ms to 2 seconds. Quantize Off closes a recording immediately. Beat and Bar hold the recording until the next clock, and Bar also waits for the Bars count.

Patching SYNC is the tempo-fit switch. With SYNC unpatched, playback is unchanged. With SYNC patched, Loop and Loop gated, including the PLAY transport, lock to the clock so the loop keeps its length in beats when the tempo changes. One-shot and One-shot gated keep ordinary pitch tracking.

Fit length and Fit mode are on the right-click menu. Fit length is Off, Auto, or 1, 2, 4, 8, 16, 32, or 64 beats. The default is Off. The chosen count is the length of the Start-to-End region, including a slice when Slices is above one. Auto chooses the power of two nearest that region's length at the current tempo. Fit mode defaults to Varispeed. Keep pitch holds the musical pitch and changes timing only. The fitted rate stops at 1/64× and 8×.

## End of cycle

EOC sends a 10 V pulse, 5 ms long. The jack tooltip is End of cycle (loop wrap / one-shot end).

In Loop, EOC fires when the played region wraps. If Slices is above one, that wrap is the end of the slice being played, not the end of the whole buffer. This holds for Equal slices, Transient slices, custom or dragged slices, and V/Oct Slice mode. The EOC channel count follows the input channel count.

In One-shot, One-shot gated, and Loop gated, EOC fires when a voice reaches the end of its region or slice. The EOC channel count matches the input channel count: 1 for a mono V/OCT and GATE, and N for an N-channel polyphonic input. A release tail parked in a spare voice still fires EOC on the input channel that started that note. Two endings from the same input channel combine on that channel. EOC does not jump to channel 15 or 16 because a release tail used a spare voice.

When outputs are summed to mono, EOC is one channel.

## Engines

OFF is varispeed: Speed changes pitch and time together. The read is linear, or cubic when Interpolation is Cubic. RESAMPLE changes pitch without changing length. Speed and tempo-fit set the loop period, the one-shot length, the playhead, and EOC. Pitch, a CV on Pitch, and V/Oct do not move that timing. RESAMPLE is an overlap-add of 1024-sample frames with a hop of 512. GRANULAR plays grains. The printed caption stays ENGINE.

GRANULAR runs 16 grains per voice. Grain size runs from 5 ms to 500 ms. Grain density is how often a new grain starts, and it also follows the grain size. Start position is where in the buffer a grain begins. Position spray is a random offset, up to 50 percent of the buffer on either side of that start. The default spray is 5 percent. Scan speed is how fast the playhead moves through the region, on top of Speed. 0 holds it still so a Phasor can scrub. A negative value plays backwards. A scan value within ±0.02 still plays at 1×. Grain window shape runs from a smooth Hann window at 0 percent to a sharp rectangle at 100 percent. Random detune is the peak random pitch of a grain, in cents. Stereo spread at 0 percent keeps every grain centered, and at 100 percent pans each grain at random. The default spread is 50 percent. Blur mixes the dry engine with a 512-point spectral smear. At 0 percent, Blur is a straight copy of the engine output.

## Right-click menu

The module menu contains:

- Sum outputs to mono
- Key zones
- CV 1 target, CV 2 target, and CV 3 target
- Playback: Append, Multiply (2×, 3×, 4×), After record (Stop, Play, Overdub), Divide (1/2, 1/3, 1/4), Direction forward, Direction reverse, Direction ping-pong
- Slice mode: Equal or Transient
- V/Oct Mode: Pitch or Slice, and the slice root
- Fit length and Fit mode
- Gate stops at end
- Crop threshold: −72, −60, −48, −36, or −24 dBFS
- Clear current slot, also Shift-click SWAP
- Clear all buffers (A & B)
- Background recording
- Dynamic silence release
- Interpolation: Linear or Cubic
- Load WAV into A, Load WAV into B, Save A as WAV, Save B as WAV

A CV target can be Unassigned, Velocity, Phasor, Divide, Multiply, or a panel parameter whose id is listed before the CV trims. That list includes the Loop, Play, and Grain knobs, Record, Play, Overdub, Append, Insert, Reverse, Swap, Engine, Slices, Slice, and Direction. Phasor is 0 to 10 V and places the playhead in the window. Phasor, Velocity, Divide, and Multiply read the cable directly, so the trim does not scale them. Other targets use the trim. Assignments are stored in the patch.

## WAV and sample rate

Files are 32-bit float. A mono file is copied to both channels, and extra channels keep the first two. If the file rate differs from the host, the buffer is resampled with an 8-point windowed sinc before the 120 second cap. The same resampler runs when the host sample rate changes, so pitch stays put. The patch also stores each buffer in the module JSON as 16-bit stereo plus a peak, so deleting the module and undoing that delete restores the audio, and saving and reopening the patch does too.
