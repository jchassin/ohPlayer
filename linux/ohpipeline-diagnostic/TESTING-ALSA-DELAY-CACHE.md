# ABA-ALSA-001 — PREPARED delay cache A/B test

## Objective

Test one hypothesis only: reporting the last nonzero ALSA delay measured by a
`RUNNING` query when a `PREPARED` query returns zero keeps `VariableDelayRight`
and `PhaseAdjuster` on comparable delay references across a format change.

This is a revocable diagnostic experiment, not a proven fix. The normal binary
must retain the existing behavior. Internal `PhaseAdjuster` error and reservoir
occupancy are not measurements of absolute DS-to-ohPlayer acoustic offset.

## Build and identity checks

Build both binaries from the same ohPlayer commit:

```bash
cd linux
make
make diagnostic
make test-diagnostic
```

On a host with `g++` but without the target toolchain, the policy unit test can
be run separately:

```bash
make test-diagnostic CXX=g++
```

Verify which binary contains the experimental path:

```bash
strings raspbian/openhome-player | grep -F 'DIAG DriverAlsa: delay cache'
strings raspbian/openhome-player-diagnostic | grep -F 'DIAG DriverAlsa: delay cache'
```

The first command must produce no output. The second must print the diagnostic
format string. Also verify that the diagnostic link uses
`raspbian/diagnostic/objs/DriverAlsa.o`, not `raspbian/objs/DriverAlsa.o`.

## Configuration and material

- Keep the existing multicast configuration and buffer settings unchanged
  between A and B. Do not tune buffers during this test.
- Use the same two 2-channel, 24-bit FLAC selections at 44100 and 48000 Hz for
  both runs. A selection with regular metronome clicks is preferred.
- Allow at least 20 seconds of stable playback before and after each transition.
- Record the DS and ohPlayer outputs simultaneously on two channels of the same
  recorder and clock. Estimate the offset from the recorded clicks, for example
  by cross-correlation. If simultaneous recording is unavailable, label the
  result as perception-only and do not treat it as merge validation.

## A/B procedure

A is the normal binary. B is the diagnostic binary from the same commit. The
diagnostic's ohPipeline overrides are logging-only; the ALSA cache is the only
intended behavior difference. Do not change any other setting between runs.

1. **Run A:** play 44100 Hz, mark `A-T1 44100->48000`, play 48000 Hz, mark
   `A-T2 48000->44100`, then play 44100 Hz. Do not use pause/play to correct the
   offset during the measurement. Record the measured offset after each
   transition and any cutoff or restart.
2. **Run B:** repeat the identical sequence with the diagnostic binary, marking
   `B-T1` and `B-T2`. Keep the recorder settings and playback levels unchanged.
3. Compare A and B at the same transitions. One matched pair is sufficient to
   decide whether the hypothesis deserves further work. Before any merge,
   repeat at least three transitions in each direction and include a DS
   pause/resume cycle.
4. Only after the B offset measurements are complete, an optional ohPlayer
   stop/play may be performed as a separate check that session reset still
   works. Label it separately; never use it to erase an offset before scoring
   the preceding transition.

## Log checks

For B, a cache hit during reconfiguration has this form:

```text
DIAG DriverAlsa: delay cache state=2 actual=0 cached=N reported=N ...
```

`N` must be nonzero and `reported` must equal `cached`. State `3` is `RUNNING`;
a nonzero actual delay there replaces the cached value. State `2` is
`PREPARED`. An initial `PREPARED` query with no history may legitimately report
`cached=0 reported=0`.

Retain the ordered `DIAG DriverAlsa: delay cache`,
`DriverAlsa: delay report`, `DIAG VariableDelayRight`,
`DIAG PhaseAdjuster::TryCalculateDelay`, `DriverAlsa: configured ALSA`, and
`Songcast: audio interval` lines. A smaller displayed `PhaseAdjuster` error is
supporting evidence only; it is not success by itself.

## Decision criteria

Continue evaluating the patch only if B reduces or removes the measured acoustic
offset in both transition directions without a pause/play correction and without
introducing any of the following:

- `StartFlywheelRamp`, `NotifyStarving`, `ReaderError`, or `starving=1`;
- unintended `RESET` or repeated `SendJoin`;
- a new ALSA XRUN, audible cutoff, or added silence on a healthy gapless
  transition;
- multiroom lag beyond the sender's 150 ms target.

Reject this cache as a fix if the log divergence improves but the measured
offset persists. Do not respond by increasing buffers or adding more silence.
Likewise, reject it if it improves the offset only by introducing starvation or
unstable restart behavior.

Raw logs can contain credentials, signed URLs, private metadata, or network
endpoints. Keep them local and share only redacted technical extracts.
