# Test effectiveness audit

The starting point was the working tree after adding the RV32 runner and analytical CPU matrix. It included uncommitted changes. The committed revision alone does not reproduce this baseline.

The original tests detected 3 of 15 deliberately chosen regressions. The revised tests detected all 15. These cases target suspected blind spots. This sample cannot estimate the fraction of arbitrary defects caught, and passing it does not establish hardware correctness.

| Deliberate change | Before | After | Evidence checked |
|---|---|---|---|
| Subtract instead of add | Detected | Detected | Independent Python arithmetic |
| Preserve PC on reset | Missed | Detected | Successful first load from PC zero, destination, RAM and next PC |
| Skip x3 writeback | Missed | Detected | Dependent read of x3 |
| Double cache line size | Detected | Detected | Boundary and conflict miss counts |
| Share one predictor bit | Missed | Detected | Distinct and aliasing branch PCs |
| Report zero memory data | Missed | Detected | Expected sum-program trace including store and load |
| Accept any trace row | Detected | Detected | Changed, missing and extra rows |
| Substitute fabric load for memory load | Missed | Detected | Different memory and fabric input combinations |
| Double reported IPC | Missed | Detected | Service rate against active IPC |
| Reverse power-off command | Missed | Detected | Bridge action target, order and value |
| Drop NVLink instead of PCIe | Missed | Detected | Per-link counters around fault onset |
| Discard queued messages | Missed | Detected | Drain payloads and latency before, during and after faults |
| Return empty domain results | Missed | Detected | Missing evidence, nominal and critical reset cases |
| Ignore phase pressure | Missed | Detected | Workload ramp, overlap, saturation and recovery |
| Skip Python hardware output | Missed | Detected | Exact mock bridge calls for both profiles |

The current audit adds three more regressions beyond the original comparison. They remove a load-use stall, ignore lifecycle errors and accept incomplete work. The system tests additionally check that trace mismatches propagate into the CPU domain report.

## Repeat the audit

Run `python tools/mutation_audit.py > mutation-results.json` from the repository root with Python 3.9+, CMake and a C++17 compiler. The script copies source and tests to a temporary directory, requires a passing Release build and Python suite, then introduces one change at a time. It checks for the expected failing test or diagnostic. A surviving mutation, changed source anchor, compile error, timeout or unexpected failure fails the audit. Update source anchors when refactoring. CI archives the results.

The ordinary suites also reproduced two defects outside the mutation sample. The Python shutdown path preserved a nonzero torque command, and workload validation accepted an unknown steady-state pressure domain. Both now have regression tests.

## Review boundary

A test that checks an action name cannot establish which value a bridge received. A self-generated trace can establish repeatability while agreeing with a wrong implementation. Keep independent expectations for these contracts and review changes to them alongside the implementation. A contributor able to edit the tests, audit script and workflow can also weaken all three. Independent review or repository protections are needed to enforce that boundary. The audit does not identify who wrote a test or their intent.
