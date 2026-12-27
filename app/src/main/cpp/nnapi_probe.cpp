#include <jni.h>
#include <android/NeuralNetworks.h>
#include <sstream>
static const char* typeName(int t) {
 switch(t) {
 case ANEURALNETWORKS_DEVICE_OTHER: return "OTHER";
 case ANEURALNETWORKS_DEVICE_CPU: return "CPU";
 case ANEURALNETWORKS_DEVICE_GPU: return "GPU";
 case ANEURALNETWORKS_DEVICE_ACCELERATOR: return "ACCELERATOR (possible NPU/APU)";
 default: return "UNKNOWN";
 }
}
extern "C" JNIEXPORT jstring JNICALL
Java_com_wolf_nnapi_MainActivity_queryNnapi(JNIEnv* env, jobject) {
 std::ostringstream s; uint32_t n=0;
 int rc=ANeuralNetworks_getDeviceCount(&n);
 s << "NNAPI device enumeration\nReturn code: " << rc << "\n";
 if(rc != ANEURALNETWORKS_NO_ERROR) { s << "NNAPI enumeration failed."; return env->NewStringUTF(s.str().c_str()); }
 s << "Devices found: " << n << "\n\n";
 for(uint32_t i=0;i<n;i++) {
  ANeuralNetworksDevice* d=nullptr; rc=ANeuralNetworks_getDevice(i,&d);
  s << "[" << i << "] ";
  if(rc != ANEURALNETWORKS_NO_ERROR || !d) { s << "getDevice error " << rc << "\n"; continue; }
  const char* name=ANeuralNetworksDevice_getName(d);
  int type=ANeuralNetworksDevice_getType(d);
  s << "Name: " << (name?name:"(none)") << "\nType: " << typeName(type) << " (" << type << ")\n";
#if __ANDROID_API__ >= 29
  s << "Feature level: " << ANeuralNetworksDevice_getFeatureLevel(d) << "\n";
#endif
  s << "\n";
 }
 s << "ACCELERATOR does not alone prove MediaTek APU execution; a model execution test is still required.";
 return env->NewStringUTF(s.str().c_str());
}
