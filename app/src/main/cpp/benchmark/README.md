# NNAPI Inference Benchmark

This folder contains a small, real NNAPI inference test for Android devices.

- FP32 RELU model, input shape [1, 256].
- Compiles separately for every NNAPI device reported by Android.
- Runs 5 warm-up and 300 timed inferences per device.
- Creates and frees a new `ANeuralNetworksExecution` for every inference. NNAPI execution objects are one-shot by default; reusing one after `compute` may return `ANEURALNETWORKS_BAD_STATE`.
- Validates output after each inference and reports mean/median latency.
- Distinguishes absent GPU/ACCELERATOR backends from detected-but-failing ones.

A successful NNAPI CPU/reference run does not mean that a MediaTek APU was used. This small test does not estimate video-generation performance or sustained thermal performance.
