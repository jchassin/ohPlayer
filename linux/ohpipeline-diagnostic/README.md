# Temporary ohPipeline diagnostic override

The production diagnostic copies come from `openhome/ohPipeline` tag
`ohMediaPlayer_1.174.1272`, commit
`7742d43128697affa7ee7e1764114be996f9bf29`:

- `PhaseAdjuster.cpp`
- `VariableDelay.cpp`

These copies add `DIAG` log messages and read-only snapshots for those messages.
They do not change delay calculations, state transitions, buffer sizes, or the
normal ohPlayer binary.

`tests/TestStarvationRamper.cpp` is a local copy of the upstream test suite from
the same revision, with bounded PCM-gap regression scenarios added.
`tests/TestStarvationRamperMain.cpp` is unchanged. Neither test file is linked
into ohPlayer or used to replace production code. The upstream license notices
are retained in this directory.

The diagnostic binary also substitutes a separately compiled `DriverAlsa.o`.
With `OHPLAYER_DIAG_ALSA_PREPARED_DELAY_CACHE`, a `PREPARED` query that returns
zero reports the last nonzero delay measured by a `RUNNING` query instead. This
is a behavior-changing, revocable A/B experiment. The on-device comparison did
not correct the audible offset, so it is rejected as a fix and retained only as
diagnostic history. The normal object and binary do not define the macro and
retain the existing zero-delay behavior. The atomic cache is only updated by
nonzero `RUNNING` query results; other states pass through their actual measured
value.

## Build

From the repository root, after fetching the normal dependencies:

```bash
./fetch_deps.sh
cd linux
make
make diagnostic
make test-diagnostic
```

On a host with `g++` but without the target toolchain, run only the policy unit
test with `make test-diagnostic CXX=g++`.

The normal build remains `raspbian/openhome-player`. The diagnostic build writes
`raspbian/openhome-player-diagnostic` and uses a separate object directory and a
copy of `libohPipeline.a` under `raspbian/diagnostic/`. Its link replaces
`raspbian/objs/DriverAlsa.o` with `raspbian/diagnostic/objs/DriverAlsa.o`; the
normal link is unchanged.

The diagnostic archive rule deletes the original `PhaseAdjuster.cpp.89.o` and
`VariableDelay.cpp.89.o` members from the copy, adds the locally compiled objects
with those exact member names, rebuilds the archive index, and checks that each
member occurs exactly once. It does not use `--allow-multiple-definition` and
never modifies the dependency archive.

## PCM gap regression test

`make test-starvation-ramper` builds and runs a separate AArch64 test binary
against the original packaged `libohPipeline.a`. It replaces only
`TestStarvationRamper.cpp.123.o` in a copy of `libohMediaPlayerTestUtils.a` and
wraps execution in `timeout 60s`.

On the current production code, the expected result is test-binary exit status 1
(`make` reports `Error 1`) with three intentional failures: each deficit scenario
reports a 105 ms target, 5 ms of supplied PCM, and a 100 ms deficit. The healthy
gapless scenario and all 17 upstream test cases pass. The verified QEMU result was
8555 of 8558 assertions passing, with no timeout. See
[`TESTING-STARVATION-RAMPER.md`](TESTING-STARVATION-RAMPER.md) for the exact
scenarios, bounded cleanup, archive checks, and acceptance criteria for a later
fix.

The diagnostic objects use C++11, `DEFINE_TRACE` (required for `LOG` output), and
the visibility/exception/PIC flags matching the packaged ohPipeline objects. Use
the same AArch64 toolchain and dependency package as the normal build. `CXX`, `AR`, and `DIAG_CFLAGS` can be overridden on
the make command line if the target toolchain requires it.

Remove only the diagnostic artifacts with:

```bash
make clean-diagnostic
```

## Checks and capture

The original and diagnostic archive member lists should be identical:

```bash
comm -3 \
  <(ar t ../dependencies/aarch64-scarthgap-linux/ohMediaPlayer/lib/libohPipeline.a | sort) \
  <(ar t raspbian/diagnostic/lib/libohPipeline.a | sort)
ar t raspbian/diagnostic/lib/libohPipeline.a | grep -E '^(PhaseAdjuster|VariableDelay)\.cpp\.89\.o$'
```

The `comm` command should produce no output, and the `grep` command should print
exactly two lines. Run several 44.1/48 kHz transitions and DS pause/resume cycles
with the diagnostic binary. Useful log lines include `DIAG`, `Pipeline buffers`,
`Songcast: audio interval`, `PhaseAdjuster`, `VariableDelayRight`,
`DriverAlsa: delay`, `DriverAlsa: configured ALSA`, `Pipeline utilisation`,
`StartFlywheelRamp`, `NotifyStarving`, `ReaderError`, `RESET`, `SendJoin`, and
`OHU: Sender Halted`/`OHU: Joined`.

Silence diagnostics distinguish message creation from message observation:

- `DIAG VariableDelayBase::DoPull cause=delay-adjustment` records silence created
  for a delay adjustment, including `requested` versus rounded `actual` size,
  `adjustmentBefore`/`adjustmentAfter`, target `delay`, `status`, `observer`, and
  `rate`. It is logged after the existing adjustment subtraction and before any
  resulting status change.
- `DIAG PhaseAdjuster::AdjustAudio cause=negative-error` records silence created
  by the negative-error branch and returned directly downstream. It need not produce
  a `ProcessMsg(MsgSilence)` line.
- `DIAG PhaseAdjuster::ProcessMsg(MsgSilence)` records only silence entering
  `PhaseAdjuster`; its absence does not prove that no silence was created.

These logs are for diagnosing delay-reference and event-ordering differences;
they do not directly measure absolute DS-to-ohPlayer output offset. The
`PhaseAdjuster::Update`, PCM packet, and silence traces are intentionally verbose;
use the bounded procedure in [`TESTING.md`](TESTING.md) rather than a long soak capture.
Raw logs can contain credentials or signed URLs, so redact them before sharing.

For the ALSA cache experiment, follow
[`TESTING-ALSA-DELAY-CACHE.md`](TESTING-ALSA-DELAY-CACHE.md). Its A/B procedure
compares the normal and diagnostic binaries from the same commit and requires an
acoustic measurement, not merely a smaller internal error. Reject the cache if
the measured offset persists or if starvation, restart, XRUN, or added-silence
behavior regresses.
