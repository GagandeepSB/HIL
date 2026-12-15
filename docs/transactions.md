# Transaction-level SoC experiments

The C++ timeline uses unsigned integer nanoseconds. Advance to the next observation boundary to run all events through that instant. Equal timestamps execute in insertion order, including events added during dispatch. A per-advance budget bounds zero-time loops. Handlers may enqueue work but must not recursively advance the timeline. A value copy checkpoints queued events. Copy the model state with the timeline for replay.

Run `build/soc-events --benchmark` in a Release build to compare stepping every nanosecond with skipping empty time on the same 1,000-event trace spanning 10 ms. Both paths verify timestamps and a checksum. This sparse scheduler microbenchmark excludes setup and is not an end-to-end HIL speedup.

The request link has a bounded FIFO per core and rotates its starting point after each successful grant. A full FIFO rejects a new request without replacing older work. The caller controls destination readiness and the time between grants. Addresses are cache line numbers.
