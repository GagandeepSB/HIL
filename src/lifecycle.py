"""Validate one phase of SoC evidence. Limits are project examples, not device specifications."""
import argparse
from dataclasses import asdict, dataclass
import json
import math
from pathlib import Path
import subprocess
import sys


SOURCES = {"pre-silicon": "rtl", "post-silicon": "board", "platform": "system"}


@dataclass(frozen=True)
class Case:
    scenario: str
    attempted: str
    completed: str
    errors: str
    minimum: int = 1
    # Optional physical/performance measurement with inclusive bounds.
    metric: str = ""
    low: float = 0
    high: float = 0
    sequence: tuple = ()


# Each case requires evidence that the stimulus happened, all requested work
# completed, and an independent error observable remained clear.
CASES = {
    "pre-silicon": {
        "cpu": Case("retirement-lockstep", "reference_commits", "rtl_commits", "commit_mismatches", 16),
        "hsio": Case("replay-buffer", "nak_injections", "successful_replays", "duplicate_completions"),
        "memory": Case("address-decode", "addresses_written", "addresses_verified", "alias_errors", 256),
        "concurrency": Case("dma-arbitration", "concurrent_requests", "grants", "starved_agents", 2,
                            "active_masters", 2, 64),
        "ras": Case("poison-containment", "poison_injections", "contained_poison", "silent_corruptions"),
        "ubox": Case("strap-latching", "strap_vectors", "matched_latches", "reserved_bit_changes", 2),
        "hiop": Case("doorbell-routing", "doorbells", "matching_completions", "misrouted_interrupts"),
        "coherency": Case("snoop-invalidation", "dirty_shares", "observed_invalidations", "stale_reads"),
        "firmware": Case("rom-handoff", "boot_vectors", "firmware_entries", "bad_entry_points",
                         sequence=("reset", "rom", "verified", "handoff")),
        "fabric": Case("mesh-credit-return", "credits_consumed", "credits_returned", "deadlocks", 2),
        "power-management": Case("power-isolation", "power_downs", "isolated_domains", "unknown_outputs",
                                 sequence=("quiesce", "isolate", "power_off")),
        "reset": Case("reset-order", "reset_assertions", "ordered_releases", "early_releases",
                      sequence=("assert", "clock_stable", "release")),
        "accelerator": Case("fence-order", "commands", "matching_fences", "early_fences"),
        "security": Case("access-control", "forbidden_transactions", "blocked_transactions", "data_leaks"),
        "pnp": Case("idle-gating", "idle_windows", "gated_windows", "spurious_wakes"),
        "emulation": Case("transactor-order", "transactions_sent", "transactions_seen", "ordering_errors"),
        "telemetry": Case("assertion-capture", "trigger_pulses", "captured_triggers", "trace_gaps"),
    },
    "post-silicon": {
        "cpu": Case("core-bringup", "enabled_cores", "signature_matches", "unexpected_traps",
                    sequence=("reset", "first_fetch", "signature")),
        "hsio": Case("lane-training", "lanes_enabled", "lanes_trained", "link_flaps", 1,
                     "min_eye_margin_mv", 25, 400),
        "memory": Case("dram-training", "cold_boots", "training_passes", "uncorrectable_ecc", 2),
        "concurrency": Case("interrupt-stress", "interrupts_sent", "interrupts_serviced", "missed_deadlines",
                            100, "max_irq_latency_us", 0, 250),
        "ras": Case("correctable-ecc", "single_bit_injections", "corrected_reads", "uncorrectable_ecc",
                    1, "max_ras_interrupt_us", 0, 400),
        "ubox": Case("fuse-readback", "fuse_words_expected", "fuse_words_matched", "crc_errors"),
        "hiop": Case("mailbox-roundtrip", "mailbox_requests", "valid_replies", "timeouts",
                     1, "max_doorbell_us", 0, 180),
        "coherency": Case("cache-line-handoff", "core_handoffs", "verified_lines", "stale_lines", 2),
        "firmware": Case("watchdog-restart", "forced_timeouts", "heartbeat_recoveries", "reset_loops",
                         1, "max_heartbeat_ms", 0, 95, ("heartbeat", "timeout", "restart", "heartbeat")),
        "fabric": Case("mesh-route-walk", "routes_expected", "routes_reached", "decode_errors",
                       2, "max_noc_latency_ns", 0, 220),
        "power-management": Case("dvfs-transition", "opp_changes", "locked_opps", "pll_unlocks",
                                 2, "max_rail_droop_mv", 0, 65),
        "reset": Case("warm-retention", "warm_resets", "retained_signatures", "unexpected_resets",
                      2, "max_release_skew_ns", 0, 50),
        "accelerator": Case("known-answer-kernel", "kernel_launches", "matching_digests", "mmu_faults"),
        "security": Case("boot-rejection", "invalid_images", "rejected_images", "unauthorized_entries"),
        "pnp": Case("idle-resume", "idle_entries", "successful_wakes", "wake_timeouts",
                    2, "max_wake_us", 0, 1200),
        "emulation": Case("prototype-correlation", "reference_vectors", "silicon_matches", "trace_drops"),
        "telemetry": Case("timestamp-correlation", "sync_pulses", "paired_samples", "lost_samples",
                          2, "max_abs_skew_us", 0, 50),
    },
    "platform": {
        "cpu": Case("scheduler-progress", "threads_started", "threads_completed", "deadline_misses",
                    2, "max_run_queue_ms", 0, 10),
        "hsio": Case("pcie-resume-io", "io_submissions", "verified_completions", "fatal_link_errors",
                     sequence=("suspend", "resume", "enumerate", "io_complete")),
        "memory": Case("mixed-memory-traffic", "buffers_submitted", "verified_buffers", "data_mismatches",
                       2, "sustained_bandwidth_gbps", 20, 1900),
        "concurrency": Case("cpu-gpu-dma-overlap", "jobs_submitted", "jobs_completed", "deadline_misses",
                            3, "peak_simultaneous_agents", 3, 64),
        "ras": Case("os-error-delivery", "reported_faults", "matched_os_records", "lost_dumps",
                    sequence=("fault", "notify", "persist", "recover")),
        "ubox": Case("resume-config-restore", "saved_registers", "restored_registers", "ownership_errors"),
        "hiop": Case("driver-handoff", "driver_binds", "ownership_acks", "lost_msi",
                     sequence=("firmware_release", "driver_claim", "interrupt")),
        "coherency": Case("cpu-device-sharing", "dma_writes", "cpu_verified_reads", "stale_reads"),
        "firmware": Case("update-recovery", "failed_update_trials", "successful_rollbacks", "boot_failures",
                         sequence=("update", "reject", "rollback", "ready")),
        "fabric": Case("mesh-qos-contention", "qos_classes", "classes_making_progress", "starvation_events", 2),
        "power-management": Case("system-suspend", "suspend_requests", "resume_completions", "device_losses",
                                 sequence=("suspend", "low_power", "resume", "devices_ready")),
        "reset": Case("system-reboot", "reboot_requests", "os_ready_events", "missing_devices", 2),
        "accelerator": Case("driver-preemption", "preempt_requests", "resumed_contexts", "queue_timeouts",
                            2, "max_preemption_us", 0, 1200),
        "security": Case("device-isolation", "cross_tenant_attempts", "denied_accesses", "isolation_failures"),
        "pnp": Case("thermal-soak", "workload_windows", "completed_windows", "thermal_shutdowns",
                    10, "sustained_perf_drop_pct", 0, 12),
        "emulation": Case("workload-replay", "golden_checkpoints", "system_matches", "ordering_errors", 2),
        "telemetry": Case("crash-evidence", "crash_triggers", "complete_bundles", "overruns",
                          sequence=("pretrigger", "fault", "posttrigger", "flush")),
    },
}


def template(phase):
    domains = {}
    for name, case in CASES[phase].items():
        fields = {case.attempted: None, case.completed: None, case.errors: None}
        if case.metric:
            fields[case.metric] = None
        if case.sequence:
            fields["events"] = []
        domains[name] = fields
    return {"phase": phase, "source": SOURCES[phase], "target": "", "run_id": "", "domains": domains}


def evaluate(case, evidence):
    if not isinstance(evidence, dict):
        return ["missing domain evidence"]
    errors = []
    counts = (case.attempted, case.completed, case.errors)
    expected = set(counts)
    if case.metric:
        expected.add(case.metric)
    if case.sequence:
        expected.add("events")
    if evidence.keys() - expected:
        errors.append("unexpected measurements: " + ", ".join(sorted(evidence.keys() - expected)))
    if any(type(evidence.get(key)) is not int or evidence[key] < 0 for key in counts):
        errors.append("expected nonnegative integer counters: " + ", ".join(counts))
    else:
        if evidence[case.attempted] < case.minimum:
            errors.append(f"{case.attempted} below {case.minimum}")
        if evidence[case.completed] != evidence[case.attempted]:
            errors.append(f"{case.completed} differs from {case.attempted}")
        if evidence[case.errors] != 0:
            errors.append(f"{case.errors} must be zero")
    if case.metric:
        value = evidence.get(case.metric)
        count_metric = case.metric in ("active_masters", "peak_simultaneous_agents")
        if (type(value) not in (int, float) or not case.low <= value <= case.high or
                not math.isfinite(value) or (count_metric and type(value) is not int)):
            errors.append(f"{case.metric} outside [{case.low}, {case.high}]")
        elif count_metric and type(evidence.get(case.attempted)) is int and value > evidence[case.attempted]:
            errors.append("more active agents than submitted work")
    if case.sequence:
        events = evidence.get("events")
        if (not isinstance(events, list) or len(events) != evidence.get(case.attempted) or
                any(trial != list(case.sequence) for trial in events)):
            errors.append("expected one ordered event list per attempt: " + ", ".join(case.sequence))
    return errors


def compare_trace(runner, program, trace):
    """Only the operator may specify the executable, never the input JSON."""
    result = subprocess.run([runner.resolve(), program.resolve(), "--check", trace.resolve()],
                            capture_output=True, text=True, timeout=30)
    if result.returncode not in (0, 2):
        raise ValueError("trace checker failed: " + result.stderr.strip())
    if result.returncode:
        return {"error": result.stderr.strip() or "CPU trace rejected"}
    # The normalized reference contains a header, retired instructions and EBREAK.
    lines = result.stdout.splitlines()
    if len(lines) < 3 or not lines[-1].endswith(",breakpoint"):
        raise ValueError("incomplete CPU checker output")
    return {"retired": len(lines) - 2}


def validate(phase, capture, fixture=False, comparison=None):
    if not isinstance(capture, dict) or capture.get("phase") != phase:
        raise ValueError("capture phase must match the selected phase")
    if set(capture) != {"phase", "source", "target", "run_id", "domains"}:
        raise ValueError("unexpected or missing capture fields")
    source = "fixture" if fixture else SOURCES[phase]
    if capture.get("source") != source:
        raise ValueError(f"expected {source} evidence")
    for key in ("target", "run_id"):
        if not isinstance(capture.get(key), str) or not capture[key].strip():
            raise ValueError(f"missing {key}")
    domains = capture.get("domains")
    if not isinstance(domains, dict) or domains.keys() - CASES[phase].keys():
        raise ValueError("invalid or unknown domains")
    results = []
    for domain, case in CASES[phase].items():
        evidence = domains.get(domain)
        errors = evaluate(case, evidence)
        if domain == "cpu" and phase == "pre-silicon":
            if comparison is None and not fixture:
                errors.append("RTL requires --cpu-runner, --program and --trace")
            elif comparison is not None:
                if "error" in comparison:
                    errors.append(comparison["error"])
                elif not errors and comparison["retired"] != evidence["reference_commits"]:
                    errors.append("reference count disagrees with checked trace")
        results.append(dict(domain=domain, scenario=case.scenario, errors=errors, observed=evidence))
    failed = sum(bool(row["errors"]) for row in results)
    return dict(phase=phase, source=source, target=capture["target"], run_id=capture["run_id"],
                status=("fixture-" if fixture else "") + ("fail" if failed else "pass"),
                failed=failed, total=len(results), results=results)


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate key: {key}")
        result[key] = value
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("phase", choices=SOURCES)
    action = parser.add_mutually_exclusive_group(required=True)
    action.add_argument("--template", action="store_true")
    action.add_argument("--plan", action="store_true")
    action.add_argument("--evidence", type=Path)
    parser.add_argument("--fixture", action="store_true", help="accept only explicitly synthetic fixtures")
    parser.add_argument("--cpu-runner", type=Path)
    parser.add_argument("--program", type=Path)
    parser.add_argument("--trace", type=Path)
    args = parser.parse_args()
    trace_args = (args.cpu_runner, args.program, args.trace)
    if any(trace_args) and (not all(trace_args) or args.phase != "pre-silicon" or not args.evidence):
        parser.error("provide all three CPU trace arguments with pre-silicon --evidence")
    if args.fixture and not args.evidence:
        parser.error("--fixture requires --evidence")
    try:
        if args.template:
            report = template(args.phase)
        elif args.plan:
            report = {name: asdict(case) for name, case in CASES[args.phase].items()}
        else:
            capture = json.loads(args.evidence.read_text(encoding="utf-8"), object_pairs_hook=unique)
            comparison = compare_trace(*trace_args) if all(trace_args) else None
            report = validate(args.phase, capture, args.fixture, comparison)
            if comparison is not None:
                report["cpu_comparison"] = comparison
        print(json.dumps(report, indent=2, allow_nan=False))
        return 2 if report.get("failed") else 0
    except (OSError, ValueError, subprocess.TimeoutExpired) as error:
        print(error, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
