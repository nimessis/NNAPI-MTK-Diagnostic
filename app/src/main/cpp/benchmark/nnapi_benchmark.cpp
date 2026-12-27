#include <jni.h>
#include <android/NeuralNetworks.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
constexpr uint32_t kWidth = 256;
constexpr int kIterations = 300;

const char* deviceTypeName(int32_t type) {
    switch (type) {
        case ANEURALNETWORKS_DEVICE_CPU: return "CPU";
        case ANEURALNETWORKS_DEVICE_GPU: return "GPU";
        case ANEURALNETWORKS_DEVICE_ACCELERATOR: return "ACCELERATOR";
        default: return "OTHER";
    }
}

void cpuSoftmax(const std::vector<float>& input, std::vector<float>& output) {
    float maximum = *std::max_element(input.begin(), input.end());
    double sum = 0.0;
    for (uint32_t i = 0; i < kWidth; ++i) {
        output[i] = std::exp(input[i] - maximum);
        sum += output[i];
    }
    for (uint32_t i = 0; i < kWidth; ++i) output[i] /= static_cast<float>(sum);
}

bool check(int code, const char* stage, std::ostringstream& out) {
    if (code == ANEURALNETWORKS_NO_ERROR) return true;
    out << "  FAIL " << stage << ": NNAPI error " << code << "\n";
    return false;
}

double median(std::vector<double> values) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
}

bool runOnDevice(const ANeuralNetworksDevice* device, const char* name,
                 int32_t type, const std::vector<float>& input,
                 std::ostringstream& out) {
    out << "\n[" << name << " | " << deviceTypeName(type) << "]\n";
    ANeuralNetworksModel* model = nullptr;
    ANeuralNetworksCompilation* compilation = nullptr;
    ANeuralNetworksExecution* execution = nullptr;
    bool ok = false;

    do {
        if (!check(ANeuralNetworksModel_create(&model), "Model_create", out)) break;

        ANeuralNetworksOperandType tensor{};
        tensor.type = ANEURALNETWORKS_TENSOR_FLOAT32;
        tensor.dimensionCount = 2;
        uint32_t dims[2] = {1, kWidth};
        tensor.dimensions = dims;

        ANeuralNetworksOperandType beta{};
        beta.type = ANEURALNETWORKS_FLOAT32;
        beta.dimensionCount = 0;
        beta.dimensions = nullptr;

        if (!check(ANeuralNetworksModel_addOperand(model, &tensor), "add input", out)) break;
        if (!check(ANeuralNetworksModel_addOperand(model, &beta), "add beta", out)) break;
        if (!check(ANeuralNetworksModel_addOperand(model, &tensor), "add output", out)) break;

        const float betaValue = 1.0f;
        if (!check(ANeuralNetworksModel_setOperandValue(model, 1, &betaValue, sizeof(betaValue)),
                   "set beta", out)) break;

        uint32_t operationInputs[2] = {0, 1};
        uint32_t operationOutputs[1] = {2};
        if (!check(ANeuralNetworksModel_addOperation(model, ANEURALNETWORKS_SOFTMAX,
                    2, operationInputs, 1, operationOutputs), "add SOFTMAX", out)) break;

        uint32_t modelInputs[1] = {0};
        uint32_t modelOutputs[1] = {2};
        if (!check(ANeuralNetworksModel_identifyInputsAndOutputs(model, 1, modelInputs,
                    1, modelOutputs), "identify IO", out)) break;
        if (!check(ANeuralNetworksModel_finish(model), "Model_finish", out)) break;

        auto compileStart = Clock::now();
        if (!check(ANeuralNetworksCompilation_createForDevices(model, &device, 1, &compilation),
                   "Compilation_createForDevices", out)) break;
        if (!check(ANeuralNetworksCompilation_finish(compilation), "Compilation_finish", out)) break;
        auto compileEnd = Clock::now();
        out << "Compile time: "
            << std::chrono::duration<double, std::milli>(compileEnd - compileStart).count()
            << " ms\n";

        if (!check(ANeuralNetworksExecution_create(compilation, &execution), "Execution_create", out)) break;

        std::vector<float> output(kWidth, 0.0f);
        if (!check(ANeuralNetworksExecution_setInput(execution, 0, nullptr, input.data(),
                    input.size() * sizeof(float)), "setInput", out)) break;
        if (!check(ANeuralNetworksExecution_setOutput(execution, 0, nullptr, output.data(),
                    output.size() * sizeof(float)), "setOutput", out)) break;

        for (int i = 0; i < 10; ++i) {
            if (!check(ANeuralNetworksExecution_compute(execution), "warmup compute", out)) break;
        }
        auto first = std::exp(input[0] - *std::max_element(input.begin(), input.end()));
        double sum = 0.0;
        for (float v : input) sum += std::exp(v - *std::max_element(input.begin(), input.end()));
        const float expected0 = static_cast<float>(first / sum);
        if (std::fabs(output[0] - expected0) > 0.01f) {
            out << "  FAIL output validation: expected " << expected0 << ", got " << output[0] << "\n";
            break;
        }

        std::vector<double> samples;
        samples.reserve(kIterations);
        for (int i = 0; i < kIterations; ++i) {
            auto start = Clock::now();
            int result = ANeuralNetworksExecution_compute(execution);
            auto end = Clock::now();
            if (!check(result, "compute", out)) break;
            samples.push_back(std::chrono::duration<double, std::micro>(end - start).count());
        }
        if (samples.size() != kIterations) break;

        double total = 0.0;
        for (double value : samples) total += value;
        out << "Inference iterations: " << samples.size() << "\n"
            << "Mean: " << total / samples.size() << " us\n"
            << "Median: " << median(samples) << " us\n"
            << "Output[0]: " << output[0] << "\n"
            << "Validation: PASS\n";
        ok = true;
    } while (false);

    if (execution) ANeuralNetworksExecution_free(execution);
    if (compilation) ANeuralNetworksCompilation_free(compilation);
    if (model) ANeuralNetworksModel_free(model);
    return ok;
}
} // namespace

extern "C" JNIEXPORT jstring JNICALL
Java_com_wolf_nnapi_MainActivity_runNnapiBenchmark(JNIEnv* env, jobject) {
    std::ostringstream out;
    out << "NNAPI REAL INFERENCE BENCHMARK\n"
        << "Model: SOFTMAX, FP32, shape [1, 256]\n"
        << "Iterations per backend: " << kIterations << "\n"
        << "Purpose: verify actual NNAPI model compilation and execution.\n";

    uint32_t count = 0;
    int result = ANeuralNetworks_getDeviceCount(&count);
    if (!check(result, "getDeviceCount", out)) return env->NewStringUTF(out.str().c_str());
    out << "NNAPI devices: " << count << "\n";

    std::vector<float> input(kWidth);
    for (uint32_t i = 0; i < kWidth; ++i) input[i] = std::sin(i * 0.071f) * 3.0f + (i % 7) * 0.03f;

    std::vector<float> cpuOutput(kWidth);
    auto cpuStart = Clock::now();
    for (int i = 0; i < kIterations; ++i) cpuSoftmax(input, cpuOutput);
    auto cpuEnd = Clock::now();
    out << "\n[Native CPU reference]\n"
        << "Mean: "
        << std::chrono::duration<double, std::micro>(cpuEnd - cpuStart).count() / kIterations
        << " us\n"
        << "Output[0]: " << cpuOutput[0] << "\n";

    bool anyPassed = false;
    bool acceleratorPassed = false;
    for (uint32_t i = 0; i < count; ++i) {
        ANeuralNetworksDevice* device = nullptr;
        if (!check(ANeuralNetworks_getDevice(i, &device), "getDevice", out) || !device) continue;
        const char* name = nullptr;
        int32_t type = ANEURALNETWORKS_DEVICE_OTHER;
        if (!check(ANeuralNetworksDevice_getName(device, &name), "getName", out)) continue;
        if (!check(ANeuralNetworksDevice_getType(device, &type), "getType", out)) continue;
        bool passed = runOnDevice(device, name ? name : "(unnamed)", type, input, out);
        anyPassed = anyPassed || passed;
        if (passed && type == ANEURALNETWORKS_DEVICE_ACCELERATOR) acceleratorPassed = true;
    }

    out << "\n[SUMMARY]\n"
        << "NNAPI model execution: " << (anyPassed ? "PASS" : "FAIL") << "\n"
        << "NNAPI accelerator execution: " << (acceleratorPassed ? "PASS" : "NOT DETECTED") << "\n"
        << "A successful CPU/reference backend run does not mean APU acceleration is active.\n"
        << "This microbenchmark is not a video-generation performance estimate.\n";
    return env->NewStringUTF(out.str().c_str());
}
