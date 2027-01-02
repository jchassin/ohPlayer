# PCM gap regression test

## Objective

Reproduce the approximately 100 ms real-PCM occupancy deficit without changing
production code. The test defines the behavior required from a later fix:

- do not release real PCM while the reservoir is 100 ms below its target;
- produce controlled output while rebuffering rather than blocking indefinitely;
- resume real PCM when the missing audio arrives;
- allow `MsgDrain` and `MsgHalt` to interrupt rebuffering;
- add no silence to a healthy gapless transition;
- preserve the existing positive-drop and starvation-ramp tests.

This is an internal buffering test. It does not measure absolute DS-to-ohPlayer
acoustic offset and does not by itself prove the audible root cause.

## Source and isolation

The local suite is copied from `openhome/ohPipeline` tag
`ohMediaPlayer_1.174.1272`, commit
`7742d43128697affa7ee7e1764114be996f9bf29`. The upstream checkout is read-only.

The test binary links the original packaged `libohPipeline.a`, not the modified
copy at `raspbian/diagnostic/lib/libohPipeline.a` used by
`openhome-player-diagnostic`. Only `TestStarvationRamper.cpp.123.o` is replaced
in a copy of `libohMediaPlayerTestUtils.a`. The archive rule checks that this
member occurs exactly once and that all 73 archive member names remain
unchanged. The source archive is never modified and `--allow-multiple-definition`
is not used.

The normal ohPlayer target, objects, libraries, and binary are unchanged.

## Build and run on the target

From the repository root, after `./fetch_deps.sh`:

```bash
cd linux
make raspbian/diagnostic/test-starvation-ramper
make test-starvation-ramper
```

The binary is `raspbian/diagnostic/test-starvation-ramper`. The phony target runs
it under `timeout 60s`. `DIAG_SR_TEST_RUNNER` can prefix the binary with an
external runner such as QEMU.

Remove all diagnostic objects, archives, and binaries with:

```bash
make clean-diagnostic
```

## Exact scenarios

All PCM packets contain 5 ms at 48000 Hz, 16-bit, 2 channels: 960 bytes and
282240 jiffies. The target is 105 ms, or 5927040 jiffies. `Jiffies::kPerMs` is
56448.

| Test | Initial real PCM | Required behavior |
|---|---:|---|
| `TestPcmGapRebuffersToTarget` | 5 ms | Exactly 100 ms deficit. Controlled output is required within 100 ms at each step. Twenty more 5 ms packets are supplied. No real PCM may be released before 105 ms has been supplied; the next real PCM then resumes. |
| `TestPcmGapDrainInterruptsRebuffer` | 5 ms | After controlled rebuffering starts, inject `MsgDrain`. It must arrive within the bounded polling window without premature real PCM. |
| `TestPcmGapHaltInterruptsRebuffer` | 5 ms | After controlled rebuffering starts, inject `MsgHalt`. It must arrive within the bounded polling window without premature real PCM. |
| `TestHealthyGaplessHasNoAddedSilence` | 105 ms | All 21 packets must be released as real PCM, with no `MsgSilence`, and the accumulated real PCM must equal 105 ms. |

Tests 1–17 are the unchanged upstream suite, including positive-drop,
starvation, drain, flush, sample-rate, and DSD ramp coverage.

`MsgDelay(105 ms)` does not currently establish a minimum occupancy:
`StarvationRamper::ProcessMsgIn(MsgDelay)` uses the value as a capacity, with a
140 ms floor. On the current code, the first PCM changes `Starting` to `Running`
and is released immediately. The existing `WaitForOccupancy()` mechanism is not
automatically applied to this deficit; its `PhaseAdjuster` callers use the
animator buffer value, which is zero for this ALSA configuration.

## Bounded execution and cleanup

Each asynchronous downstream `Pull` uses `Semaphore::TryWait`, normally with a
100 ms timeout. Interrupt scenarios poll for at most 20 intervals of 50 ms.
Timeout cleanup injects `Halt` and `Quit` and allows one second for the blocked
`Pull` to return. Teardown aborts explicitly if an asynchronous pull remains
alive, and the Make target has an outer 60-second timeout. Exit status 124 means
the outer timeout expired; it is not a passing result.

The suite resets the PCM buffer to 960 bytes in every `Setup`, because the
upstream sample-rate test changes its size. Silence and Halt allocator counts
are raised to 128 and 8 so the new scenarios cannot fail from artificial
allocator exhaustion.

## Verified result on the current code

The AArch64 binary was compiled and linked against the packaged
`ohMediaPlayer_1.174.1272` libraries, then executed under QEMU. The observed
result was:

```text
Test 18: TestPcmGapRebuffersToTarget
PcmGap: premature PCM target=5927040 supplied=282240 deficit=5644800 jiffies (105/5/100 ms)

Test 19: TestPcmGapDrainInterruptsRebuffer
PcmGap interrupt: premature PCM target=5927040 supplied=282240 deficit=5644800 jiffies

Test 20: TestPcmGapHaltInterruptsRebuffer
PcmGap interrupt: premature PCM target=5927040 supplied=282240 deficit=5644800 jiffies

Test 21: TestHealthyGaplessHasNoAddedSilence ... passed

8555 of 8558 tests passed.
3 of 8558 tests failed.
```

The process exited with status 1, not 124. The framework's counts are assertion
counts across the 21 test cases. The three failures are the intended
reproduction. The Drain/Halt scenarios stop at the same premature-PCM guard on
current code; their interruption assertions become reachable once controlled
rebuffering exists.

A later production fix is accepted by this test only when all 21 test cases pass
and the process exits with status 0. Any production change is separate from this
test-only commit and needs its own review. QEMU validates the state machine and
bounded cleanup, not real-time ALSA behavior, audible offset, or multiroom
synchronization.
