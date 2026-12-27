# NNAPI MTK Diagnostic 1.3

Full device readiness diagnostics for Redmi Note 13 Pro 4G / MediaTek MT6789-class Android devices.

- NNAPI device enumeration and real model execution.
- Vendor HAL, NeuroPilot, VINTF, service registry and vendor library visibility checks.
- Vulkan physical-device enumeration, GPU name/API/driver, queue families and compute-queue exposure.
- Android MediaCodec hardware video encoder/decoder enumeration for AVC, HEVC, VP9 and AV1, including 1080p30 and 4K30 capability checks.
- Device/SoC/Android/ABI report.

Important: the app does not force-enable a vendor APU. If the OEM firmware does not register a usable NNAPI/Neuron driver, only the OEM firmware or an officially supported vendor runtime can expose it. A Vulkan compute queue is a separate GPU path and must not be mislabeled as NPU/APU inference.