package com.dfdx047.odinhub.tools.hardware

import android.content.Context
import android.os.Build
import android.os.PowerManager
import com.dfdx047.odinhub.models.FpsTracker
import com.dfdx047.odinhub.models.HudConfig
import com.dfdx047.odinhub.models.HudMath
import com.dfdx047.odinhub.models.HudMetric
import com.dfdx047.odinhub.models.HudSnapshot
import com.dfdx047.odinhub.tools.ForegroundAppTracker
import com.dfdx047.odinhub.tools.ShellExecutor
import com.dfdx047.odinhub.tools.shellQuote
import kotlinx.coroutines.currentCoroutineContext
import dagger.hilt.android.qualifiers.ApplicationContext
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import java.io.File
import javax.inject.Inject
import javax.inject.Singleton

/**
 * Recolhe as métricas do HUD de desempenho, uma vez por segundo, SÓ enquanto o HUD está visível
 * e o ecrã ligado.
 *
 * Quase tudo é leitura direta de sysfs/proc (sem root, barato): temperaturas das zonas térmicas,
 * frequência de cada núcleo e da GPU, ocupação da GPU, RAM e bateria. Só duas métricas precisam
 * do PServer, cada uma numa transação por segundo. O PServer só devolve a PRIMEIRA linha da saída,
 * por isso as leituras de várias linhas (`--list`, `--latency`, `grep -H`) passam por [RootLines]:
 *  - FPS / frame time / 1% low: os tempos REAIS de apresentação dos frames da camada do jogo
 *    (`dumpsys SurfaceFlinger --latency <camada>`), que funciona no Android 13, 14 e 15. O antigo
 *    contador `service call SurfaceFlinger 1013` foi desativado no Android 14+ (o Odin 3 está no
 *    15); fica só como recurso quando não se encontra a camada do jogo.
 *  - Uso da CPU: `/proc/stat` (as apps não o podem ler desde o Android 8).
 */
@Singleton
class HudSampler @Inject constructor(
    @ApplicationContext private val context: Context,
    private val executor: ShellExecutor,
    private val performanceManager: PerformanceManager,
    private val foregroundTracker: ForegroundAppTracker,
    private val rootLines: com.dfdx047.odinhub.tools.RootLines,
    private val prefs: com.dfdx047.odinhub.data.SharedPrefsRepo,
    private val overrides: com.dfdx047.odinhub.data.AppOverrideRepository,
) {
    private val scope = CoroutineScope(Dispatchers.IO + SupervisorJob())
    private var job: Job? = null

    private val _snapshot = MutableStateFlow(HudSnapshot())
    val snapshot: StateFlow<HudSnapshot> = _snapshot.asStateFlow()

    @Volatile private var config = HudConfig()

    private val powerManager: PowerManager? = context.getSystemService(PowerManager::class.java)

    // Descoberto uma vez (os nós não mudam com o aparelho ligado).
    /**
     * Zonas térmicas, descobertas uma vez. BUG (Thor / Retroid com 8 Gen 2): nalguns firmwares o
     * SELinux não deixa as apps lerem `thermal_zoneN/temp` (ou o `type`). Antes essas zonas eram
     * simplesmente descartadas e a temperatura da CPU/GPU ficava "--". Agora o que não se lê
     * diretamente é lido pelo PServer (root), todas numa só chamada por segundo.
     */
    private data class Zone(val name: String, val type: String?, val role: String?, val tempPath: String, val direct: Boolean)

    @Volatile private var cachedZones: List<Zone>? = null
    @Volatile private var zonesHadMissingTypes = false

    private fun currentZones(): List<Zone> {
        val existing = cachedZones
        if (existing != null && existing.isNotEmpty() && !(zonesHadMissingTypes && executor.outputCaptureWorks)) {
            return existing
        }
        val discovered = discoverZones()
        zonesHadMissingTypes = discovered.any { it.type == null }
        cachedZones = discovered
        return discovered
    }

    private fun cpuZones(): List<Zone> = currentZones().filter { it.role == "CPU" }
    private fun gpuZones(): List<Zone> = currentZones().filter { it.role == "GPU" }
    private val policyCurNodes: List<String> by lazy {
        File(CPUFREQ).listFiles()?.filter { it.name.startsWith("policy") }
            ?.sortedBy { readLong("${it.absolutePath}/cpuinfo_max_freq") ?: 0L }
            ?.map { "${it.absolutePath}/scaling_cur_freq" }.orEmpty()
    }
    private val coreCount: Int by lazy {
        File("/sys/devices/system/cpu").list()?.count { it.matches(Regex("cpu\\d+")) } ?: 0
    }

    // ---- estado só da coroutine de recolha (é reposto DENTRO dela, ver loop) ----
    private var lastFlips: Long? = null
    private var lastFlipsAt = 0L
    private var lastCpu: Pair<Long, Long>? = null
    /** Recurso sem root: idle total dos núcleos (µs) e o instante da leitura (µs). */
    private var lastIdle: Pair<Long, Long>? = null
    private val history = ArrayDeque<Float>()
    private val fpsTracker = FpsTracker()
    private var layerPackage: String? = null
    private var layerCandidates: List<String> = emptyList()
    private var layerIndex = 0
    private var staleTicks = 0
    private var smoothedCpuTemp: Float? = null
    private var smoothedGpuTemp: Float? = null
    private var lastTempMode: com.dfdx047.odinhub.models.HudTempMode? = null

    /** Liga/desliga a recolha. Chamado pelo serviço do HUD quando a configuração muda. */
    fun update(newConfig: HudConfig, visible: Boolean) {
        config = newConfig
        val shouldRun = newConfig.enabled && visible
        if (shouldRun && job?.isActive != true) {
            job = scope.launch { loop() }
        } else if (!shouldRun) {
            job?.cancel()
            job = null
        }
    }

    private suspend fun loop() {
        // Recomeça do zero AQUI (e não em update(), na thread principal): uma recolha ainda a
        // meio na thread de IO não pode ver as estruturas a ser limpas por outra thread.
        resetState()
        while (currentCoroutineContext().isActive) {
            if (powerManager?.isInteractive == false) {
                resetState()
                delay(2_000)
                continue
            }
            runCatching { _snapshot.value = sample(config) }
            delay(INTERVAL_MS)
        }
    }

    private fun resetState() {
        lastFlips = null
        lastCpu = null
        lastIdle = null
        history.clear()
        fpsTracker.clear()
        layerPackage = null
        layerCandidates = emptyList()
        layerIndex = 0
        staleTicks = 0
        smoothedCpuTemp = null
        smoothedGpuTemp = null
        lastTempMode = null
    }

    private fun sample(cfg: HudConfig): HudSnapshot {
        var fps: Float? = null
        var frametime: Float? = null
        var fpsLow: Float? = null
        var cpuUsage: Int? = null

        val wantCpu = cfg.has(HudMetric.CPU_USAGE)
        // Uso da CPU primeiro pelo idle dos núcleos (sem root, sem binder). Só se este kernel não
        // expuser o cpuidle é que se recorre ao /proc/stat por root, numa transação À PARTE.
        if (wantCpu) cpuUsage = cpuUsageFromIdle()
        if (wantCpu && cpuUsage == null && lastIdle == null && executor.outputCaptureWorks) {
            val stat = HudMath.parseCpuStat(executor.executeAsRoot("head -n 1 /proc/stat").getOrNull()?.lines()?.firstOrNull { it.trim().startsWith("cpu ") })
            val previous = lastCpu
            if (stat != null && previous != null) cpuUsage = HudMath.cpuUsage(previous, stat)
            lastCpu = stat
        }
        if (cfg.needsRoot && executor.outputCaptureWorks) {
            val wantFps = cfg.metrics.any { it.isFps }
            val pkg = foregroundTracker.currentPackage.value.takeIf { it.isNotBlank() && it != ForegroundAppTracker.GLOBAL && it.matches(PACKAGE) }
            if (wantFps && pkg != layerPackage) resolveLayer(pkg)
            val layer = layerCandidates.getOrNull(layerIndex)

            // UM comando simples por transação. O PServer não executa de forma fiável cadeias
            // `a; b` (ver HardwareWriteOp): na v0.9 só corria o dumpsys (CPU vazia) e na v0.10,
            // com a ordem trocada, só o /proc/stat (FPS vazio).
            val fpsCmd = when {
                !wantFps -> null
                layer != null -> "dumpsys SurfaceFlinger --latency ${shellQuote(layer)}"
                else -> "service call SurfaceFlinger 1013"
            }
            // `--latency` tem ~128 linhas: pelo RootLines. O `service call` cabe numa linha.
            val fpsPart = fpsCmd?.let { if (layer != null) rootLines.run(it) else executor.executeAsRoot(it).getOrNull() }.orEmpty()

            if (wantFps && layer != null) {
                val before = fpsTracker.newest
                fpsTracker.add(HudMath.parseLatencyPresents(fpsPart))
                if (fpsTracker.newest == before) {
                    // Sem frames novos: jogo pausado -- ou a camada errada. Ao fim de 3 s tenta a
                    // candidata seguinte (e, no fim da lista, volta a procurar as camadas).
                    staleTicks++
                    if (staleTicks >= 3) {
                        staleTicks = 0
                        layerIndex++
                        if (layerIndex >= layerCandidates.size) resolveLayer(pkg)
                        fpsTracker.clear()
                    }
                } else {
                    staleTicks = 0
                    fps = fpsTracker.fps()
                    frametime = fpsTracker.frametimeMs()
                    fpsLow = fpsTracker.onePercentLow()
                }
            } else if (wantFps) {
                // Recurso (Android 13): FPS do ecrã pelo contador de page-flips. Com um jogo à
                // frente, volta a procurar a camada dele de 5 em 5 s (pode ainda não existir).
                if (pkg != null && ++staleTicks >= 5) resolveLayer(pkg)
                val now = System.currentTimeMillis()
                val flips = HudMath.parsePageFlips(fpsPart)
                val previous = lastFlips
                if (flips != null && previous != null) fps = HudMath.fps(previous, flips, now - lastFlipsAt)
                lastFlips = flips
                lastFlipsAt = now
                frametime = fps?.takeIf { it > 0f }?.let { 1000f / it }
            }
        }

        // Gráfico: o tempo de CADA frame (como o MangoHud), não a média do segundo. Sem camada do
        // jogo (contador do ecrã) só há a média, e é essa que entra.
        val frameTimes = if (fps != null && layerCandidates.isNotEmpty()) fpsTracker.recentFrameTimesMs(HISTORY) else emptyList()
        if (frameTimes.isNotEmpty()) {
            history.clear()
            history.addAll(frameTimes)
        } else if (frametime != null) {
            history.addLast(frametime)
            while (history.size > HISTORY) history.removeFirst()
        }

        val ram = if (cfg.has(HudMetric.RAM)) HudMath.parseMeminfo(readText("/proc/meminfo")) else null
        val battery = "/sys/class/power_supply/battery"
        val usb = "/sys/class/power_supply/usb"
        val status = readText("$battery/status")?.lowercase()
        // Sysfs da bateria bloqueado para apps (AYN Thor): cai para a API do Android.
        val api by lazy { BatteryReader.read(context) }
        // A entrada USB diz se há carregador mesmo com o bypass ("Not charging").
        val usbPower = if (cfg.has(HudMetric.POWER) || status == "not charging") HudMath.systemPower(
            readLong("$battery/current_now"), readLong("$battery/voltage_now"),
            readLong("$usb/input_current_now"), readLong("$usb/voltage_now"),
        ) else null
        val power = if (cfg.has(HudMetric.POWER)) usbPower?.first ?: api.watts else null
        val charging = usbPower?.second == true ||
            (if (status != null) status == "charging" || status == "full" else api.externallyPowered == true)

        if (lastTempMode != cfg.tempMode) {
            smoothedCpuTemp = null
            smoothedGpuTemp = null
            lastTempMode = cfg.tempMode
        }
        val cpuTemp = if (cfg.has(HudMetric.CPU_TEMP)) {
            val raw = readAggregatedTemp(cpuZones(), cfg.tempMode, "CPU")
            val out = if (cfg.tempMode == com.dfdx047.odinhub.models.HudTempMode.PACKAGE) HudMath.smoothTemp(smoothedCpuTemp, raw) else raw
            smoothedCpuTemp = out
            out
        } else null
        val gpuTemp = if (cfg.has(HudMetric.GPU_TEMP)) {
            val raw = readAggregatedTemp(gpuZones(), cfg.tempMode, "GPU")
            val out = if (cfg.tempMode == com.dfdx047.odinhub.models.HudTempMode.PACKAGE) HudMath.smoothTemp(smoothedGpuTemp, raw) else raw
            smoothedGpuTemp = out
            out
        } else null

        return HudSnapshot(
            fps = fps,
            frametimeMs = frametime,
            fpsLow = fpsLow,
            frametimeHistory = history.toList(),
            cpuUsagePercent = cpuUsage,
            cpuTempC = cpuTemp,
            clusterMHz = if (cfg.has(HudMetric.CPU_CLUSTERS)) policyCurNodes.map { (readLong(it) ?: 0L).toInt() / 1000 } else emptyList(),
            coreMHz = if (cfg.has(HudMetric.CPU_CORES)) (0 until coreCount).map { (readLong("/sys/devices/system/cpu/cpu$it/cpufreq/scaling_cur_freq") ?: 0L).toInt() / 1000 } else emptyList(),
            gpuLoadPercent = if (cfg.has(HudMetric.GPU_LOAD)) gpuLoad() else null,
            gpuTempC = gpuTemp,
            gpuMHz = if (cfg.has(HudMetric.GPU_FREQ)) gpuMHz() else null,
            ramUsedMB = ram?.first,
            ramTotalMB = ram?.second,
            powerW = power,
            charging = charging,
            batteryPercent = if (cfg.has(HudMetric.BATTERY)) readLong("$battery/capacity")?.toInt() ?: api.percent else null,
            batteryTempC = if (cfg.has(HudMetric.BATTERY_TEMP)) HudMath.parseBatteryTempC(readText("$battery/temp")) ?: api.tempC else null,
            tdpTargetW = if (cfg.has(HudMetric.TDP)) performanceManager.autoTdpStatus.value.takeIf { it.active }?.targetWatts else null,
            profileName = if (cfg.has(HudMetric.PROFILE)) currentProfile().first else null,
            profileFromGame = cfg.has(HudMetric.PROFILE) && currentProfile().second,
        )
    }

    /**
     * Perfil em uso agora: o ligado ao jogo em primeiro plano; jogo com regra própria sem perfil
     * = "" (ajustes do jogo); sem regra = o perfil global ativo (ou "" se for ajuste solto).
     */
    private fun currentProfile(): Pair<String, Boolean> {
        val pkg = foregroundTracker.currentPackage.value
        val rule = overrides.get(pkg)
        if (rule != null) return (rule.profileName?.takeIf { prefs.customProfile(it) != null } ?: "") to true
        return (prefs.effectiveGlobalProfileName() ?: "") to false
    }

    /** Procura as camadas do jogo em primeiro plano (só quando o jogo muda ou a camada falha). */
    private fun resolveLayer(pkg: String?) {
        layerPackage = pkg
        layerIndex = 0
        staleTicks = 0
        fpsTracker.clear()
        layerCandidates = if (pkg == null) emptyList()
        else HudMath.layerCandidates(rootLines.run("dumpsys SurfaceFlinger --list"), pkg).take(4)
    }

    private fun gpuLoad(): Int? =
        readText("/sys/class/kgsl/kgsl-3d0/gpu_busy_percentage")?.let { AutoTdpController.parseGpuBusy(it) }
            ?: readText("/sys/kernel/ged/hal/gpu_utilization")?.let { Regex("\\d+").find(it)?.value?.toIntOrNull() }
            // Ilegível para apps neste firmware (AYN Thor): pelo PServer.
            ?: performanceManager.gpuBusyPercent()

    private fun gpuMHz(): Int? {
        val hz = readLong("/sys/class/kgsl/kgsl-3d0/gpuclk")
            ?: readLong("/sys/class/kgsl/kgsl-3d0/devfreq/cur_freq")
        if (hz != null && hz > 0) return (hz / 1_000_000L).toInt()
        // MediaTek (GED): "current_freqency" (sic) em kHz, ex: "0 836000".
        return readText("/sys/kernel/ged/hal/current_freqency")?.let { raw ->
            Regex("\\d+").findAll(raw).mapNotNull { it.value.toLongOrNull() }.lastOrNull()?.let { (it / 1000).toInt() }
        }
    }

    /** Temperatura máxima das zonas da CPU / GPU (usada pela curva de segurança da ventoinha). */
    fun cpuTempC(): Float? = readAggregatedTemp(cpuZones(), com.dfdx047.odinhub.models.HudTempMode.HOTSPOT, "CPU")
    fun gpuTempC(): Float? = readAggregatedTemp(gpuZones(), com.dfdx047.odinhub.models.HudTempMode.HOTSPOT, "GPU")

    /** Temperatura de pacote (suavizada) para diagnóstico. */
    fun cpuPackageTempC(): Float? = readAggregatedTemp(cpuZones(), com.dfdx047.odinhub.models.HudTempMode.PACKAGE, "CPU")
    fun gpuPackageTempC(): Float? = readAggregatedTemp(gpuZones(), com.dfdx047.odinhub.models.HudTempMode.PACKAGE, "GPU")

    private fun readZoneReadings(list: List<Zone>): List<Pair<String?, Float>> {
        if (list.isEmpty()) return emptyList()
        val out = mutableListOf<Pair<String?, Float>>()
        for (z in list) {
            if (z.direct) {
                HudMath.parseThermalZoneTempC(readText(z.tempPath))?.let { out += z.type to it }
            }
        }
        val viaRoot = list.filterNot { it.direct }.take(MAX_ROOT_ZONES)
        if (viaRoot.isNotEmpty() && executor.outputCaptureWorks) {
            val byPath = viaRoot.associateBy { it.tempPath }
            val rawOut = rootLines.run("grep -H . " + viaRoot.joinToString(" ") { it.tempPath })
            HudMath.parseGrepH(rawOut).forEach { (path, rawVal) ->
                HudMath.parseThermalZoneTempC(rawVal)?.let { out += byPath[path]?.type to it }
            }
        }
        return out
    }

    private fun readAggregatedTemp(list: List<Zone>, mode: com.dfdx047.odinhub.models.HudTempMode, role: String): Float? =
        HudMath.aggregateTemps(readZoneReadings(list), mode, role)

    private fun zoneDirs(): List<String> {
        val local = File(THERMAL).list()?.filter { it.startsWith("thermal_zone") }
        val names = if (!local.isNullOrEmpty()) local
        else rootLines.run("ls $THERMAL").orEmpty().split(Regex("\\s+")).filter { it.startsWith("thermal_zone") }
        return names.sortedBy { it.removePrefix("thermal_zone").toIntOrNull() ?: Int.MAX_VALUE }
    }

    private fun discoverZones(): List<Zone> {
        val names = zoneDirs()
        val localTypes = names.associateWith { readText("$THERMAL/$it/type") }
        // Tipos ilegíveis sem root: pede-os todos de uma vez ao PServer.
        val missing = names.filter { localTypes[it] == null }
        val rootTypes = if (missing.isNotEmpty() && executor.outputCaptureWorks) {
            HudMath.parseGrepH(rootLines.run("grep -H . " + missing.joinToString(" ") { "$THERMAL/$it/type" }))
        } else emptyMap()
        return names.map { name ->
            val type = localTypes[name] ?: rootTypes["$THERMAL/$name/type"]
            val tempPath = "$THERMAL/$name/temp"
            Zone(name, type, HudMath.zoneRole(type), tempPath, direct = readText(tempPath) != null)
        }
    }

    /**
     * Relatório de diagnóstico dos sensores (cartão do HUD -> "Diagnóstico dos sensores"): todas
     * as zonas com o tipo, a leitura direta e a leitura por root, e quais o HUD usa. Bloqueante.
     */
    fun thermalReport(): String {
        val sb = StringBuilder()
        sb.appendLine("Odin Hub ${com.dfdx047.odinhub.BuildConfig.VERSION_NAME} — ${Build.MANUFACTURER} ${Build.MODEL} (${Build.DEVICE})")
        sb.appendLine("SoC: ${Build.SOC_MANUFACTURER} ${Build.SOC_MODEL} · board ${Build.BOARD} · Android ${Build.VERSION.RELEASE}")
        sb.appendLine("PServer: ${if (executor.pServerAvailable) "ok" else "INDISPONÍVEL"} · captura de saída: ${if (executor.outputCaptureWorks) "ok" else "NÃO"}")
        val names = zoneDirs()
        sb.appendLine("Zonas térmicas: ${names.size}")
        val rootTypes = if (executor.outputCaptureWorks && names.isNotEmpty())
            HudMath.parseGrepH(rootLines.run("grep -H . " + names.joinToString(" ") { "$THERMAL/$it/type" })) else emptyMap()
        val rootTemps = if (executor.outputCaptureWorks && names.isNotEmpty())
            HudMath.parseGrepH(rootLines.run("grep -H . " + names.joinToString(" ") { "$THERMAL/$it/temp" })) else emptyMap()
        sb.appendLine()
        sb.appendLine("zona | tipo | direto | root | uso")
        for (name in names) {
            val type = readText("$THERMAL/$name/type") ?: rootTypes["$THERMAL/$name/type"]
            val directType = readText("$THERMAL/$name/type") != null
            val direct = readText("$THERMAL/$name/temp")
            val root = rootTemps["$THERMAL/$name/temp"]
            val role = HudMath.zoneRole(type) ?: "-"
            fun fmt(raw: String?) = raw?.let { r -> HudMath.parseThermalZoneTempC(r)?.let { "%.1f°C".format(java.util.Locale.US, it) } ?: "\"$r\"" } ?: "negado"
            sb.appendLine("$name | ${type ?: "?"}${if (directType) "" else " (tipo só por root)"} | ${fmt(direct)} | ${fmt(root)} | $role")
        }
        sb.appendLine()
        val cpuZ = cpuZones()
        val gpuZ = gpuZones()
        sb.appendLine("HUD usa — CPU (${cpuZ.size}): ${cpuZ.joinToString { it.type ?: it.name }.ifEmpty { "nenhuma" }}")
        sb.appendLine("HUD usa — GPU (${gpuZ.size}): ${gpuZ.joinToString { it.type ?: it.name }.ifEmpty { "nenhuma" }}")
        sb.appendLine("Leitura CPU — Pacote: ${cpuPackageTempC()?.let { "%.1f°C".format(java.util.Locale.US, it) } ?: "--"} · Pico/Hotspot: ${cpuTempC()?.let { "%.1f°C".format(java.util.Locale.US, it) } ?: "--"}")
        sb.appendLine("Leitura GPU — Pacote: ${gpuPackageTempC()?.let { "%.1f°C".format(java.util.Locale.US, it) } ?: "--"} · Pico/Hotspot: ${gpuTempC()?.let { "%.1f°C".format(java.util.Locale.US, it) } ?: "--"}")
        sb.appendLine()
        sb.appendLine("Outros nós (direto | root):")
        val others = listOf(
            "/sys/class/power_supply/battery/capacity",
            "/sys/class/power_supply/battery/current_now",
            "/sys/class/power_supply/battery/voltage_now",
            "/sys/class/power_supply/battery/status",
            "/sys/class/power_supply/battery/temp",
            "/sys/class/kgsl/kgsl-3d0/gpu_busy_percentage",
            "/sys/class/kgsl/kgsl-3d0/gpubusy",
            "/sys/class/kgsl/kgsl-3d0/gpuclk",
            "/sys/kernel/ged/hal/gpu_utilization",
        )
        val rootOthers = if (executor.outputCaptureWorks) HudMath.parseGrepH(rootLines.run("grep -H . " + others.joinToString(" "))) else emptyMap()
        for (path in others) sb.appendLine("${path.substringAfterLast("/sys/")} | ${readText(path) ?: "negado"} | ${rootOthers[path] ?: "-"}")
        val api = BatteryReader.read(context)
        sb.appendLine("API do Android: bateria ${api.percent ?: "?"}% · ${api.watts?.let { "%.2f W".format(java.util.Locale.US, it) } ?: "? W"} · ${api.tempC ?: "?"}°C · externa=${api.externallyPowered}")
        sb.appendLine("GPU (app): ${gpuLoad()?.let { "$it%" } ?: "?"}")
        return sb.toString()
    }

    private fun cpuUsageFromIdle(): Int? {
        val nowUs = System.nanoTime() / 1000
        var idle = 0L
        var online = 0
        for (cpu in 0 until coreCount) {
            val base = "/sys/devices/system/cpu/cpu$cpu"
            if (cpu > 0 && readText("$base/online") == "0") continue
            val states = File("$base/cpuidle").listFiles { f -> f.name.startsWith("state") } ?: continue
            if (states.isEmpty()) continue
            idle += states.sumOf { readLong("${it.path}/time") ?: 0L }
            online++
        }
        if (online == 0) return null
        val previous = lastIdle
        lastIdle = idle to nowUs
        return if (previous == null) null else HudMath.cpuUsageFromIdle(idle - previous.first, nowUs - previous.second, online)
    }

    private fun readText(path: String): String? = runCatching { File(path).readText().trim() }.getOrNull()?.takeIf { it.isNotEmpty() }
    private fun readLong(path: String): Long? = readText(path)?.toLongOrNull()

    private companion object {
        const val INTERVAL_MS = 1_000L
        /** Pontos do gráfico de frame time (frames individuais quando há camada do jogo). */
        const val HISTORY = 120
        const val CPUFREQ = "/sys/devices/system/cpu/cpufreq"
        val PACKAGE = Regex("[A-Za-z0-9_.]+")

        /** Zonas de CPU (Qualcomm: cpu-*, cpuss-*; MediaTek: mtktscpu, cpu_big/little, soc_max). */
        const val THERMAL = "/sys/class/thermal"
        /**
         * Limite de zonas lidas por root em cada segundo (o comando não deve crescer sem fim). O
         * Odin 3 tem 20 zonas de CPU (cpu-0-*, cpuss-0-*, cpu-1-*, cpuss-1-*): com 16 as do núcleo
         * Prime 7 (cpu-1-1-*) e cpuss-1-* ficavam de fora -- e são as que a curva da ventoinha e
         * a regra dos 90 °C mais precisam.
         */
        const val MAX_ROOT_ZONES = 24
    }
}
