#include <jni.h>
#include <android/NeuralNetworks.h>
#include <vulkan/vulkan.h>
#include <cstdint>
#include <sstream>
#include <vector>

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
Java_com_wolf_nnapi_MainActivity_queryNnapi(JNIEnv* env, jobject) {
    std::ostringstream out;
    uint32_t count = 0;
    int result = ANeuralNetworks_getDeviceCount(&count);
    out << "NNAPI device enumeration\nReturn code: " << result << "\n";
    if (result != ANEURALNETWORKS_NO_ERROR) {
        out << "NNAPI enumeration failed.\n";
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

        out << "Name: " << ((nameResult == ANEURALNETWORKS_NO_ERROR && name) ? name : "(unavailable)") << "\n";
        out << "Type: " << ((typeResult == ANEURALNETWORKS_NO_ERROR) ? typeName(type) : "unavailable")
            << " (" << type << ")\n";
        out << "Feature level: ";
        if (featureResult == ANEURALNETWORKS_NO_ERROR) out << featureLevel;
        else out << "unavailable (" << featureResult << ")";
        out << "\n\n";
    }
    out << "ACCELERATOR execution must pass a model test to prove APU use.";
    return env->NewStringUTF(out.str().c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_wolf_nnapi_MainActivity_queryVulkan(JNIEnv* env, jobject) {
    std::ostringstream out;
    out << "VULKAN GPU DIAGNOSTIC\n";
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "NNAPI MTK Diagnostic";
    app.applicationVersion = 1;
    app.pEngineName = "DeviceProbe";
    app.engineVersion = 1;
    app.apiVersion = VK_API_VERSION_1_0;

    VkInstanceCreateInfo create{};
    create.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    create.pApplicationInfo = &app;
    VkInstance instance = VK_NULL_HANDLE;
    VkResult vr = vkCreateInstance(&create, nullptr, &instance);
    if (vr != VK_SUCCESS) {
        out << "vkCreateInstance failed: " << vr << "\n"
            << "Vulkan loader is present but instance creation failed.\n";
        return env->NewStringUTF(out.str().c_str());
    }

    uint32_t count = 0;
    vr = vkEnumeratePhysicalDevices(instance, &count, nullptr);
    if (vr != VK_SUCCESS || count == 0) {
        out << "Physical devices: 0 (vkEnumeratePhysicalDevices=" << vr << ")\n";
        vkDestroyInstance(instance, nullptr);
        return env->NewStringUTF(out.str().c_str());
    }

    std::vector<VkPhysicalDevice> devices(count);
    vr = vkEnumeratePhysicalDevices(instance, &count, devices.data());
    if (vr != VK_SUCCESS) {
        out << "Device enumeration failed: " << vr << "\n";
        vkDestroyInstance(instance, nullptr);
        return env->NewStringUTF(out.str().c_str());
    }

    out << "Physical devices: " << count << "\n";
    for (uint32_t i = 0; i < count; ++i) {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(devices[i], &props);
        out << "\n[" << i << "] " << props.deviceName << "\n"
            << "API: " << VK_VERSION_MAJOR(props.apiVersion) << "."
            << VK_VERSION_MINOR(props.apiVersion) << "."
            << VK_VERSION_PATCH(props.apiVersion) << "\n"
            << "Vendor ID: 0x" << std::hex << props.vendorID
            << " Device ID: 0x" << props.deviceID << std::dec << "\n"
            << "Driver version: " << props.driverVersion << "\n"
            << "Device type: ";
        switch (props.deviceType) {
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: out << "INTEGRATED_GPU"; break;
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: out << "DISCRETE_GPU"; break;
            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: out << "VIRTUAL_GPU"; break;
            case VK_PHYSICAL_DEVICE_TYPE_CPU: out << "CPU"; break;
            default: out << "OTHER"; break;
        }
        out << "\n";

        uint32_t qCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &qCount, nullptr);
        std::vector<VkQueueFamilyProperties> queues(qCount);
        vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &qCount, queues.data());
        bool compute = false, graphics = false, transfer = false;
        for (const auto& q : queues) {
            if (q.queueCount == 0) continue;
            compute |= (q.queueFlags & VK_QUEUE_COMPUTE_BIT) != 0;
            graphics |= (q.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
            transfer |= (q.queueFlags & VK_QUEUE_TRANSFER_BIT) != 0;
        }
        out << "Queue families: " << qCount
            << "\nCompute queue: " << (compute ? "YES" : "NO")
            << "\nGraphics queue: " << (graphics ? "YES" : "NO")
            << "\nTransfer queue: " << (transfer ? "YES" : "NO") << "\n";

        VkPhysicalDeviceMemoryProperties memory{};
        vkGetPhysicalDeviceMemoryProperties(devices[i], &memory);
        VkDeviceSize localBytes = 0;
        for (uint32_t h = 0; h < memory.memoryHeapCount; ++h) {
            if (memory.memoryHeaps[h].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
                localBytes += memory.memoryHeaps[h].size;
        }
        out << "Device-local heaps: " << memory.memoryHeapCount
            << ", total device-local heap: "
            << (localBytes / (1024 * 1024)) << " MiB\n";

        uint32_t extCount = 0;
        vkEnumerateDeviceExtensionProperties(devices[i], nullptr, &extCount, nullptr);
        std::vector<VkExtensionProperties> exts(extCount);
        if (extCount && vkEnumerateDeviceExtensionProperties(devices[i], nullptr, &extCount, exts.data()) == VK_SUCCESS) {
            out << "Device extensions: " << extCount << "\n";
            for (const auto& ext : exts) {
                const std::string name(ext.extensionName);
                if (name.find("storage") != std::string::npos ||
                    name.find("external_memory") != std::string::npos ||
                    name.find("subgroup") != std::string::npos ||
                    name.find("shader_float16") != std::string::npos) {
                    out << "  " << name << "\n";
                }
            }
        }
        out << "Vulkan compute capability: " << (compute ? "EXPOSED" : "NOT EXPOSED") << "\n";
    }

    vkDestroyInstance(instance, nullptr);
    out << "\nNote: device enumeration and a compute queue prove Vulkan compute is exposed, not that a particular ML model has been dispatched successfully.";
    return env->NewStringUTF(out.str().c_str());
}
