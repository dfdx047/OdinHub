// SPDX-License-Identifier: MIT
// Copyright (c) 2026 DFD (dfdx047)

package com.dfdx047.odinhub.tools.hardware

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class GraphicsEngineTest {

    @Test
    fun `NpuProbeResult interpreta corretamente CDSP bloqueada no Odin 3`() {
        val raw = """
            dt_cdsp_status=no
            cdsp_remoteproc_running=0
            fastrpc_cdsp_node=0
            libcdsprpc=1
            vendor_htp_skel=1
            user_qnn_runtime=0
            user_fsr4_context=0
            npu_unlocked=0
            fsr4_npu_ready=0
            active_upscaler_backend=Adreno-Vulkan-FSR1-RCAS
        """.trimIndent()
        val res = NpuProbeResult.parse(raw)
        assertEquals("no", res.dtCdspStatus)
        assertFalse(res.cdspRemoteprocRunning)
        assertTrue(res.libCdspRpc)
        assertTrue(res.vendorHtpSkel)
        assertFalse(res.npuUnlocked)
        assertFalse(res.fsr4NpuReady)
        assertEquals("Adreno-Vulkan-FSR1-RCAS", res.activeUpscalerBackend)
    }

    @Test
    fun `NpuProbeResult interpreta corretamente CDSP desbloqueada com FSR4 QNN`() {
        val raw = """
            dt_cdsp_status=ok
            cdsp_remoteproc_running=1
            fastrpc_cdsp_node=1
            libcdsprpc=1
            vendor_htp_skel=1
            user_qnn_runtime=1
            user_fsr4_context=1
            npu_unlocked=1
            fsr4_npu_ready=1
            active_upscaler_backend=Hexagon-HTP-FSR4
        """.trimIndent()
        val res = NpuProbeResult.parse(raw)
        assertTrue(res.npuUnlocked)
        assertTrue(res.fsr4NpuReady)
        assertEquals("Hexagon-HTP-FSR4", res.activeUpscalerBackend)
    }

    @Test
    fun `GraphicsSelfTestResult interpreta PASS e tempos reais da GPU`() {
        val raw = """
            status=PASS
            gpu=Adreno (TM) 830
            vk_api=1.3
            zerofg_pass=1
            zerofg_ms=2.45
            zerofg_centroid_x=240.1 (expected ~240.0 between A=208 and B=272)
            rcas_pass=1
            rcas_ms=0.31
            rcas_edge_contrast=60->88
        """.trimIndent()
        val res = GraphicsSelfTestResult.parse(raw)
        assertTrue(res.passed)
        assertEquals("Adreno (TM) 830", res.gpuName)
        assertEquals("1.3", res.vkApi)
        assertTrue(res.zeroFgPassed)
        assertEquals(2.45, res.zeroFgMs, 0.01)
        assertTrue(res.rcasPassed)
        assertEquals(0.31, res.rcasMs, 0.01)
        assertEquals("60->88", res.rcasEdgeContrast)
    }

    @Test
    fun `parseTelemetry interpreta telemetria viva da camada Vulkan`() {
        val raw = """
            backend=ZeroFG-v1.3+Adreno
            resolution=1920x1080
            zerofg_enabled=1
            zerofg_ready=1
            zerofg_multiplier=2
            fsr_enabled=1
            fsr_ready=1
            real_frames=60
            generated_frames=59
            rcas_frames=60
            last_zerofg_ms=2.81
            last_rcas_ms=0.42
            last_error=
        """.trimIndent()
        val t = GraphicsEngineManager.parseTelemetry(raw)
        assertEquals("ZeroFG-v1.3+Adreno", t.backend)
        assertEquals("1920x1080", t.resolution)
        assertTrue(t.zeroFgReady)
        assertTrue(t.fsrReady)
        assertEquals(60L, t.realFrames)
        assertEquals(59L, t.generatedFrames)
        assertEquals(60L, t.rcasFrames)
        assertEquals(2.81, t.lastZeroFgMs, 0.01)
        assertEquals(0.42, t.lastRcasMs, 0.01)
    }

    @Test
    fun `metadados Adrenotools contem biblioteca correta`() {
        assertTrue(GraphicsEngineManager.ADRENOTOOLS_META_JSON.contains("\"libraryName\": \"libvulkan_odinhub.so\""))
        assertTrue(GraphicsEngineManager.IMPLICIT_LAYER_MANIFEST_JSON.contains("VK_LAYER_ODIN_graphics"))
    }
}
