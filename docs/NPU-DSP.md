# NPU / DSP access probe (0.14)

Open **Diagnóstico → NPU / DSP — inventário** first, then **NPU / DSP — execução**.
Export each report as TXT, or export report history as ZIP. Complete collection
includes inventory only; inference/concurrency is a separate action.

Uses the firmware's public Android NNAPI interface, dynamically loaded from
`libneuralnetworks.so`. No private ENN ABI, new vendor SDK, device ioctl, clock
control, root, or firmware change. The existing root checkbox does not affect
these probes. Newer Exynos 2500/2600 SDKs are not assumed compatible with 2400e.

## What is tested

- Names, types, versions and feature levels of logical NNAPI devices. Only type
  ACCELERATOR is executed, at most four. CPU/GPU/OTHER are listed but excluded.
  Each compilation selects exactly one device using
  `ANeuralNetworksCompilation_createForDevices`, disabling NNAPI CPU fallback.
  Vendor-driver internal scheduling is not traced.
- Read-only NPU/DSP devfreq discovery, canonical alias deduplication, raw clock
  tables and time-in-state. Permission failures, empty reads and truncation are
  reported. A visible path is not proof of a physical core or independent access.
- Six synthetic CONV_2D cases: 64×64 FP32/FP16 with 8/12 output channels and
  160×90 FP16 with 8/12 channels. NHWC, 3 input channels, kernel 3×3, SAME padding,
  stride one, no fused activation. Weights are fixed binary fractions, not a
  trained network. Inputs differ across eight jobs.
- An integer dense-convolution reference checks every output, including borders;
  tolerances are 0.0001 FP32 and 0.002 FP16. Nonfinite/unwritten outputs, input
  mutation and guard corruption fail. No performance ratio for failing cases.
- One checked warmup, then phases sequential/parallel/parallel/sequential, eight
  jobs each. Parallel means two host workers, distinct execution objects and
  buffers, one shared compilation. Executions are used only once.
- Input generation, reference, compilation, execution setup and validation are
  outside the phase timer. Phase wall time includes host dispatch, synchronization
  and timing queries. Hardware/driver durations are shown only when the public
  API returns valid values; unavailable timing is not reported as zero.
- Raw sysfs snapshots before/after phases and approximately 50ms clock samples,
  at most 96 samples per model. Short activity can fall between reads. Units are
  preserved without assuming Hz/kHz or interpreting unknown residency units.

## Interpretation

One `enn` device may internally manage several blocks. This probe cannot select
NPU0, NPU1 or DSP individually. Parallel throughput or changing clocks do not
prove which physical block executed a graph, nor that two clusters ran together.

Prior 2026-11-23 logs already show execution through `enn` on the S24 FE. They
also show invalid output for a pruned eight-channel ESPCN model, so latency alone
is insufficient. This new independent graph checks both 8/12 channels and does
not reuse the old model. It does not diagnose the cause of the old corruption.

This is not an upscaler, trained network, zero-copy GPU/NPU integration, WMMA
test, game benchmark, or hardware unlock. Installing this APK does not add NPU
inference to RADV. Sharing rendered frames with a useful trained network remains
a later task after analyzing these results.

## Failure handling

Unsupported graphs are skipped. API/numerical errors stop the execution probe;
there is no automatic retry on CPU or another graph. Optional five-second
compilation/execution timeouts are requested; their return codes are recorded.
NNAPI treats them as best effort, not a guaranteed cancellation deadline.

Runs in its own `:npu_probe` process. Progress is checkpointed after inventory
and every phase. A 90-second activity watchdog or pressing Back exports the
last checkpoint with a partial-result marker and terminates that process.
This does not guarantee immediate cancellation of accelerator work already
submitted. Do not immediately retry a timed-out driver.

## Host check

```sh
g++ -std=c++17 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined \
  tests/npu_reference_test.cpp -o /tmp/npu-reference-test
ASAN_OPTIONS=detect_leaks=0 /tmp/npu-reference-test
```

Checks 5,600 values against a separate floating-point convolution, FP16 exact
representability, 8/12 channels, borders, varying inputs, and rejection of NaNs,
wrong values, input mutation and damaged guards. This does not execute NNAPI or
Samsung hardware; Android compilation and device validation are separate.

References:

- https://developer.android.com/ndk/guides/neuralnetworks
- https://developer.android.com/ndk/reference/group/neural-networks
