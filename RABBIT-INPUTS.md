# Rabbit Hole · multiple lanes

This test branch starts at Grid R9.1 (`435e68d`). RH still occupies one lane. The pads, model controls and freeze workflow stay in place.

## Try it

1. Play a sustained pad, a sequenced kick and a moving bass line. Choose Rabbit Hole on a spare lane and open **INPUT**.
2. Set the pad to 100 AUDIO. Tap RHYTH on the kick row, then drag down to about 65. Leave kick AUDIO off.
3. Add 35 PITCH from the bass. Solo the RH destination to hear what it contributes. In a mix you can take the pad fader down without losing its send.
4. Press **PAD**. Start at Origin, sweep toward Cloud, and explore the variants. Change the kick sequence and listen for the new phrasing in the material entering RH. Frozen material retains its captured phrasing.
5. Try a second carrier at 40 AUDIO. Capture a snapshot, change the proportions, then capture another. Include the source lanes in a recall if you also want their sounds and sequences restored.

## Controls

Click to switch between off and full. Drag vertically for amounts from 0 to 100. Leave one AUDIO source active. BYPASS clears routing and restores the lane's original voice. Use INPUT to add lanes. GAIN adds 0 to 42 dB in 3 dB steps without changing the recorded branch material. PK shows the post-fader lane peak in dBFS.

| Column | Contribution |
| --- | --- |
| AUDIO | Stereo feed with shared gain compensation as sends add up. Correlated sources can still raise peaks. |
| RHYTH | Note attacks and velocities open the combined input with a tempo-relative decay. At 100 a lane without notes can close the sound completely. |
| PITCH | Resonant emphasis at the last triggered MIDI note while held. It follows note events, so detuning a synth or playing an audio file alone will not change the guide pitch. |
| SHAPE | Follows the lane's pre-insert amplitude envelope, including live audio. |
| TONE | Transfers the changing spectral envelope onto the AUDIO lanes. |
| TAP | PRE takes audio before inserts. POST includes inserts and lane EQ. Both precede the channel fader. |

Guides add no sound of their own. They act on the combined live input before the existing RH process. Multiple guides of one kind are weighted together. RH lanes cannot feed other RH lanes. Motion targets RH INPUT AUDIO, RH INPUT RHYTHM, RH INPUT PITCH RH INPUT SHAPE and RH INPUT TONE adjust the respective overall contributions. Individual sends belong to the snapshot. A glide between two active routings interpolates send amounts.

## Test and rollback

Keep only one app open. Back up the active library's session.json before testing. The builds share a library. Old Grid snapshots open with their original single source. Earlier Grid builds understand only the primary source and can discard the extra sends on resave. Quit this build and reopen the previous Grid app for rollback. To revert the session too, preserve the test session first and restore your backup with both apps closed.

Before a show, verify the audio device at the target buffer size, physical Grid control response, automation and snapshot changes with several busy sources, and freeze/branch recall after restarting.

Offline checks include the app's `--gridcheck`, `tests/rabbit-dsp.cpp` and `tests/rabbit-inputs.cpp`. Compile each standalone test separately with a C++17 compiler, with assertions enabled.
