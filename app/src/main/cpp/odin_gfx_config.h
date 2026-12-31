// SPDX-License-Identifier: MIT
// Copyright (c) 2026 DFD (dfdx047)

#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/stat.h>

namespace odinhub {

struct GraphicsConfig {
    bool zerofg_enabled = false;
    int zerofg_multiplier = 2;   // 2, 3, or 4
    bool zerofg_pacing = true;
    bool fsr_enabled = false;
    int fsr_mode = 0;            // 0=Quality, 1=Balanced, 2=Performance
    float fsr_sharpness = 0.65f; // 0.0..1.0
    bool npu_requested = false;  // Prefer Hexagon NPU when CDSP + QNN are available
    int reshade_profile = 0;
    float saturation = 1.0f;
    float temperature = 6500.0f;
};

struct GraphicsTelemetry {
    uint64_t real_frames = 0;
    uint64_t generated_frames = 0;
    uint64_t rcas_frames = 0;
    double last_zerofg_ms = 0.0;
    double last_rcas_ms = 0.0;
    bool zerofg_ready = false;
    bool rcas_ready = false;
    std::string backend_name = "passthrough";
    std::string last_error;
};

inline const char* kPrimaryConfigPath = "/data/local/tmp/odinhub_gfx.ini";
inline const char* kFallbackConfigPath = "/sdcard/Android/data/com.dfdx047.odinhub/files/graphics_config.ini";
inline const char* kTelemetryPath = "/data/local/tmp/odinhub_gfx_telemetry.txt";
inline const char* kFallbackTelemetryPath = "/sdcard/Android/data/com.dfdx047.odinhub/files/graphics_telemetry.txt";

inline bool LoadGraphicsConfigFromFile(const char* path, GraphicsConfig* out) {
    if (!path || !out) return false;
    FILE* f = std::fopen(path, "r");
    if (!f) return false;
    char line[256];
    while (std::fgets(line, sizeof(line), f)) {
        char* eq = std::strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char* k = line;
        const char* v = eq + 1;
        if (std::strcmp(k, "zerofg_enabled") == 0) {
            out->zerofg_enabled = std::atoi(v) != 0;
        } else if (std::strcmp(k, "zerofg_multiplier") == 0) {
            int m = std::atoi(v);
            out->zerofg_multiplier = (m >= 2 && m <= 4) ? m : 2;
        } else if (std::strcmp(k, "zerofg_pacing") == 0) {
            out->zerofg_pacing = std::atoi(v) != 0;
        } else if (std::strcmp(k, "fsr_enabled") == 0) {
            out->fsr_enabled = std::atoi(v) != 0;
        } else if (std::strcmp(k, "fsr_mode") == 0) {
            out->fsr_mode = std::atoi(v);
        } else if (std::strcmp(k, "fsr_sharpness") == 0) {
            float s = static_cast<float>(std::atof(v));
            out->fsr_sharpness = s < 0.0f ? 0.0f : (s > 1.0f ? 1.0f : s);
        } else if (std::strcmp(k, "npu_requested") == 0) {
            out->npu_requested = std::atoi(v) != 0;
        } else if (std::strcmp(k, "reshade_profile") == 0) {
            out->reshade_profile = std::atoi(v);
        } else if (std::strcmp(k, "saturation") == 0) {
            out->saturation = static_cast<float>(std::atof(v));
        } else if (std::strcmp(k, "temperature") == 0) {
            out->temperature = static_cast<float>(std::atof(v));
        }
    }
    std::fclose(f);
    return true;
}

class LiveConfigWatcher {
public:
    GraphicsConfig Poll() {
        const uint64_t now_ms = NowMs();
        if (initialized_ && (now_ms - last_poll_ms_) < 400) {
            return cached_;
        }
        last_poll_ms_ = now_ms;
        initialized_ = true;

        const char* env_path = std::getenv("ODINHUB_GFX_CONFIG");
        const char* paths[3] = { env_path, kPrimaryConfigPath, kFallbackConfigPath };
        for (const char* p : paths) {
            if (!p || !*p) continue;
            struct stat st{};
            if (stat(p, &st) == 0) {
                uint64_t mtime = static_cast<uint64_t>(st.st_mtime) * 1000000ULL +
                                 static_cast<uint64_t>(st.st_mtim.tv_nsec / 1000);
                if (mtime != last_mtime_ || active_path_ != p) {
                    GraphicsConfig next;
                    if (LoadGraphicsConfigFromFile(p, &next)) {
                        cached_ = next;
                        last_mtime_ = mtime;
                        active_path_ = p;
                    }
                }
                return cached_;
            }
        }
        return cached_;
    }

    static uint64_t NowMs() {
        return static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch())
                .count());
    }

    static uint64_t NowNs() {
        return static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now().time_since_epoch())
                .count());
    }

private:
    bool initialized_ = false;
    uint64_t last_poll_ms_ = 0;
    uint64_t last_mtime_ = 0;
    std::string active_path_;
    GraphicsConfig cached_;
};

inline void WriteTelemetry(const GraphicsTelemetry& t, uint32_t width, uint32_t height, const GraphicsConfig& cfg) {
    const char* env_tel = std::getenv("ODINHUB_GFX_TELEMETRY");
    const char* candidates[3] = { env_tel, kTelemetryPath, kFallbackTelemetryPath };
    FILE* f = nullptr;
    for (const char* p : candidates) {
        if (!p || !*p) continue;
        f = std::fopen(p, "w");
        if (f) break;
    }
    if (!f) return;
    std::fprintf(f,
        "backend=%s\n"
        "resolution=%ux%u\n"
        "zerofg_enabled=%d\n"
        "zerofg_ready=%d\n"
        "zerofg_multiplier=%d\n"
        "fsr_enabled=%d\n"
        "fsr_ready=%d\n"
        "fsr_sharpness=%.2f\n"
        "real_frames=%llu\n"
        "generated_frames=%llu\n"
        "rcas_frames=%llu\n"
        "last_zerofg_ms=%.2f\n"
        "last_rcas_ms=%.2f\n"
        "last_error=%s\n",
        t.backend_name.c_str(),
        width, height,
        cfg.zerofg_enabled ? 1 : 0,
        t.zerofg_ready ? 1 : 0,
        cfg.zerofg_multiplier,
        cfg.fsr_enabled ? 1 : 0,
        t.rcas_ready ? 1 : 0,
        cfg.fsr_sharpness,
        static_cast<unsigned long long>(t.real_frames),
        static_cast<unsigned long long>(t.generated_frames),
        static_cast<unsigned long long>(t.rcas_frames),
        t.last_zerofg_ms,
        t.last_rcas_ms,
        t.last_error.c_str());
    std::fclose(f);
}

} // namespace odinhub
