# XFX Chain User Manual

XFX Chain is a 21 HP multi-effect in the Blamsoft XFX plugin for VCV Rack 2. This manual describes version 2.0.7-beta12. The module slug is Chain.

A downloadable copy of this manual is [XFX-Chain-manual.pdf](XFX-Chain-manual.pdf).

## Overview

![XFX Chain panel, REV tab](images/xfx-chain/full-panel.png)

XFX Chain runs seven effects in one module: compressor, EQ, chorus, phaser, distortion, delay, and reverb.

- The tab row shows one effect's knobs at a time. Hidden knobs stay active at their current values.
- The CHAIN display sets which effects are heard and the order they run in. Click a slot to bypass that effect. Drag a slot to reorder the chain.
- ENABLE bypasses the whole chain. SIDE feeds the compressor detector. SYNC locks the time-based rates to a clock. CV 1, CV 2, and CV 3 are assignable modulation inputs, each with a trim.

A new module, and a module after Initialize, opens on the REV tab. The chain is in legend order, COMP EQ CHOR PHSR DIST DEL REV, and only reverb is enabled. CV inputs are unassigned, the CV trims are 0%, distortion oversampling is Low (1x), and ENABLE is on.

## Quick Start

![XFX Chain header and effect tabs](images/xfx-chain/header.png)

Hear the reverb

1. Patch a sound source to IN I and IN II, and patch OUT I and OUT II to a mixer or audio interface. One patched input is copied to both channels.
2. Leave ENABLE on. A new module already has reverb enabled, with MIX at 25%.
3. Raise MIX on the REV tab for more reverb, or lower it for a drier sound.

Add another effect

1. Click a slot on the CHAIN display to enable that effect. An enabled slot is gold. A bypassed slot is grey.
2. Click the matching tab to show that effect's knobs. The tab only changes which knobs are visible.
3. Drag a CHAIN slot to change the order. The leftmost slot is processed first.

Sync the delay

1. Patch a clock to SYNC. Each rising edge through 1 V is one quarter note.
2. Enable delay on the CHAIN display and open the DEL tab.
3. LEFT TIME and RIGHT TIME now show note divisions. The tooltip adds " div".

## Panel and Inputs/Outputs

![XFX Chain panel and jacks](images/xfx-chain/full-panel.png)

From the top, the panel has the XFX Chain wordmark, the effect tabs, two rows of knobs for the selected tab, the CHAIN display, a row of control inputs, and a row of audio inputs, the ENABLE switch, and audio outputs.

| Port | Type | Description |
| --- | --- | --- |
| SIDE | Input | Sidechain for the compressor. When this jack is patched, the compressor measures SIDE instead of the main input. INPUT gain also applies to the sidechain. A polyphonic cable is summed. |
| SYNC | Input | Clock input. Each rising edge through 1 V is one quarter note. See Clock Sync. |
| CV 1, CV 2, CV 3 | Inputs | Assignable modulation inputs, each with a bipolar trim. See CV Inputs. |
| IN I, IN II | Inputs | Left and right audio. One patched input is copied to both channels. A polyphonic cable is summed. |
| ENABLE | Switch | When on, the chain is heard. When off, the input passes through. See ENABLE and Bypass. |
| OUT I, OUT II | Outputs | Left and right audio. While ENABLE is on, each output is one channel. |

Hovering a knob shows its name and value. Hovering a tab shows the effect name. Hovering a CV input shows the assigned target, or Unassigned. Hovering a CHAIN slot shows the effect name and "click to bypass, drag to reorder".

## Tabs

![Effect tabs with REV selected](images/xfx-chain/header.png)

COMP, EQ, CHORUS, PHASER, DIST, DEL, and REV are panel tabs on this same module. They show different knobs. They are not separate modes. Switching tabs does not enable an effect, change the chain order, or change a knob value.

The selected tab is gold. Click a tab to show that effect's knobs. The knobs on the other tabs keep processing at their current settings whenever that effect is enabled on the CHAIN display.

## Chain Display

![CHAIN display with only reverb enabled](images/xfx-chain/chain.png)

The CHAIN display is the row of seven slots under the knobs. Each slot shows one effect: COMP, EQ, CHOR, PHSR, DIST, DEL, or REV.

- Gold means the effect is enabled. Grey means the effect is bypassed.
- Click a slot to bypass or enable that effect.
- Drag a slot to move that effect to another position. The leftmost slot is first in the signal path. A drag has to move at least 4 pixels, so a small jitter stays a click.
- Reordering is undoable from Rack's Edit menu.

A chain change, either a bypass or a reorder, crossfades over about 100 ms. A second change that arrives during that fade waits until the fade finishes.

On a new module, the order is COMP, EQ, CHOR, PHSR, DIST, DEL, REV, and only REV is gold.

## Compressor

![Compressor knobs](images/xfx-chain/comp-tab.png)

The compressor reduces level above THRESHOLD. Enable COMP on the CHAIN display to hear it. With SIDE unpatched, the detector follows the main input. With SIDE patched, the detector follows SIDE, and the main input is the signal that is compressed.

| Knob | Range | Default | Description |
| --- | --- | --- | --- |
| INPUT | −12 to +12 dB | 0 dB | Gain before compression. The same gain is applied to SIDE. |
| THRESHOLD | −36 to 0 dB | −10.8 dB | Level where compression begins. |
| KNEE | 0 to 36 dB | 0.13 dB | Width of the transition into compression. 0 dB is a hard knee. |
| RATIO | 1:1 to 16:1 | 1.79:1 | How strongly level above the threshold is reduced. 1:1 leaves the level unchanged. |
| ATTACK | 1 to 100 ms | 35 ms | How quickly gain reduction starts. |
| RELEASE | 50 to 600 ms | 223 ms | How quickly gain reduction recovers. |
| OUTPUT | −12 to +12 dB | 0 dB | Makeup gain after compression. |
| MIX | 0 to 100% | 100% | Blend of the compressed signal with the compressor input. |

## EQ

![EQ knobs](images/xfx-chain/eq-tab.png)

The EQ is a low shelf, a mid peak, and a high shelf. Enable EQ on the CHAIN display to hear it.

| Knob | Range | Default | Description |
| --- | --- | --- | --- |
| LOW FREQ | 20 to 200 Hz | 63.2 Hz | Corner frequency of the low shelf. |
| MID FREQ | 100 Hz to 10 kHz | 1 kHz | Center frequency of the mid peak. |
| HIGH FREQ | 2 to 20 kHz | 6.32 kHz | Corner frequency of the high shelf. |
| MID Q | 0.2 to 2 | 1 | Width of the mid peak. A higher Q is narrower. |
| LOW GAIN | −24 to +24 dB | 0 dB | Low-shelf gain. |
| MID GAIN | −24 to +24 dB | 0 dB | Mid-peak gain. |
| HIGH GAIN | −24 to +24 dB | 0 dB | High-shelf gain. |
| MIX | 0 to 100% | 100% | Blend of the equalized signal with the EQ input. |

## Chorus

![Chorus knobs](images/xfx-chain/chorus-tab.png)

The chorus is a modulated delay with feedback. Enable CHOR on the CHAIN display to hear it. With SYNC patched, RATE follows the clock.

| Knob | Range | Default | Description |
| --- | --- | --- | --- |
| DELAY | 0 to 30 ms | 10 ms | Base delay time. |
| RATE | 0.2 to 20 Hz, or a division | 2 Hz | Modulation rate. With SYNC patched, the knob selects a note division. |
| DEPTH | 0 to 100% | 10% | How far the delay time is modulated. |
| FEEDBACK | −90 to +90% | 0% | Amount of the delayed signal fed back. Negative values invert the feedback. |
| SPREAD | 0 to 100% | 100% | Stereo width of the chorus. 0% is mono. |
| MIX | 0 to 100% | 25% | Blend of the chorus with the chorus input. |

## Phaser

![Phaser knobs](images/xfx-chain/phaser-tab.png)

The phaser sweeps a chain of allpass stages. Enable PHSR on the CHAIN display to hear it. With SYNC patched, RATE follows the clock and stays in phase with the beat.

| Knob | Range | Default | Description |
| --- | --- | --- | --- |
| STAGES | 1 to 6, then Chorus | 5 | Number of allpass stages. The last step, Chorus, uses a short modulated delay instead of the allpass chain. |
| RATE | 0.01 to 10 Hz, or a division | 0.5 Hz | Sweep rate. With SYNC unpatched, the rate is free. With SYNC patched, the knob selects a note division. |
| FREQUENCY | 16 Hz to 20 kHz | 566 Hz | Center of the sweep. With SHAPE set to Off, this is the fixed frequency of the left channel. |
| FEEDBACK | 0 to 98% | 50% | Amount of the phaser output fed back. |
| SHAPE | Off, Sine, Tri, Saw, Square, Random | Tri | LFO shape. Off holds the frequency and does not sweep. |
| OFFSET | 0°, 90°, 180°, 270° | 90° | Phase offset of the right channel relative to the left. |
| SPREAD | 0 to 100% | 100% | Stereo width. 0% is mono. |
| MIX | 0 to 100% | 50% | Blend of the phaser with the phaser input. On stages 1 through 6, 100% is an equal blend of dry and wet. On the Chorus stage, 100% is fully wet. |

With SYNC patched, phaser RATE uses these divisions: 32/4, 16/4, 12/4, 8/4, 7/4, 3/2, 5/4, 4/4, 3/4, 1/2, 3/8, 1/4, 3/16, 1/4T, 1/8, 3/32, 1/8T, 1/16, 1/16T, 1/32, 1/64, 1/128.

## Distortion

![Distortion knobs](images/xfx-chain/dist-tab.png)

Distortion runs two parallel units and blends them with D1-D2. Enable DIST on the CHAIN display to hear it. Oversampling is set in the right-click menu.

| Knob | Range | Default | Description |
| --- | --- | --- | --- |
| MODE 1 | Saturate, Soft Clip, Hard Clip, Fold Back, Sine, Decimate, Quantize | Saturate | Waveshape of the first unit. |
| AMOUNT 1 | 0 to 100% | 25% | Drive of the first unit. |
| TONE 1 | −100 to +100% | 0% | Filter after the first unit. Below 0% is a low-pass. Above 0% is a high-pass. 0% leaves the full band. |
| D1-D2 | −100 to +100% | −100% | Blend of the two units. −100% is unit 1 only. +100% is unit 2 only. 0% is an equal blend. |
| MODE 2 | Saturate, Soft Clip, Hard Clip, Fold Back, Sine, Decimate, Quantize | Saturate | Waveshape of the second unit. |
| AMOUNT 2 | 0 to 100% | 25% | Drive of the second unit. |
| TONE 2 | −100 to +100% | 0% | Filter after the second unit, with the same law as TONE 1. |
| MIX | 0 to 100% | 100% | Blend of the distortion with the distortion input. |

## Delay

![Delay knobs](images/xfx-chain/del-tab.png)

The delay has independent left and right times. Enable DEL on the CHAIN display to hear it. With SYNC patched, LEFT TIME, RIGHT TIME, and MOD RATE follow the clock.

| Knob | Range | Default | Description |
| --- | --- | --- | --- |
| MODE | Normal, Ping Pong, Reverse | Normal | Normal delays each channel on its own time. Ping Pong sends the repeats across the stereo field. Reverse plays each delay window backwards. |
| LEFT TIME | 6.4 to 2000 ms, or a division | 113 ms | Left delay time. |
| RIGHT TIME | 6.4 to 2000 ms, or a division | 113 ms | Right delay time. |
| FEEDBACK | 0 to 110% | 39% | Amount of the delayed signal fed back. Above 100% the repeats grow, and a soft saturator keeps the loop from running away. |
| MOD AMOUNT | 0 to 100% | 20% | Depth of the delay-time modulation. |
| TONE | −100 to +100% | 0% | Two-pole filter in the feedback path. Below 0% is a low-pass. Above 0% is a high-pass. 0% leaves the repeats unfiltered. |
| WIDTH | 0 to 10 | 10 | Stereo width of the delay output. 0 is mono. 10 is full stereo. |
| MOD RATE | 0.2 to 20 Hz, or a division | 0.54 Hz | Rate of the delay-time modulation. |
| MIX | 0 to 100% | 25% | Blend of the delay with the delay input. |

In Ping Pong, feedback uses the left time plus the right time, so unequal times stay locked to one round trip. The first repeat appears on the left after LEFT TIME, and on the right after LEFT TIME plus RIGHT TIME.

## Reverb

![Reverb knobs](images/xfx-chain/rev-tab.png)

The reverb has separate low and mid decay times. Enable REV on the CHAIN display to hear it. A new module starts with reverb enabled. With SYNC patched, MOD RATE follows the clock.

| Knob | Range | Default | Description |
| --- | --- | --- | --- |
| MID TIME | 0.5 to 32 s | 4 s | Decay time of the mid band. Settings below 1 s decay as 1 s. |
| LOW TIME | 0.5 to 32 s | 6 s | Decay time below CROSSOVER. Settings below 1 s decay as 1 s. |
| CROSSOVER | 50 Hz to 1 kHz | 700 Hz | Frequency that separates the low decay from the mid decay. |
| DAMPING | 1.5 to 22 kHz | 6 kHz | Frequency where the high band decays in half the mid time. On a 44.1 or 48 kHz clock, settings above 15 kHz use a 15 kHz shelf. At 96 kHz and above, a 22 kHz setting stays at 22 kHz. |
| PRE-DELAY | 0 to 250 ms | 20 ms | Delay before the reverb starts. |
| MOD AMOUNT | 0 to 100% | 38% | Depth of the internal decay modulation. |
| MOD RATE | 0.5 to 20 Hz, or a division | 2.54 Hz | Rate of the internal modulation. |
| MIX | 0 to 100% | 25% | Blend of the reverb with the reverb input. |

## Clock Sync

![SYNC jack beside SIDE and the CV inputs](images/xfx-chain/cv-inputs.png)

Patch a clock to SYNC to lock the time-based rates. Each rising edge through 1 V is one quarter note. The module measures the time between edges. A period from 20 ms to 2 s is accepted, which is 30 to 3000 BPM. A period outside that range is ignored, and the previous tempo stays in use. With SYNC unpatched, the tempo is 120 BPM.

These knobs follow the clock while SYNC is patched. The tooltip shows the division and adds " div".

- Chorus RATE
- Phaser RATE
- Delay LEFT TIME and RIGHT TIME
- Delay MOD RATE
- Reverb MOD RATE

Chorus, delay, and reverb use these divisions: 4/4, 3/4, 1/2, 3/8, 1/4, 3/16, 1/4T, 1/8, 3/32, 1/8T, 1/16, 1/16T, 1/32, 1/64, 1/128.

Phaser RATE uses a longer list, starting at 32/4 and ending at 1/128. The full list is in the Phaser section.

With SYNC unpatched, those knobs show hertz or milliseconds. Unpatching SYNC returns them to the free rate or time that matches the knob position.

## CV Inputs

![CV 1, CV 2, and CV 3 with their trims](images/xfx-chain/cv-inputs.png)

CV 1, CV 2, and CV 3 each modulate one knob. Assign a target from the right-click menu, under CV 1 assign, CV 2 assign, or CV 3 assign. The choices are grouped by effect, and Off leaves the input unused. A new module starts with all three Off.

Each input has a trim from −100% to +100%. The default is 0%, so a patched CV does nothing until the trim is turned up. The modulated value is the knob plus the trim times one tenth of the summed voltage. At 100% trim, 10 V moves a continuous knob across its full range. A stepped knob, such as a mode or a stage count, uses the same voltage to cover its steps. The result is clamped to the knob's range.

A polyphonic cable on a CV input is summed. Hovering the jack shows the assigned target.

## ENABLE and Bypass

![IN, ENABLE, and OUT](images/xfx-chain/audio-io.png)

ENABLE is the switch between the audio inputs and outputs. It is on by default, and the upper half of the switch is gold.

- On: the enabled effects process the input, in the CHAIN order.
- Off: the input passes through to the outputs. The change fades over 15 ms.
- Turning ENABLE back on clears the delay, reverb, and chorus memory, then fades the chain back in. The effects that were enabled stay enabled.

While ENABLE is on, a polyphonic cable on IN I, IN II, SIDE, or a CV input is summed, and OUT I and OUT II each carry one channel. If only IN I is patched, that signal is copied to both channels. If only IN II is patched, that signal is copied to both channels.

Rack's own bypass, from the module context menu, passes the input through and keeps up to 16 channels. A left-only or right-only input is copied to both outputs.

## Context Menu

Right-click the panel to open the module menu. XFX Chain adds these items below the usual Rack commands:

- Distortion oversampling: Low (1x), Medium (2x), or High (4x). The default is Low (1x). Higher settings reduce aliasing in the distortion and use more CPU.
- CV 1 assign, CV 2 assign, and CV 3 assign: Off, or one knob from Compressor, EQ, Chorus, Phaser, Distortion, Delay, or Reverb.

Initialize restores the legend chain order, enables only reverb, opens the REV tab, turns ENABLE on, sets the CV trims to 0%, clears the CV assignments, and sets distortion oversampling to Low (1x). Knob values return to the defaults listed in each effect section.

The patch saves the selected tab, the chain order, which effects are enabled, the CV assignments, the oversampling setting, and the knob values. A patch saved before delay feedback reached 110% keeps the same feedback percentage. A patch saved when phaser RATE was a division index loads that division as the matching free rate at 120 BPM.

## Signal Flow and Technical Specifications

| Specification | Value |
| --- | --- |
| Width | 21 HP |
| Effects | Compressor, EQ, chorus, phaser, distortion, delay, reverb |
| Audio level | ±5 V is full scale inside the effects. |
| Sample rate | Host rates up to 48 kHz run the effects at the host rate. Above 48 kHz, the effects run at 48 kHz and the output is held. A host rate below 1 Hz is treated as 48 kHz. |
| Polyphony | While ENABLE is on, inputs are summed and the outputs are mono. Rack bypass keeps up to 16 channels. |
| Chain fade | About 100 ms when an effect is bypassed or the order changes. |
| ENABLE fade | 15 ms. |

The input is copied to both channels when only one input is patched. The enabled effects then run from left to right on the CHAIN display. Each effect's MIX blends that effect with the signal that entered it. ENABLE crossfades between this processed signal and the dry input.

## Tips

- Click a CHAIN slot to hear an effect. The tab only shows the knobs.
- Put the compressor or EQ early in the chain, and the delay and reverb late, by dragging the CHAIN slots.
- Patch a drum or a vocal to SIDE to compress the main input from that source.
- Patch a clock to SYNC before setting delay times or modulation rates to a note division.
- Turn up a CV trim before expecting modulation. With the default 0% trim, CV on a knob is silent.
- Raise delay FEEDBACK above 100% for a growing repeat, and use TONE to keep the loop from getting harsh.
- Set D1-D2 between the two distortion units to blend two waveshapes.

Source code: XFX Chain is open source under the MIT license. View it on GitHub.
