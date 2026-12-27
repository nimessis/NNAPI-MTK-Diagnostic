#include <jni.h>
#include <android/NeuralNetworks.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
constexpr uint32_t kWidth = 256;
constexpr int kIterations = 300;

const char* typeName(int32_t type) {
    switch (type) {
        case ANEURALNETWORKS_DEVICE_CPU: return "CPU";
        case ANEURALNETWORKS_DEVICE_GPU: return "GPU";
        case ANEURALNETWORKS_DEVICE_ACCELERATOR: return "ACCELERATOR";
        default: return "OTHER";
    }
}

void cpuRelu(const std::vector<float>& input, std::vector<float>& output) {
    for (uint32_t i = 0; i < kWidth; ++i) output[i] = std::max(0.0f, input[i]);
}

bool check(int code, const char* stage, std::ostringstream& out) {
    if (code == ANEURALNETWORKS_NO_ERROR) return true;
    out << "FAIL " << stage << ": NNAPI error " << code << "\n";
    return false;
}

double median(std::vector<double> values) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
}

bool runOneInference(ANeuralNetworksCompilation* compilation,
                     const std::vector<float>& input,
                     std::vector<float>& output,
                     const char* computeStage,
                     double* computeUs,
                     std::ostringstream& out) {
    // NNAPI executions are one-shot by default: create and free one per compute.
    ANeuralNetworksExecution* execution = nullptr;
    if (!check(ANeuralNetworksExecution_create(compilation, &execution),
               "Execution_create", out)) {
        return false;
    }

    bool configured = check(
        ANeuralNetworksExecution_setInput(execution, 0, nullptr, input.data(),
                                          input.size() * sizeof(float)),
        "setInput", out);
    if (configured) {
        configured = check(
            ANeuralNetworksExecution_setOutput(execution, 0, nullptr, output.data(),
                                               output.size() * sizeof(float)),
            "setOutput", out);
    }
    if (!configured) {
        ANeuralNetworksExecution_free(execution);
        return false;
    }

    const auto start = Clock::now();
    const int result = ANeuralNetworksExecution_compute(execution);
    const auto end = Clock::now();
    ANeuralNetworksExecution_free(execution);

    if (!check(result, computeStage, out)) return false;
    if (computeUs != nullptr) {
        *computeUs = std::chrono::duration<double, std::micro>(end - start).count();
    }
    return true;
}

bool runOnDevice(const ANeuralNetworksDevice* device, const char* name,
                 int32_t type, const std::vector<float>& input,
                 std::ostringstream& out) {
    out << "\n[" << name << " | " << typeName(type) << "]\n";
    ANeuralNetworksModel* model = nullptr;
    ANeuralNetworksCompilation* compilation = nullptr;
    bool passed = false;

    do {
        if (!check(ANeuralNetworksModel_create(&model), "Model_create", out)) break;

        const uint32_t dims[2] = {1, kWidth};
        ANeuralNetworksOperandType tensor{};
        tensor.type = ANEURALNETWORKS_TENSOR_FLOAT32;
        tensor.dimensionCount = 2;
        tensor.dimensions = dims;

        if (!check(ANeuralNetworksModel_addOperand(model, &tensor), "add input", out)) break;
        if (!check(ANeuralNetworksModel_addOperand(model, &tensor), "add output", out)) break;

        const uint32_t opInputs[1] = {0};
        const uint32_t opOutputs[1] = {1};
        if (!check(ANeuralNetworksModel_addOperation(model, ANEURALNETWORKS_RELU,
                    1, opInputs, 1, opOutputs), "add RELU", out)) break;

        const uint32_t modelInputs[1] = {0};
        const uint32_t modelOutputs[1] = {1};
        if (!check(ANeuralNetworksModel_identifyInputsAndOutputs(model, 1, modelInputs,
                    1, modelOutputs), "identify IO", out)) break;
        if (!check(ANeuralNetworksModel_finish(model), "Model_finish", out)) break;

        auto compileStart = Clock::now();
        if (!check(ANeuralNetworksCompilation_createForDevices(model, &device, 1, &compilation),
                   "Compilation_createForDevices", out)) break;
        if (!check(ANeuralNetworksCompilation_finish(compilation), "Compilation_finish", out)) break;
        out << "Compile time: "
            << std::chrono::duration<double, std::milli>(Clock::now() - compileStart).count()
            << " ms\n";

        std::vector<float> output(kWidth, -999.0f);
        out << "Execution mode: fresh execution object for every inference\\n";

        bool warmupOk = true;
        for (int i = 0; i < 5; ++i) {
            if (!runOneInference(compilation, input, output,
                                 "warmup compute", nullptr, out)) {
                warmupOk = false;
                break;
            }
        }
        if (!warmupOk) break;
        out << "Warmup: 5 successful inferences\\n";

        std::vector<float> expected(kWidth);
        cpuRelu(input, expected);
        for (uint32_t i = 0; i < kWidth; ++i) {
            if (std::fabs(output[i] - expected[i]) > 1e-5f) {
                out << "FAIL output validation at index " << i
                    << ": expected " << expected[i] << ", got " << output[i] << "\n";
                break;
            }
        }
        bool valid = true;
        for (uint32_t i = 0; i < kWidth; ++i) {
            if (std::fabs(output[i] - expected[i]) > 1e-5f) { valid = false; break; }
        }
        if (!valid) break;

        std::vector<double> samples;
        samples.reserve(kIterations);
        bool timedOk = true;
        for (int i = 0; i < kIterations; ++i) {
            double elapsedUs = 0.0;
            if (!runOneInference(compilation, input, output,
                                 "timed compute", &elapsedUs, out)) {
                timedOk = false;
                break;
            }
            samples.push_back(elapsedUs);
        }
        if (!timedOk || samples.size() != kIterations) break;

        double total = 0.0;
        for (double v : samples) total += v;
        out << "Inference iterations: " << samples.size() << "\n"
            << "Mean: " << total / samples.size() << " us\n"
            << "Median: " << median(samples) << " us\n"
            << "Output[0]: " << output[0] << "\n"
            << "Validation: PASS\n";
        passed = true;
    } while (false);

    if (compilation) ANeuralNetworksCompilation_free(compilation);
    if (model) ANeuralNetworksModel_free(model);
    return passed;
}
} // namespace

extern "C" JNIEXPORT jstring JNICALL
Java_com_wolf_nnapi_MainActivity_runNnapiBenchmark(JNIEnv* env, jobject) {
    std::ostringstream out;
    out << "NNAPI REAL INFERENCE BENCHMARK v2\n"
        << "Model: RELU, FP32, shape [1,256]\n"
        << "Timed iterations per backend: " << kIterations << "\n"
        << "No scalar operands; validates each output element.\n";

    uint32_t count = 0;
    if (!check(ANeuralNetworks_getDeviceCount(&count), "getDeviceCount", out))
        return env->NewStringUTF(out.str().c_str());
    out << "NNAPI devices: " << count << "\n";

    std::vector<float> input(kWidth);
    for (uint32_t i = 0; i < kWidth; ++i)
        input[i] = std::sin(i * 0.071f) * 3.0f + (static_cast<int>(i % 7) - 3) * 0.25f;

    std::vector<float> cpuOutput(kWidth);
    auto cpuStart = Clock::now();
    for (int i = 0; i < kIterations; ++i) cpuRelu(input, cpuOutput);
    auto cpuElapsed = std::chrono::duration<double, std::micro>(Clock::now() - cpuStart).count();
    out << "\n[Native CPU reference]\n"
        << "Mean: " << cpuElapsed / kIterations << " us\n"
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
        << "CPU reference timing is not directly comparable to NNAPI timing.\n"
        << "This small test does not estimate video-generation performance.\n";
    return env->NewStringUTF(out.str().c_str());
}
