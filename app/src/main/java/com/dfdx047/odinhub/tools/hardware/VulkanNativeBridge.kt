package com.dfdx047.odinhub.tools.hardware

/** Resultado estruturado do diagnóstico real da NPU Qualcomm Hexagon (CDSP/QNN). */
data class NpuProbeResult(
    val dtCdspStatus: String = "unknown",
    val cdspRemoteprocRunning: Boolean = false,
    val fastrpcCdspNode: Boolean = false,
    val libCdspRpc: Boolean = false,
    val vendorHtpSkel: Boolean = false,
    val userQnnRuntime: Boolean = false,
    val userFsr4Context: Boolean = false,
    val npuUnlocked: Boolean = false,
    val fsr4NpuReady: Boolean = false,
    val activeUpscalerBackend: String = "Adreno-Vulkan-FSR1-RCAS",
    val raw: String = "",
) {
    companion object {
        fun parse(raw: String): NpuProbeResult {
            val kv = raw.lineSequence()
                .mapNotNull { line ->
                    val eq = line.indexOf('=')
                    if (eq <= 0) null else line.substring(0, eq).trim() to line.substring(eq + 1).trim()
                }.toMap()
            return NpuProbeResult(
                dtCdspStatus = kv["dt_cdsp_status"] ?: "unknown",
                cdspRemoteprocRunning = kv["cdsp_remoteproc_running"] == "1",
                fastrpcCdspNode = kv["fastrpc_cdsp_node"] == "1",
                libCdspRpc = kv["libcdsprpc"] == "1",
                vendorHtpSkel = kv["vendor_htp_skel"] == "1",
                userQnnRuntime = kv["user_qnn_runtime"] == "1",
                userFsr4Context = kv["user_fsr4_context"] == "1",
                npuUnlocked = kv["npu_unlocked"] == "1",
                fsr4NpuReady = kv["fsr4_npu_ready"] == "1",
                activeUpscalerBackend = kv["active_upscaler_backend"] ?: "Adreno-Vulkan-FSR1-RCAS",
                raw = raw,
            )
        }
    }
}

/** Resultado do autoteste real na GPU Vulkan 1.3 (ZeroFG v1.3 + FSR1 RCAS). */
data class GraphicsSelfTestResult(
    val passed: Boolean = false,
    val gpuName: String = "",
    val vkApi: String = "",
    val zeroFgPassed: Boolean = false,
    val zeroFgMs: Double = 0.0,
    val zeroFgCentroid: String = "",
    val rcasPassed: Boolean = false,
    val rcasMs: Double = 0.0,
    val rcasEdgeContrast: String = "",
    val error: String? = null,
    val raw: String = "",
) {
    companion object {
        fun parse(raw: String): GraphicsSelfTestResult {
            val kv = raw.lineSequence()
                .mapNotNull { line ->
                    val eq = line.indexOf('=')
                    if (eq <= 0) null else line.substring(0, eq).trim() to line.substring(eq + 1).trim()
                }.toMap()
            return GraphicsSelfTestResult(
                passed = kv["status"] == "PASS",
                gpuName = kv["gpu"] ?: "",
                vkApi = kv["vk_api"] ?: "",
                zeroFgPassed = kv["zerofg_pass"] == "1",
                zeroFgMs = kv["zerofg_ms"]?.toDoubleOrNull() ?: 0.0,
                zeroFgCentroid = kv["zerofg_centroid_x"] ?: "",
                rcasPassed = kv["rcas_pass"] == "1",
                rcasMs = kv["rcas_ms"]?.toDoubleOrNull() ?: 0.0,
                rcasEdgeContrast = kv["rcas_edge_contrast"] ?: "",
                error = kv["error"],
                raw = raw,
            )
        }
    }
}

object VulkanNativeBridge {
    private val loaded: Boolean = runCatching {
        System.loadLibrary("OdinVulkanLayer")
        true
    }.getOrDefault(false)

    external fun updateSgsrSettings(enabled: Boolean, mode: Int)
    external fun updateLsfgSettings(enabled: Boolean, multiplier: Int, framePacing: Boolean)
    external fun updateReshadeSettings(profileId: Int, saturation: Float, temperature: Float)
    external fun nativeProbeNpuHardware(appFilesDir: String): String
    external fun nativeRunGraphicsSelfTest(): String
    external fun nativeRunLiveSwapchainTest(surface: android.view.Surface, numFrames: Int): String

    fun applySgsr(enabled: Boolean, modeStr: String) {
        if (!loaded) return
        val modeInt = when (modeStr) {
            "Quality" -> 0
            "Balanced" -> 1
            "Performance" -> 2
            "Ultra" -> 3
            else -> 0
        }
        updateSgsrSettings(enabled, modeInt)
    }

    fun applyLsfg(enabled: Boolean, multiplierStr: String, framePacing: Boolean) {
        if (!loaded) return
        val multInt = multiplierStr.replace("x", "").toIntOrNull()?.coerceIn(2, 4) ?: 2
        updateLsfgSettings(enabled, multInt, framePacing)
    }

    fun applyReshade(profileStr: String, saturation: Float, temperature: Float) {
        if (!loaded) return
        val profileId = when (profileStr) {
            "Native", "Nativo" -> 0
            "Vibrant", "Vibrante" -> 1
            "Cinema" -> 2
            "Retro", "Retrô" -> 3
            "HDR Boost" -> 4
            "Anime Edge" -> 20
            "Game Clarity" -> 10
            else -> 0
        }
        updateReshadeSettings(profileId, saturation, temperature)
    }

    fun probeNpu(appFilesDir: String): NpuProbeResult {
        if (!loaded) return NpuProbeResult(raw = "native_lib_not_loaded=1")
        return NpuProbeResult.parse(nativeProbeNpuHardware(appFilesDir))
    }

    fun runSelfTest(): GraphicsSelfTestResult {
        if (!loaded) return GraphicsSelfTestResult(passed = false, error = "native library not loaded")
        return GraphicsSelfTestResult.parse(nativeRunGraphicsSelfTest())
    }
}
