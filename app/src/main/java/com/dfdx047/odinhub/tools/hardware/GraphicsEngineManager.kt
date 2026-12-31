// SPDX-License-Identifier: MIT
// Copyright (c) 2026 DFD (dfdx047)

package com.dfdx047.odinhub.tools.hardware

import android.content.Context
import android.os.Environment
import android.util.Log
import com.dfdx047.odinhub.data.SharedPrefsRepo
import com.dfdx047.odinhub.tools.ShellExecutor
import dagger.hilt.android.qualifiers.ApplicationContext
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.launch
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.util.Locale
import java.util.zip.ZipEntry
import java.util.zip.ZipFile
import java.util.zip.ZipOutputStream
import javax.inject.Inject
import javax.inject.Singleton

/** Telemetria viva lida da camada Vulkan (`libVkLayer_odinhub.so` / `libvulkan_odinhub.so`). */
data class GraphicsTelemetrySnapshot(
    val backend: String = "passthrough",
    val resolution: String = "",
    val zeroFgEnabled: Boolean = false,
    val zeroFgReady: Boolean = false,
    val zeroFgMultiplier: Int = 2,
    val fsrEnabled: Boolean = false,
    val fsrReady: Boolean = false,
    val realFrames: Long = 0,
    val generatedFrames: Long = 0,
    val rcasFrames: Long = 0,
    val lastZeroFgMs: Double = 0.0,
    val lastRcasMs: Double = 0.0,
    val lastError: String = "",
)

/**
 * Coordena o motor gráfico Vulkan do Odin Hub:
 *  - Sincroniza `graphics_config.ini` em tempo real (lido por `libVkLayer_odinhub.so` e
 *    `libvulkan_odinhub.so` dentro de qualquer jogo/emulador);
 *  - Exporta o pacote Adrenotools (`OdinHub-ZeroFG-FSR-Driver.zip`) para emuladores (Dolphin,
 *    Eden, Citron, ARMSX2, PPSSPP, Vita3K, Winlator, GameNative) sem precisar de root ou
 *    `ro.debuggable=1`;
 *  - Ativa/desativa `gpu_debug_layers` via PServerBinder/root para apps debuggable e testes;
 *  - Executa diagnóstico real da NPU Hexagon (CDSP) e autoteste real na GPU Vulkan 1.3.
 */
@Singleton
class GraphicsEngineManager @Inject constructor(
    @ApplicationContext private val context: Context,
    private val executor: ShellExecutor,
    private val prefs: SharedPrefsRepo,
) {
    private val scope = CoroutineScope(Dispatchers.IO + SupervisorJob())

    /** Formata a configuração INI consumida pela camada Vulkan em tempo real. */
    fun formatConfigIni(
        zeroFgEnabled: Boolean = prefs.globalLsfgEnabled,
        zeroFgMultiplier: String = prefs.lsfgMultiplier,
        zeroFgPacing: Boolean = prefs.lsfgFramePacing,
        fsrEnabled: Boolean = prefs.globalSgsrEnabled,
        fsrMode: String = prefs.sgsrMode,
        fsrSharpness: Float = prefs.sgsrSharpness,
        npuRequested: Boolean = false,
    ): String {
        val mult = zeroFgMultiplier.replace("x", "").toIntOrNull()?.coerceIn(2, 4) ?: 2
        val modeInt = when (fsrMode) {
            "Quality" -> 0
            "Balanced" -> 1
            "Performance" -> 2
            "Ultra" -> 3
            else -> 0
        }
        return buildString {
            appendLine("zerofg_enabled=${if (zeroFgEnabled) 1 else 0}")
            appendLine("zerofg_multiplier=$mult")
            appendLine("zerofg_pacing=${if (zeroFgPacing) 1 else 0}")
            appendLine("fsr_enabled=${if (fsrEnabled) 1 else 0}")
            appendLine("fsr_mode=$modeInt")
            appendLine("fsr_sharpness=${"%.2f".format(Locale.US, fsrSharpness.coerceIn(0f, 1f))}")
            appendLine("npu_requested=${if (npuRequested) 1 else 0}")
        }
    }

    /** Publica a configuração atual no armazenamento externo e em `/data/local/tmp/odinhub_gfx.ini`. */
    fun syncConfig(
        zeroFgEnabled: Boolean = prefs.globalLsfgEnabled,
        zeroFgMultiplier: String = prefs.lsfgMultiplier,
        zeroFgPacing: Boolean = prefs.lsfgFramePacing,
        fsrEnabled: Boolean = prefs.globalSgsrEnabled,
        fsrMode: String = prefs.sgsrMode,
        fsrSharpness: Float = prefs.sgsrSharpness,
    ) {
        VulkanNativeBridge.applyLsfg(zeroFgEnabled, zeroFgMultiplier, zeroFgPacing)
        VulkanNativeBridge.applySgsr(fsrEnabled, fsrMode)
        val ini = formatConfigIni(zeroFgEnabled, zeroFgMultiplier, zeroFgPacing, fsrEnabled, fsrMode, fsrSharpness)
        scope.launch {
            writeConfigFiles(ini)
        }
    }

    fun writeConfigFiles(iniContent: String) {
        runCatching {
            val extFile = File(context.getExternalFilesDir(null) ?: context.filesDir, "graphics_config.ini")
            extFile.writeText(iniContent)
            // Também escreve em /data/local/tmp/odinhub_gfx.ini (legível por qualquer processo) via root/PServer
            if (executor.pServerAvailable) {
                executor.executeAsRoot("cp ${extFile.absolutePath} $TMP_CONFIG_PATH && chmod 644 $TMP_CONFIG_PATH")
                executor.executeAsRoot("touch $TMP_TELEMETRY_PATH && chmod 666 $TMP_TELEMETRY_PATH")
            }
        }.onFailure { Log.w(TAG, "writeConfigFiles falhou", it) }
    }

    /**
     * Exporta um ZIP pronto para o gestor de drivers Adrenotools dos emuladores (Dolphin, Eden,
     * Citron, ARMSX2, PPSSPP, Vita3K, Winlator, GameNative). Contém `meta.json` +
     * `libvulkan_odinhub.so`, que envolve o driver Adreno/Turnip com ZeroFG v1.3 + FSR1 RCAS.
     */
    fun exportAdrenotoolsDriverZip(): Result<File> = runCatching {
        val libBytes = readPackagedNativeLib(ICD_LIB_NAME)
            ?: error("$ICD_LIB_NAME não encontrada no APK")
        val downloadDir = Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_DOWNLOADS)
        val targetDir = if (downloadDir != null && (downloadDir.exists() || downloadDir.mkdirs()) && downloadDir.canWrite()) {
            downloadDir
        } else {
            context.getExternalFilesDir(null) ?: context.filesDir
        }
        val outZip = File(targetDir, ADRENOTOOLS_ZIP_NAME)
        ZipOutputStream(FileOutputStream(outZip)).use { zos ->
            zos.putNextEntry(ZipEntry("meta.json"))
            zos.write(ADRENOTOOLS_META_JSON.toByteArray(Charsets.UTF_8))
            zos.closeEntry()

            zos.putNextEntry(ZipEntry(ICD_LIB_NAME))
            zos.write(libBytes)
            zos.closeEntry()
        }
        // Também exporta o manifesto JSON da camada implícita para Wine/Winlator
        val manifest = File(targetDir, "VK_LAYER_ODIN_graphics.json")
        manifest.writeText(IMPLICIT_LAYER_MANIFEST_JSON)
        Log.i(TAG, "Driver Adrenotools exportado para ${outZip.absolutePath} (${outZip.length()} bytes)")
        outZip
    }

    /** Ativa a camada Vulkan `VK_LAYER_ODIN_graphics` via `gpu_debug_layers` para [targetPackage]. */
    fun enableDebugLayerForApp(targetPackage: String): Boolean {
        if (!targetPackage.matches(PKG_REGEX) || !executor.pServerAvailable) return false
        executor.executeAsRoot("settings put global enable_gpu_debug_layers 1")
        executor.executeAsRoot("settings put global gpu_debug_app $targetPackage")
        executor.executeAsRoot("settings put global gpu_debug_layer_app ${context.packageName}")
        executor.executeAsRoot("settings put global gpu_debug_layers $VULKAN_LAYER_NAME")
        return true
    }

    /** Limpa as chaves globais de `gpu_debug_layers`. */
    fun disableDebugLayer() {
        if (!executor.pServerAvailable) return
        executor.executeAsRoot("settings delete global enable_gpu_debug_layers")
        executor.executeAsRoot("settings delete global gpu_debug_app")
        executor.executeAsRoot("settings delete global gpu_debug_layer_app")
        executor.executeAsRoot("settings delete global gpu_debug_layers")
    }

    fun probeNpu(): NpuProbeResult = VulkanNativeBridge.probeNpu(context.filesDir.absolutePath)

    fun runRealGpuSelfTest(): GraphicsSelfTestResult = VulkanNativeBridge.runSelfTest()

    fun readTelemetry(): GraphicsTelemetrySnapshot? {
        val extTel = File(context.getExternalFilesDir(null) ?: context.filesDir, "graphics_telemetry.txt")
        val raw = runCatching {
            val tmp = File(TMP_TELEMETRY_PATH)
            val readable = listOf(tmp, extTel).filter { it.exists() && it.canRead() && it.length() > 0L }
            val newest = readable.maxByOrNull { it.lastModified() }
            when {
                newest != null -> newest.readText()
                executor.outputCaptureWorks -> executor.executeAsRoot("cat $TMP_TELEMETRY_PATH").getOrNull()
                else -> null
            }
        }.getOrNull()?.takeIf { it.isNotBlank() } ?: return null
        return parseTelemetry(raw)
    }

    private fun readPackagedNativeLib(soName: String): ByteArray? {
        val nativeDirFile = File(context.applicationInfo.nativeLibraryDir, soName)
        if (nativeDirFile.exists() && nativeDirFile.canRead()) {
            return FileInputStream(nativeDirFile).use { it.readBytes() }
        }
        val apkPath = context.applicationInfo.sourceDir ?: return null
        ZipFile(apkPath).use { zf ->
            val entry = zf.getEntry("lib/arm64-v8a/$soName") ?: return null
            return zf.getInputStream(entry).use { it.readBytes() }
        }
    }

    companion object {
        private const val TAG = "GraphicsEngineManager"
        const val VULKAN_LAYER_NAME = "VK_LAYER_ODIN_graphics"
        const val ICD_LIB_NAME = "libvulkan_odinhub.so"
        const val ADRENOTOOLS_ZIP_NAME = "OdinHub-FSR-Adrenotools-Driver.zip"
        const val TMP_CONFIG_PATH = "/data/local/tmp/odinhub_gfx.ini"
        const val TMP_TELEMETRY_PATH = "/data/local/tmp/odinhub_gfx_telemetry.txt"
        private val PKG_REGEX = Regex("[A-Za-z0-9_.]+")

        val ADRENOTOOLS_META_JSON = """
            {
              "schemaVersion": 1,
              "name": "OdinHub Adreno Wrapper (FSR1 RCAS)",
              "description": "Android Vulkan HAL (HMI) wrapper over Adreno with live AMD FidelityFX FSR1 RCAS compute sharpening controlled by Odin Hub.",
              "author": "Odin Hub (AMD FSR1 MIT)",
              "packageVersion": "2",
              "vendor": "OdinHub",
              "driverVersion": "Vulkan 1.4.0",
              "minApi": 28,
              "libraryName": "libvulkan_odinhub.so"
            }
        """.trimIndent()

        val IMPLICIT_LAYER_MANIFEST_JSON = """
            {
              "file_format_version": "1.0.0",
              "layer": {
                "name": "VK_LAYER_ODIN_graphics",
                "type": "GLOBAL",
                "library_path": "libVkLayer_odinhub.so",
                "api_version": "1.3.275",
                "implementation_version": "1",
                "description": "Odin Hub Vulkan Layer (ZeroFG v1.3 + FSR1 RCAS)",
                "enable_environment": { "ENABLE_ODINHUB_GFX": "1" },
                "disable_environment": { "DISABLE_ODINHUB_GFX": "1" }
              }
            }
        """.trimIndent()

        fun parseTelemetry(raw: String): GraphicsTelemetrySnapshot {
            val kv = raw.lineSequence()
                .mapNotNull { line ->
                    val eq = line.indexOf('=')
                    if (eq <= 0) null else line.substring(0, eq).trim() to line.substring(eq + 1).trim()
                }.toMap()
            return GraphicsTelemetrySnapshot(
                backend = kv["backend"] ?: "passthrough",
                resolution = kv["resolution"] ?: "",
                zeroFgEnabled = kv["zerofg_enabled"] == "1",
                zeroFgReady = kv["zerofg_ready"] == "1",
                zeroFgMultiplier = kv["zerofg_multiplier"]?.toIntOrNull() ?: 2,
                fsrEnabled = kv["fsr_enabled"] == "1",
                fsrReady = kv["fsr_ready"] == "1",
                realFrames = kv["real_frames"]?.toLongOrNull() ?: 0L,
                generatedFrames = kv["generated_frames"]?.toLongOrNull() ?: 0L,
                rcasFrames = kv["rcas_frames"]?.toLongOrNull() ?: 0L,
                lastZeroFgMs = kv["last_zerofg_ms"]?.toDoubleOrNull() ?: 0.0,
                lastRcasMs = kv["last_rcas_ms"]?.toDoubleOrNull() ?: 0.0,
                lastError = kv["last_error"] ?: "",
            )
        }
    }
}
