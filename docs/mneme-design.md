# Mneme: gesture recorder and percussion generator for Marbles

Working title, after the Greek muse of memory. Four looping CVs that you record by turning knobs, next to three gate channels that play percussion patterns.

![Panel map](images/1-panel.png)

## The two halves
- **The left half of the panel is the gates, the right half the CVs,** both from top to bottom.
- **Three gate channels:** RATE → t1, left BIAS → t2, JITTER → t3. Each knob is the density of its gate.
- **Four CV channels:** SPREAD → X1, right BIAS → X2, STEPS → X3, and DEJA VU in the middle → Y.
- The gates no longer follow the CVs. The two halves only share the clock.
- Every knob except LENGTH has its own CV input, so the densities can be modulated too. CV is added live and never recorded.

## Recording (button 1)
![Recording a take](images/2-recording.png)

- **Hold button 1 and turn a CV knob.** The first of the four that moves claims the take. Holding still is recorded too, until you release.
- **Hands-free:** tap button 1 to arm, turn, and tap again to close.
- **A take is at most 4 bars long:** 64 steps of the 16th clock. Its length is 1 beat, 2 beats, 1 bar, 2 bars or 4 bars, so it always keeps its place in the bar and stays in sync with the gates. It gets the shortest of these that holds what you played. Letting go a little late does not make it longer.
- It starts at the beat in which the knob started to move. If you let go before the take is full, the rest holds the last position of the knob.
- Recording and playback both follow the clock: a take plays at the speed you recorded it at, and follows the clock when its tempo changes.
- If you go on for more than 4 bars, the last 4 are kept.
- **If a take repeats too soon,** check LENGTH. It has to be fully right to play whole takes.
- A channel without a take simply follows its knob.
- **Undo the last take or overdub:** hold button 1 and tap button 2. The same again brings it back.
- **Clear a take:** hold the centre button and turn the knob of the channel. The take is gone as soon as the knob moves, and the channel follows its knob again. The centre light flickers. You can clear more channels while you hold. Undo brings the last one back.
- Holding button 1 and tapping the centre button also still clears the channel you turned last.

## Playing without recording
- Turn a CV knob without REC and the output follows it. About half a second after you stop, it glides back to the take.
- The take itself is untouched. To write into it, hold button 2.

## Overdub (button 2)
![Overdub](images/3-overdub.png)

- **Hold button 2 and turn a CV knob.** From the moment the knob moves, it is written into the take of that channel, at the place where the take is playing, until you let go. Holding still is written too.
- **The take keeps its length and its place in the bar.** Only a recording with button 1 sets the length.
- The first of the four knobs that moves is the one that is written. For another channel, let go and hold button 2 again.
- **What you hear is what is written.** The output glides to the knob in a few milliseconds and then follows it. When you let go, the take plays on from there.
- If you hold on for more than one round of the loop, the last round stays.
- With LENGTH turned down, only the part that plays is written.
- A channel without a take has nothing to overdub: record one with button 1 first.
- While an external clock is stopped, nothing is written.
- **Undo:** hold button 1 and tap button 2 to get the take back as it was before the overdub. The same again brings the overdub back.
- The light of button 2 blinks while you hold it, and is on while a knob is written. Tapping button 2 does nothing.
- An overdub is part of the take: save it with 3 + 4, like a recording.

## Pairing a CV with a gate (button 3)
A paired CV only takes a new value when its gate goes high, and holds it until the next hit. This goes for takes, live playing and the CV input.

**This is how a CV plays in steps, in sync with a rhythm.** Takes are always recorded smooth; there is no separate switch for stepped takes. A CV that is not paired plays continuously.

1. **Hold button 3.** You are now in pairing mode, for one gate at a time.
2. **Choose the gate** by turning its density knob. Its CVs light up at once.
3. **Turn a CV knob** right to connect it to that gate, left to disconnect it.

The lights at the buttons show the pairing, and nothing else, while you hold button 3:

| Gate | Light | | CV | Light |
|---|---|---|---|---|
| t1, RATE | 1 | | X1, SPREAD | 2 |
| t2, left BIAS | 3 | | X2, right BIAS | 4 |
| t3, JITTER | 5 | | X3, STEPS | 6 |
| | | | Y, DEJA VU | centre |

The lights on the left are the gates, those on the right the CVs, from top to bottom like their knobs.

- The lights at the output jacks can't be used for this: they follow the outputs and the processor can't set them separately. The outputs keep playing.
- Turning knobs in pairing mode changes no density, output or take. Afterwards a knob takes over gradually as you turn it.
- A CV belongs to one gate at most. Connecting it to another gate moves it there.
- The take itself is not changed; disconnect and it plays as recorded.
- Pairings are saved by themselves, about a second after you let go.

## CV variation
![Variation](images/4-variation.png)

- Each channel loosens up until you touch its knob. The take is never overwritten.
- There is no knob for it any more. It is fixed at a middle setting: mostly bending the curve, now and then swapping a beat, building up over about 3 minutes as on Kairos.

## Percussion gates
The three channels are identical. None of them is "the kick": styles are dealt out, and any channel can get any of them.

### Density
![Density](images/6-density.png)

- A pattern is 32 steps, two bars, as on Kairos. The knob runs from silent to every 16th. The two bars are not copies of each other.
- Turning up only adds hits, turning down only removes them. The hits that stay never move.
- **Down and back up gives a new pattern,** because turning up again deals that channel a new style. All the way to zero and back changes the most.

### Groove
![Groove](images/7-groove.png)

- Every channel holds a straight style (four on the floor, offbeats, backbeat) and a syncopated one (3+3+2, clave, pushed backbeat). The groove morphs between the two, at most one hit per channel per bar.
- It always wanders by itself, somewhere between fully straight and fully syncopated.

### Interplay
![Interplay](images/5-interplay.png)

- At any time, at most one pair of channels is linked. The third goes its own way.
- **Together:** one channel lands on all accents of the other, if it has enough hits, and fills in the rest itself.
- **Counter:** the two avoid each other. They only collide when their densities no longer fit in the bar together.
- **Independent:** no link.
- It always wanders by itself through all three, and which pair is linked keeps changing too.

### Evolving, and the centre button
- A new groove, pair and interplay is chosen automatically every 8 bars and morphs in.
- **Hold the centre button for a second and let go** to freeze the gates and the CV variation, and the same again to unfreeze. The light is off while frozen. The density knobs keep working.
- Nothing freezes if you turned a CV knob while holding: that clears a take instead.
- Tapping the centre button does nothing. There is no button for a new groove; turn a density down and up for a new pattern.

## Everything else
- **LENGTH** plays only the first 1 to 16 beats of each CV take, a quarter of a bar to 4 bars. Fully right plays whole takes.
- **Pattern length per gate:** 32 steps unless you shorten it. Hold button 4 and turn a density knob, 1 to 32 steps, like holding the encoder on Kairos.
- **Gate lengths** vary per hit, short, regular or tied, as on Kairos.
- **Button 6** sets the voltage range of the CVs. Hold it and turn a CV knob to set a single channel.
- **Takes always play at the speed of the clock.** There is no setting to play them faster or slower.
- **Clock:** Kairos OUT4 (16ths) into the left CLOCK, Kairos GATE OUT into the right CLOCK as reset. Without a clock it falls back to an internal tempo: hold button 5 and turn LENGTH. Button 5 does nothing else.
- **Lights:** buttons 1 and 2 and the centre light are green only, so recording can't show red.
- **Buttons 3 and 4** do nothing when tapped.
- **Settings are saved by themselves:** pairings, pattern lengths, ranges, tempo and freeze.
- **Takes are saved on request:** hold 3 + 4 for a second. The outputs freeze for a second or two, and all lights flash.
- **Firmware update:** holding button 1 while switching on starts the updater, as on the original.

## Status and tests
The firmware builds with GCC 4.8.3, the compiler of the original. It was first installed on the module on 24 December 2026. The checks below run on this PC, not on the module:

- **All features on a simulated panel:** 24 tests with noisy knobs and an external clock, including random button mashing.
- **Sync:** takes that start and end anywhere in the bar play back at the same place in the bar, within 0.11 V of what was played, also after the tempo of the clock has changed.
- **The finished binary in an emulated processor:** it starts, pairs X1 with t2, and still has that pairing and its takes after a power cycle. X1 changes 2 samples (0.06 ms) before t2 rises. An 8 beat take repeats every 8 beats, at two clock rates. After an overdub it still does, and only the part that was written has changed. A cleared channel stays at its knob.
- **Processor load:** the busiest block, a new scene while knobs are turned, took 12,000 instructions. About 17,500 fit, estimated at 1.5 clock cycles each.
- **The update audio:** the input stage and decoder of the original updater turn all four `.wav` files back into exactly the right firmware. With the long tone this still works when the level ramps, jumps or clips during the tone, as long as it is steady before the data starts.

| Gates, 8 hits per channel in two bars | Firmware |
|---|---|
| Shared hits, together | 59% |
| Shared hits, independent | 36% |
| Shared hits, counter | 0% |
| Density to zero and back | 57% of the hits new |
| Identical pattern after that | 3% of the time |

Run the tests with `firmware/mneme/test/run.sh`. `firmware/tools` has the check of the update audio and the emulator.

## Installing
The files are in `firmware/build`. `firmware/build.sh mneme` builds the firmware again.

1. Install `marbles/marbles-10s-tone.wav`, the unmodified original, first. This shows that updating works on your clone, and it is the way back.
2. Then install `mneme/mneme-10s-tone.wav`.

These files start with 10 seconds of steady tone, so there is time to set the level. The data starts at 0:11. The files without `-10s-tone` hold the same firmware with one second of tone.

1. Connect the audio to the **RATE CV input**, with nothing else playing. Set the RATE knob, which is the input gain, to the middle.
2. Hold button 1 while switching on. Lights 1 and 2 blink in turn.
3. Play the file from the start.
4. **During the tone,** raise the playback volume until the light at button 5 is yellow. Bright green also works. Use the RATE knob if the volume is not enough.
5. **Hands off from 0:09.** Lights 1 and 2 blink faster while the data comes in, and all lights flash green when a part is written. At the end the module restarts by itself.

- **All lights blinking red** means it failed, usually because the level changed during the data. Stop the file, press button 1 and play it again from the start.
- Too loud is safer than too quiet.
- **Calibration stays:** Mneme uses the storage of the original. It has no calibration mode of its own, so calibrate with the original firmware.
- **Main risk:** the clone may differ from the original hardware.

## Decided
- Button 1 records a take and sets its length. Button 2 overdubs: it writes into the take and leaves the length alone.
- The centre button clears CV channels and freezes. It no longer asks for a new groove.
- No switch for smooth or stepped takes. A CV plays in steps when it is paired with a gate.
- Groove and interplay are always automatic, without controls.
- RATE, left BIAS and JITTER are the densities of t1, t2 and t3. SPREAD, right BIAS, STEPS and DEJA VU are X1, X2, X3 and Y. CV variation is fixed.
- Internal tempo is hidden behind button 5.
- No setting for the speed of a take: it was confusing.
- After live play, the output returns to the take.
- No end-of-loop pulse.
- Button 3 pairs CVs with gates, so the pattern length moved to button 4.
- Takes are 1 beat, 2 beats, 1 bar, 2 bars or 4 bars long, not any number of beats. Gate patterns are up to 32 steps.
