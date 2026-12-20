# OdinHub ZeroFG v1.3 + AMD FSR1 RCAS Driver Guide

**English** · [Português (Brasil)](#português-brasil) · [Español](#español)

---

## English

### What is `OdinHub-v0.16-ZeroFG-FSR-Driver.zip`?

It is an **Adrenotools-compatible Vulkan Driver Wrapper** (`libvulkan_odinhub.so` + `meta.json`) built directly from Odin Hub.

- **Why does it exist?** On Android 15 `user` builds (`ro.debuggable=0`, such as the AYN Odin 3), Android's `libvulkan.so` refuses to attach global `gpu_debug_layers` to non-debuggable apps. An Adrenotools wrapper bypasses that limitation **without root**: emulators load `libvulkan_odinhub.so` as their Vulkan driver, which loads the device's real Adreno driver (`/vendor/lib64/hw/vulkan.adreno.so`) underneath and injects **ZeroFG v1.3 Frame Generation (2×/3×/4×)** and **AMD FidelityFX FSR1 RCAS** compute sharpening into `vkQueuePresentKHR`.
- **Live control:** Whenever you toggle ZeroFG, change multiplier (2×/3×/4×), toggle frame pacing, or adjust FSR1 RCAS sharpness inside **Odin Hub › Display** or the in-game overlay, the driver picks up the change live (~400 ms polling via `graphics_config.ini`, zero overhead when disabled).
- **Fail-open safety:** If a game uses an unsupported Vulkan feature or format, the wrapper falls back cleanly to direct passthrough without crashing.

### How to use it in each emulator / environment

1. **Get the driver:** Download `OdinHub-v0.16-ZeroFG-FSR-Driver.zip` from the GitHub Release **or** tap **Odin Hub › Display › Export Adrenotools Driver (.zip)** (saves to `/sdcard/Download/OdinHub-ZeroFG-FSR-Driver.zip`).
2. **Enable effects in Odin Hub:** Open **Odin Hub › Display**, turn on **ZeroFG v1.3** and/or **FSR1 RCAS**, and pick your multiplier (2× recommended for 30→60 or 60→120) and sharpness.
3. **Select the driver per emulator:**
   - **Eden / Citron / Sudachi / Yuzu (Nintendo Switch):** `Settings › GPU Driver Manager › Install` → pick the `.zip` → select **OdinHub ZeroFG v1.3 + FSR1 RCAS**.
   - **Dolphin (GameCube / Wii):** `Settings › Graphics Settings › Video Backend: Vulkan` → `GPU Driver › Install` → select the `.zip`.
   - **ARMSX2 / NetherSX2 (PS2, builds with Custom Driver):** `Settings › Graphics › Renderer: Vulkan` → `Custom GPU Driver › Import` → select the `.zip`.
   - **PPSSPP (PSP, builds with Adrenotools):** `Settings › Graphics › Backend: Vulkan` → `Custom GPU Driver` → select the `.zip`.
   - **Vita3K (PS Vita):** `Settings › GPU › Backend: Vulkan` → `Custom Driver › Add` → select the `.zip`.
   - **Winlator / GameNative (PC / Wine):** Import the `.zip` as a Custom Driver, **or** copy `VK_LAYER_ODIN_graphics.json` + `libVkLayer_odinhub.so` into the container's `/usr/share/vulkan/implicit_layer.d/` and export `ENABLE_ODINHUB_GFX=1`.
   - **Debuggable Android apps / Vulkan tests:** Set `enable_gpu_debug_layers=1`, `gpu_debug_app=<package>`, `gpu_debug_layer_app=com.dfdx047.odinhub`, `gpu_debug_layers=VK_LAYER_ODIN_graphics`.

### Note on Hexagon NPU / FSR4

Odin Hub probes `/sys/firmware/devicetree/base/soc/remoteproc-cdsp@32300000/status`, `/dev/fastrpc-cdsp*`, `libcdsprpc.so`, and `libQnnHtpV79Skel.so` at runtime. On stock AYN Odin 3 firmware, the bootloader disables the CDSP (`status = "no"`), so Odin Hub automatically reports the lock and runs **AMD FSR1 RCAS** on the Adreno GPU.

---

## Português (Brasil)

### O que é o `OdinHub-v0.16-ZeroFG-FSR-Driver.zip`?

É um **Driver Wrapper Vulkan compatível com Adrenotools** (`libvulkan_odinhub.so` + `meta.json`) gerado pelo próprio Odin Hub.

- **Para que ele serve?** No Android 15 de fábrica (`ro.debuggable=0`, como no AYN Odin 3), o sistema bloqueia camadas Vulkan globais (`gpu_debug_layers`) em apps release. O wrapper Adrenotools resolve isso **sem precisar de root**: o emulador carrega `libvulkan_odinhub.so` como seu driver Vulkan, que por baixo carrega o driver real da Adreno (`/vendor/lib64/hw/vulkan.adreno.so`) e injeta **ZeroFG v1.3 (geração de quadros 2×/3×/4×)** e **AMD FidelityFX FSR1 RCAS (nitidez adaptativa)** direto no `vkQueuePresentKHR`.
- **Controle ao vivo:** Qualquer ajuste no **Odin Hub › Display** ou no overlay dentro do jogo (ligar/desligar ZeroFG, trocar 2×/3×/4×, frame pacing ou nitidez FSR1 RCAS) passa a valer ao vivo via `graphics_config.ini`. Quando desligado, faz passthrough direto sem perda de desempenho.
- **Seguro (fail-open):** Se algum jogo usar um recurso incompatível, o driver cai automaticamente para passthrough sem travar nem dar tela preta.

### Como usar em cada lugar

1. **Obtenha o driver:** Baixe `OdinHub-v0.16-ZeroFG-FSR-Driver.zip` na Release do GitHub **ou** toque em **Odin Hub › Display › Exportar Driver Adrenotools (.zip)** (salva em `/sdcard/Download/OdinHub-ZeroFG-FSR-Driver.zip`).
2. **Ative os efeitos no Odin Hub:** Em **Odin Hub › Display**, ative **ZeroFG v1.3** e/ou **FSR1 RCAS** e ajuste o multiplicador (2× recomendado para 30→60 ou 60→120) e a nitidez.
3. **Instale o `.zip` em cada emulador:**
   - **Eden / Citron / Sudachi / Yuzu (Switch):** `Configurações › Gerenciador de Driver de GPU › Instalar` → escolha o `.zip` → ative **OdinHub ZeroFG v1.3 + FSR1 RCAS**.
   - **Dolphin (GameCube / Wii):** `Configurações › Gráficos › Backend de Vídeo: Vulkan` → `Driver de GPU › Instalar` → selecione o `.zip`.
   - **ARMSX2 / NetherSX2 (PS2 com suporte a Driver Customizado):** `Configurações › Gráficos › Renderizador: Vulkan` → `Driver de GPU Customizado › Importar` → selecione o `.zip`.
   - **PPSSPP (PSP em builds com Adrenotools):** `Configurações › Gráficos › Backend: Vulkan` → `Driver de GPU Customizado` → selecione o `.zip`.
   - **Vita3K (PS Vita):** `Configurações › GPU › Backend: Vulkan` → `Driver Customizado › Adicionar` → selecione o `.zip`.
   - **Winlator / GameNative (PC / Wine):** Importe o `.zip` como Driver Customizado, **ou** copie `VK_LAYER_ODIN_graphics.json` + `libVkLayer_odinhub.so` para `/usr/share/vulkan/implicit_layer.d/` do container com `ENABLE_ODINHUB_GFX=1`.
   - **Apps Android debuggable / testes Vulkan:** Configure `enable_gpu_debug_layers=1`, `gpu_debug_app=<pacote>`, `gpu_debug_layer_app=com.dfdx047.odinhub`, `gpu_debug_layers=VK_LAYER_ODIN_graphics`.

### Nota sobre a NPU Hexagon / FSR4

O Odin Hub verifica em tempo real `/sys/firmware/devicetree/base/soc/remoteproc-cdsp@32300000/status`, `/dev/fastrpc-cdsp*`, `libcdsprpc.so` e `libQnnHtpV79Skel.so`. No firmware original do AYN Odin 3, o bootloader desativa a CDSP (`status = "no"`), então o Odin Hub exibe esse diagnóstico claramente e usa automaticamente **AMD FSR1 RCAS** na GPU Adreno.

---

## Español

### ¿Qué es `OdinHub-v0.16-ZeroFG-FSR-Driver.zip`?

Es un **Driver Wrapper Vulkan compatible con Adrenotools** (`libvulkan_odinhub.so` + `meta.json`) compilado directamente por Odin Hub.

- **¿Para qué sirve?** En Android 15 de fábrica (`ro.debuggable=0`, como en el AYN Odin 3), el sistema bloquea capas Vulkan globales (`gpu_debug_layers`) en apps release. El wrapper Adrenotools resuelve esto **sin root**: el emulador carga `libvulkan_odinhub.so` como su driver Vulkan, que carga por debajo el driver real de Adreno (`/vendor/lib64/hw/vulkan.adreno.so`) e inyecta **ZeroFG v1.3 (generación de fotogramas 2×/3×/4×)** y **AMD FidelityFX FSR1 RCAS** directamente en `vkQueuePresentKHR`.
- **Control en vivo:** Cualquier cambio en **Odin Hub › Display** o en el overlay dentro del juego (activar/desactivar ZeroFG, multiplicador 2×/3×/4×, frame pacing o nitidez FSR1 RCAS) se aplica en vivo mediante `graphics_config.ini`. Desactivado, pasa directo sin penalización.
- **Seguro (fail-open):** Si un juego usa un formato o función incompatible, vuelve automáticamente a passthrough sin colgarse.

### Cómo usarlo en cada lugar

1. **Obtén el driver:** Descarga `OdinHub-v0.16-ZeroFG-FSR-Driver.zip` del Release en GitHub **o** pulsa **Odin Hub › Display › Export Adrenotools Driver (.zip)** (guarda en `/sdcard/Download/OdinHub-ZeroFG-FSR-Driver.zip`).
2. **Activa los efectos en Odin Hub:** En **Odin Hub › Display**, activa **ZeroFG v1.3** y/o **FSR1 RCAS** y elige el multiplicador (2× recomendado para 30→60 o 60→120) y la nitidez.
3. **Instala el `.zip` en cada emulador:**
   - **Eden / Citron / Sudachi / Yuzu (Switch):** `Ajustes › Gestor de Drivers GPU › Instalar` → elige el `.zip` → selecciona **OdinHub ZeroFG v1.3 + FSR1 RCAS**.
   - **Dolphin (GameCube / Wii):** `Ajustes › Gráficos › Motor de Vídeo: Vulkan` → `Driver GPU › Instalar` → selecciona el `.zip`.
   - **ARMSX2 / NetherSX2 (PS2 con soporte de Custom Driver):** `Ajustes › Gráficos › Renderizador: Vulkan` → `Custom GPU Driver › Importar` → selecciona el `.zip`.
   - **PPSSPP (PSP en builds con Adrenotools):** `Ajustes › Gráficos › Backend: Vulkan` → `Custom GPU Driver` → selecciona el `.zip`.
   - **Vita3K (PS Vita):** `Ajustes › GPU › Backend: Vulkan` → `Custom Driver › Añadir` → selecciona el `.zip`.
   - **Winlator / GameNative (PC / Wine):** Importa el `.zip` como Custom Driver, **o** copia `VK_LAYER_ODIN_graphics.json` + `libVkLayer_odinhub.so` a `/usr/share/vulkan/implicit_layer.d/` del contenedor con `ENABLE_ODINHUB_GFX=1`.
   - **Apps Android debuggable / pruebas Vulkan:** Configura `enable_gpu_debug_layers=1`, `gpu_debug_app=<paquete>`, `gpu_debug_layer_app=com.dfdx047.odinhub`, `gpu_debug_layers=VK_LAYER_ODIN_graphics`.

### Nota sobre la NPU Hexagon / FSR4

Odin Hub inspecciona en tiempo real `/sys/firmware/devicetree/base/soc/remoteproc-cdsp@32300000/status`, `/dev/fastrpc-cdsp*`, `libcdsprpc.so` y `libQnnHtpV79Skel.so`. En el firmware stock del AYN Odin 3 el bootloader desactiva la CDSP (`status = "no"`), por lo que Odin Hub muestra el diagnóstico real y ejecuta automáticamente **AMD FSR1 RCAS** en la GPU Adreno.
