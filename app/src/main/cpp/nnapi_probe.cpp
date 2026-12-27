#include <jni.h>
#include <android/NeuralNetworks.h>
#include <cstdint>
#include <sstream>

static const char* typeName(int32_t type) {
    switch (type) {
        case ANEURALNETWORKS_DEVICE_OTHER: return "OTHER";
        case ANEURALNETWORKS_DEVICE_CPU: return "CPU";
        case ANEURALNETWORKS_DEVICE_GPU: return "GPU";
        case ANEURALNETWORKS_DEVICE_ACCELERATOR: return "ACCELERATOR (possible NPU/APU)";
        default: return "UNKNOWN";
    }
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_wolf_nnapi_MainActivity_queryNnapi(JNIEnv* env, jobject /* thiz */) {
    std::ostringstream out;
    uint32_t count = 0;
    int result = ANeuralNetworks_getDeviceCount(&count);

    out << "NNAPI device enumeration\nReturn code: " << result << "\n";
    if (result != ANEURALNETWORKS_NO_ERROR) {
        out << "NNAPI enumeration failed.";
        return env->NewStringUTF(out.str().c_str());
    }

    out << "Devices found: " << count << "\n\n";
    for (uint32_t i = 0; i < count; ++i) {
        ANeuralNetworksDevice* device = nullptr;
        result = ANeuralNetworks_getDevice(i, &device);
        out << "[" << i << "] ";

        if (result != ANEURALNETWORKS_NO_ERROR || device == nullptr) {
            out << "getDevice error " << result << "\n";
            continue;
        }

        const char* name = nullptr;
        int32_t type = ANEURALNETWORKS_DEVICE_OTHER;
        int64_t featureLevel = 0;

        const int nameResult = ANeuralNetworksDevice_getName(device, &name);
        const int typeResult = ANeuralNetworksDevice_getType(device, &type);
        const int featureResult = ANeuralNetworksDevice_getFeatureLevel(device, &featureLevel);

        out << "Name: ";
        if (nameResult == ANEURALNETWORKS_NO_ERROR && name != nullptr) {
            out << name;
        } else {
            out << "(unavailable, error " << nameResult << ")";
        }
        out << "\nType: ";
        if (typeResult == ANEURALNETWORKS_NO_ERROR) {
            out << typeName(type) << " (" << type << ")";
        } else {
            out << "unavailable (error " << typeResult << ")";
        }
        out << "\nFeature level: ";
        if (featureResult == ANEURALNETWORKS_NO_ERROR) {
            out << featureLevel;
        } else {
            out << "unavailable (error " << featureResult << ")";
        }
        out << "\n\n";
    }

    out << "Note: ACCELERATOR type alone does not prove that a model executes on the MediaTek APU. A model execution test is still required.";
    return env->NewStringUTF(out.str().c_str());
}
