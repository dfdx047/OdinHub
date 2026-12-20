#include "odin_gfx_config.h"

#include <android/log.h>
#include <android/native_window_jni.h>
#include <jni.h>
#include <string>

#define LOG_TAG "OdinHubBridge"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

namespace odinhub {
std::string ProbeNpuHardware(const std::string& app_files_dir);
std::string RunRealGraphicsSelfTest();
std::string RunLiveSwapchainTest(ANativeWindow* window, int num_frames);
} // namespace odinhub

namespace {
odinhub::GraphicsConfig g_cfg{};
} // namespace

extern "C" {

JNIEXPORT void JNICALL
Java_com_dfdx047_odinhub_tools_hardware_VulkanNativeBridge_updateSgsrSettings(
        JNIEnv* /*env*/, jobject /*thiz*/, jboolean enabled, jint mode) {
    g_cfg.fsr_enabled = enabled;
    g_cfg.fsr_mode = mode;
    LOGI("FSR1/RCAS updated: enabled=%d mode=%d", enabled, mode);
}

JNIEXPORT void JNICALL
Java_com_dfdx047_odinhub_tools_hardware_VulkanNativeBridge_updateLsfgSettings(
        JNIEnv* /*env*/, jobject /*thiz*/, jboolean enabled, jint multiplier, jboolean framePacing) {
    g_cfg.zerofg_enabled = enabled;
    g_cfg.zerofg_multiplier = (multiplier >= 2 && multiplier <= 4) ? multiplier : 2;
    g_cfg.zerofg_pacing = framePacing;
    LOGI("ZeroFG updated: enabled=%d mult=%dx pacing=%d", enabled, g_cfg.zerofg_multiplier, framePacing);
}

JNIEXPORT void JNICALL
Java_com_dfdx047_odinhub_tools_hardware_VulkanNativeBridge_updateReshadeSettings(
        JNIEnv* /*env*/, jobject /*thiz*/, jint profileId, jfloat saturation, jfloat temperature) {
    g_cfg.reshade_profile = profileId;
    g_cfg.saturation = saturation;
    g_cfg.temperature = temperature;
    LOGI("PostFX updated: profile=%d sat=%.2f temp=%.0f", profileId, saturation, temperature);
}

JNIEXPORT jstring JNICALL
Java_com_dfdx047_odinhub_tools_hardware_VulkanNativeBridge_nativeProbeNpuHardware(
        JNIEnv* env, jobject /*thiz*/, jstring appFilesDir) {
    std::string dir;
    if (appFilesDir) {
        const char* chars = env->GetStringUTFChars(appFilesDir, nullptr);
        if (chars) {
            dir = chars;
            env->ReleaseStringUTFChars(appFilesDir, chars);
        }
    }
    std::string report = odinhub::ProbeNpuHardware(dir);
    return env->NewStringUTF(report.c_str());
}

JNIEXPORT jstring JNICALL
Java_com_dfdx047_odinhub_tools_hardware_VulkanNativeBridge_nativeRunGraphicsSelfTest(
        JNIEnv* env, jobject /*thiz*/) {
    std::string report = odinhub::RunRealGraphicsSelfTest();
    return env->NewStringUTF(report.c_str());
}

JNIEXPORT jstring JNICALL
Java_com_dfdx047_odinhub_tools_hardware_VulkanNativeBridge_nativeRunLiveSwapchainTest(
        JNIEnv* env, jobject /*thiz*/, jobject surface, jint numFrames) {
    ANativeWindow* win = surface ? ANativeWindow_fromSurface(env, surface) : nullptr;
    if (!win) return env->NewStringUTF("status=FAIL\nerror=ANativeWindow_fromSurface failed\n");
    std::string report = odinhub::RunLiveSwapchainTest(win, numFrames);
    ANativeWindow_release(win);
    return env->NewStringUTF(report.c_str());
}

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* /*vm*/, void* /*reserved*/) {
    LOGI("Odin Hub Native Graphics Bridge (ZeroFG v1.3 + FSR1 RCAS + NPU Probe) loaded");
    return JNI_VERSION_1_6;
}

} // extern "C"
