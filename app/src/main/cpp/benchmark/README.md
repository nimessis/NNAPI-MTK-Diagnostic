# NNAPI Inference Benchmark

This folder contains a small, real NNAPI inference test for Android devices.

## What it does

- Builds a FP32 SOFTMAX model with input shape [1, 256].
- Compiles the model separately for each NNAPI device reported by Android.
- Executes 10 warm-up inferences and 300 timed inferences per device.
- Validates the output and reports mean/median latency.
- Runs a native CPU reference implementation for a basic comparison.
- Explicitly reports whether an NNAPI ACCELERATOR backend completed the model.

## What it does not prove

A successful NNAPI CPU/reference run does not mean that a MediaTek APU was used. APU acceleration is only reported as successful when Android exposes an ACCELERATOR device and model compilation plus execution succeeds on that device.

This microbenchmark is intentionally small. It checks the inference path and basic latency, not video-generation capability, sustained thermal performance, or large-model memory requirements.

## On-device workflow

Install the diagnostic APK, tap **Запустить тест реального инференса**, wait for the result, then tap **Скопировать весь результат** and send the copied report for analysis.
