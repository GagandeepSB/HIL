# Copilot Review Instructions

Review this repository as a professional hardware-in-the-loop validation platform.

Focus on:

- deterministic timing, invalid runtime inputs, and non-finite numeric handling
- SoC validation domain completeness and dependency coverage
- customer AI workload pressure, profile compatibility, and telemetry evidence
- safety actions, fault injection behavior, and no-op scheduled faults
- C++ portability across Linux and Windows runners
- Python CLI behavior and parity with the C++ simulator
- CI/CD regressions, missing tests, and generated artifact churn

Prefer actionable comments tied to concrete behavior. Flag issues that could let CI pass while validation is compiled out or silently skipped.
