package com.dfdx047.odinhub.models

/**
 * Interruptores de compilação para as partes mais arriscadas da app. Mudar um destes valores e
 * recompilar desliga a funcionalidade inteira sem ter de apagar código.
 *
 * - [GRAPHICS_ENGINE_AVAILABLE]: motor gráfico Vulkan (ZeroFG v1.3 + AMD FSR1 RCAS + ponte NPU),
 *   entregue como camada Vulkan (`libVkLayer_odinhub.so`) e wrapper Adrenotools (`libvulkan_odinhub.so`).
 * - [THERMAL_WRITES_ENABLED]: escritas nos trip points / modo das zonas térmicas (via PServerBinder). Se o
 *   aparelho se comportar mal, pôr a `false` torna o cartão "Limite Térmico" só de leitura.
 * - [IGNORE_TRANSIENT_WINDOWS]: o overlay ignora a cortina de notificações, heads-up, teclado e
 *   diálogos do sistema (não os trata como "saiu do jogo"). `false` volta ao comportamento antigo.
 */
object FeatureFlags {
    const val GRAPHICS_ENGINE_AVAILABLE = true
    const val THERMAL_WRITES_ENABLED = true
    const val IGNORE_TRANSIENT_WINDOWS = true
}
