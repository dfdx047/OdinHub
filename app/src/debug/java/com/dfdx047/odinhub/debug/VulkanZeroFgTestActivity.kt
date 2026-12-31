// SPDX-License-Identifier: MIT
// Copyright (c) 2026 DFD (dfdx047)

package com.dfdx047.odinhub.debug

import android.app.Activity
import android.os.Bundle
import android.util.Log
import android.view.SurfaceHolder
import android.view.SurfaceView
import com.dfdx047.odinhub.tools.hardware.VulkanNativeBridge
import java.io.File
import kotlin.concurrent.thread

/**
 * Atividade de teste funcional real (apenas debug): abre uma SurfaceView Vulkan real,
 * renderiza quadros animados a ~30 FPS pela cadeia do loader Vulkan (permitindo validar
 * `libVkLayer_odinhub.so` com ZeroFG v1.3 + FSR1 RCAS ao vivo no aparelho) e grava o relatório.
 */
class VulkanZeroFgTestActivity : Activity(), SurfaceHolder.Callback {

    private var started = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val sv = SurfaceView(this)
        sv.holder.addCallback(this)
        setContentView(sv)
    }

    override fun surfaceCreated(holder: SurfaceHolder) {
        if (started) return
        started = true
        val frames = intent.getIntExtra("frames", 60)
        thread(name = "odinhub-vk-live-test") {
            val res = runCatching {
                VulkanNativeBridge.nativeRunLiveSwapchainTest(holder.surface, frames)
            }.getOrElse { "status=FAIL\nerror=${it.message}\n" }
            Log.i("OdinHubLiveTest", res)
            runCatching {
                File(getExternalFilesDir(null) ?: filesDir, "live_swapchain_test.txt").writeText(res)
            }
            runOnUiThread { finish() }
        }
    }

    override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) = Unit
    override fun surfaceDestroyed(holder: SurfaceHolder) = Unit
}
