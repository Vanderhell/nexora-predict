# nexora-predict

**Integer trend prediction and anomaly detection.** Provides an integer signal filter with level/trend estimation, adaptive prediction and anomaly reporting.

Deterministic computational primitives for resource-constrained and intelligent software systems. NEXORA is a family of independent C libraries; this is a narrowly scoped component, not a general artificial intelligence system.

## Capabilities

The production API is defined by public headers in `include/`. The default build contains production sources only; research and benchmarks are opt-in. See [API reference](docs/API_REFERENCE.md).

## Practical use

Potential uses include deterministic processing of the described data in firmware, local device software, desktop tools, or server pipelines. Applications must choose capacities and define handling for unknown results and errors. No deployed application is claimed.

## Technical characteristics

- C11, standalone; no mandatory NEXORA sibling library or production third-party dependency.
- Caller-supplied contexts and buffers; production core does not intentionally allocate from the heap.
- No mandatory operating-system service.
- Determinism applies only where specified by API and implementation.
- Bare-metal and RTOS use require target-specific build and memory review; no universal MCU qualification.

## Build

```sh
cmake -S . -B build -DNEXORA_BUILD_TESTS=ON -DNEXORA_BUILD_EXAMPLES=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

As a subdirectory, link target `nexora::predict`. See [integration](docs/INTEGRATION.md). Minimum CMake 3.16.

## Examples

[Minimal example](examples/minimal.c) and [fixed-memory application example](examples/application_fixed_memory.c). Inputs are synthetic and do not demonstrate a validated deployment.

## Memory and performance

Use only retained named configurations; code-only size and unreported latency percentiles NOT MEASURED. Figures are retained historical measurements; no new performance measurements are claimed here. Firmware image size is not production library size. Observed maximum latency is not formal WCET.

## Validation and limitations

Retained host and ESP32-S3 records report PASS. Experimental learner evaluations are separate from production API validation. These retained results are historical; current host regression results are reported separately in [validation](docs/VALIDATION.md). Do not conflate production filtering with unsuccessful experimental temporal learners. Outcomes are bounded by integer representation, parameters and workload.

See [research summary](docs/RESEARCH_SUMMARY.md), [limitations](docs/LIMITATIONS.md), and [contract](docs/CONTRACT.md).

## License and version

**NEXORA Evaluation License 1.0**

This source is available for free internal evaluation and testing, including by businesses solely to decide whether to obtain a commercial license. Production, customer-facing, revenue-generating, and other operational use requires a separate written commercial license. Redistribution is not permitted. See [LICENSE](LICENSE) for the complete terms. Version 0.1.0 is the initial version and is not mature or certified.
