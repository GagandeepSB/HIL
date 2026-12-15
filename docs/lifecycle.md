# Silicon validation evidence

The software tests check the implementation of the simulator and validator. The lifecycle command checks supplied evidence from a particular run. Passing CI does not qualify a chip. No lab instrument, RTL simulator or system is controlled by this command.

Run these examples from the repository root. In a release archive use `python lifecycle.py`, the platform-specific CPU executable and `lifecycle/` for the fixtures.

```sh
python src/lifecycle.py pre-silicon --plan
python src/lifecycle.py post-silicon --template > board.json
python src/lifecycle.py platform --fixture --evidence examples/lifecycle/platform.json
```

## Collecting a run

Select a phase, print its plan and export its template. Supply a target identifier (RTL revision, board stepping or system build), a unique run ID and measurements from the same run. An adapter must collect all domains. Use the declared source for each phase. The command checks the source label but cannot authenticate it. Retain raw traces and collection records separately.

Each scenario compares the number of attempted operations with verified completions, requires a minimum sample count and checks an independent error counter. Some require an additional measurement within inclusive limits or an ordered event list **per attempt**. For these scenarios, record an array of arrays under `events` with the exact milestones from the plan. Normalize away unrelated events during collection. Counters must be nonnegative integers. Missing fields, unrecognized measurements and incomplete work cannot pass. The checked-in limits are illustrative project defaults. Review and calibrate them against the target specification before using results for sign-off.

| Domain | Pre-silicon • RTL | Post-silicon • board | Platform • integrated system |
|---|---|---|---|
| CPU | Retirement lockstep | Boot and signatures per core | Scheduler progress and queue delay |
| HSIO | NAK replay | Lane training and eye margin | PCIe resume and I/O |
| Memory | Address aliasing | Cold DRAM training | Mixed traffic integrity |
| Concurrency | DMA grants | Interrupt storm | CPU/GPU/DMA overlap |
| RAS | Poison containment | Correctable ECC injection | OS error delivery and persistence |
| Ubox | Strap latching | Fuse readback | Configuration restore |
| HIOP | Doorbell routing | Mailbox response | Driver ownership handoff |
| Coherency | Snoop invalidation | Core handoff | CPU/DMA sharing |
| Firmware | ROM handoff | Watchdog recovery | Update rollback |
| Mesh (`fabric`) | Credit return | Route reachability | QoS progress |
| Power management | Isolation order | DVFS and droop | System suspend |
| Reset | Release order | Retention | OS reboot |
| Accelerator | Fence ordering | Known-answer kernels | Preemption |
| Security | Access control | Boot rejection | Device isolation |
| PnP | Idle gating | Wake latency | Thermal soak |
| Emulation | Transactor order | Prototype correlation | Workload replay |
| Telemetry | Assertion capture | Clock correlation | Crash evidence |

Run the following with collected data. The pre-silicon CPU check additionally requires the RV32 program and normalized DUT retirement trace described in the architecture guide. The trace must end at EBREAK and match the reference including the claimed retirement count. Use a trusted local checker executable. Other domains consume summaries, so correct instrumentation remains the responsibility of the collector.

```sh
python src/lifecycle.py pre-silicon --evidence rtl.json --cpu-runner build/hil-cpu --program test.hex --trace rtl.csv
python src/lifecycle.py post-silicon --evidence board.json
python src/lifecycle.py platform --evidence system.json
```

The report includes target, run ID, source, observed measurements and per-domain errors. Exit 0 means the requested check succeeded, 1 means invalid input or checker error and 2 means failed checks. The supplied synthetic examples require `--fixture`, always use source `fixture` and yield `fixture-pass` or `fixture-fail`. They exercise the software only. The validator cannot establish silicon accuracy or replace formal verification, full-chip regressions or lab testing.

For per-operation deadlines and independent result signatures see [qualification campaigns](campaigns.md).
