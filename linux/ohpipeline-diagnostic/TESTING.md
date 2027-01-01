# DIAG-PCM-001 — packet accounting and delay snapshots

## Objective

Determine whether the residual between `PhaseAdjuster::iTrackedJiffies` and
`VariableDelayRight` is a packet-boundary or silence-accounting effect, and record
the order in which ALSA delay snapshots are used during format changes.

This is a diagnostic test, not a structural fix and not a direct measurement of
absolute DS-to-ohPlayer acoustic offset.

## Setup

- Build and run the latest `openhome-player-diagnostic` binary with the usual
  ohPlayer options. The normal binary is not needed for this test.
- Keep the current configuration unchanged during the test:
  `Pipeline.StarvationRamperMinSize=6773760` (120 ms) and
  `Pipeline.AlsaBufferUs=22052` (22.052 ms). The sender target remains 150 ms.
- Use 2-channel, 24-bit FLAC material at both 44100 and 48000 Hz. Each selection
  should play for at least 30 seconds so that stable audio exists on both sides
  of every transition.
- Capture ohPlayer and, when available, the DS debug log separately. Note the
  wall-clock time and direction of every manual action in a separate test note.
- The new `Update`, PCM, and silence traces are intentionally verbose. Keep each
  capture bounded; do not use this build for an unattended long-duration soak test.

## Procedure

1. Start the diagnostic receiver and both captures. Play the 44100 Hz selection
   for 10 seconds. Confirm that both of these lines appear before continuing:
   `DIAG PhaseAdjuster::Update` and
   `DIAG PhaseAdjuster::ProcessMsg(MsgAudioPcm)`. If either is absent, stop:
   the wrong binary or log configuration is being used. When silence is generated,
   also confirm `DIAG PhaseAdjuster::ProcessMsg(MsgSilence)`; absence of silence
   during healthy stable playback is not itself a failure.
2. Mark `T1: 44100 -> 48000`, start the 48000 Hz selection, and record at least
   10 seconds after the first new-format PCM packet.
3. Mark `T2: 48000 -> 44100`, return to the 44100 Hz selection, and record at
   least 10 seconds after the first new-format PCM packet.
4. Repeat T1 and T2 at least three times in each direction, with 5–10 seconds
   of stable playback between transitions. Do not change buffer settings between
   repetitions.
5. During stable 44100 Hz playback, mark `R1`, pause the DS sender for 5 seconds,
   then resume it. Record until new PCM has arrived and at least 10 seconds of
   post-resume occupancy are present. Repeat as `R2` during stable 48000 Hz
   playback. A capture ending at `OHU: Joined` is incomplete.
6. Stop the captures only after the post-resume audio and occupancy have been
   recorded. Preserve the original logs locally and create redacted extracts for
   analysis.

## What to extract and check

For every transition and resume, retain the following lines and their order:

- `DIAG PhaseAdjuster::Update`: `delta`, `before`, `after`, `state`, `delay`,
  and `total`.
- `DIAG PhaseAdjuster::ProcessMsg(MsgAudioPcm)`: `jiffies`, `trackOffset`,
  `observer`, `tracked`, `state`, and `rate`.
- `DIAG PhaseAdjuster::ProcessMsg(MsgSilence)`: `jiffies`, `observer`, `tracked`,
  `state`, and `rate`. `MsgSilence` has no `trackOffset`.
- `DIAG PhaseAdjuster::TryCalculateDelay`, `MsgDelay`, `MsgDecodedStream`,
  `MsgDrain`, and `AdjustAudio`.
- `DIAG VariableDelayRight` and the existing `VariableDelayRight::ProcessMsg`.
- `DriverAlsa: delay` and `DriverAlsa: configured ALSA`, especially `handleRate`,
  ALSA `state`, `frames`, and `jiffies`.
- `Songcast: audio interval`, `Pipeline utilisation`, `PreDriver: silence`,
  `OHU: Sender Halted`, `OHU: Joined`, `RESET`, and `SendJoin`.

Checks for the analysis:

1. For each `Update`, `after` should equal `before + delta`, except when the
   existing negative-value clamp or a drain reset changes the value to zero.
2. Within one unchanged stream, the next PCM `trackOffset` should normally equal
   the previous offset plus the previous packet's `jiffies`. Mark format changes,
   drains, and joins as boundaries instead of treating their discontinuities as
   packet loss.
3. Compare `Update.delta` with both PCM and `MsgSilence` `jiffies` and `observer`.
   Account for silence explicitly: 112640 jiffies at 44100 Hz and 112896 jiffies
   at 48000 Hz are both 2 ms. Do not expect every `Update` to have a PCM line.
   Look specifically for a packet-sized residual: at 44100 Hz, 221 samples are
   282880 jiffies (5.011338 ms); at 48000 Hz, 240 samples are 282240 jiffies
   (5 ms).
4. Record whether `tracked - VariableDelayRight.remaining` matches one such
   packet or a silence interval, and whether it changes at the same time as
   `observer` or `trackOffset`.
5. Write down the exact order of the ALSA reconfiguration, `VariableDelayRight`
   calculation, and `PhaseAdjuster::TryCalculateDelay`. Do not replace
   `TotalJiffies` with `RemainingJiffies` merely to make the displayed error
   smaller; that distinction is intentional and needs separate evaluation.
6. Report any `StartFlywheelRamp`, `NotifyStarving`, `ReaderError`, `starving=1`,
   or unintended `RESET`/`SendJoin`. A pause-induced reset with `starving=0` is a
   separate, expected case and must be labelled as such.

A successful diagnostic capture contains both transition directions, at least
three repetitions of each, complete post-resume audio, and enough packet, silence,
and delta lines to perform the comparisons above. Audible cutoff or perceived
offset must be recorded separately; internal error and reservoir occupancy are not
absolute output-offset measurements. Use a metronome or simultaneous recording if that
offset must be quantified.

## Redacted extract commands

Run these only to create local analysis extracts, then inspect them before
sharing:

```bash
grep -E 'DIAG |Songcast: audio interval|DriverAlsa: (delay|configured ALSA)|PhaseAdjuster:|VariableDelayRight|Pipeline utilisation|PreDriver: silence|StartFlywheelRamp|NotifyStarving|ReaderError|RESET|SendJoin|OHU: (Sender Halted|Joined)' ohp.log > ohp-diagnostic.txt

grep -E 'DriverAudioOutput processed MsgDecodedStream|PipelineManager::(Pause|Play)|Pipeline state change|PreDriver: silence' majik-log.log > majik-diagnostic.txt
```

Raw logs can contain Qobuz credentials, signed URLs, or other private metadata.
Never publish them unredacted.
