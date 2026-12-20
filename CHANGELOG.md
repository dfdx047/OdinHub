# Changelog

Each version is listed in English, Portuguese, and Spanish (`v0.16+`). `scripts/release.sh` publishes the section of the version being released as the GitHub release notes.

Cada versão aparece em inglês, português e espanhol (`v0.16+`). O `scripts/release.sh` publica a seção da versão que está sendo lançada como notas da release no GitHub.

Cada versión aparece en inglés, portugués y español (`v0.16+`). `scripts/release.sh` publica la sección de la versión lanzada como notas del release en GitHub.

## v0.16.1 — Fixed Adrenotools Android HAL (`HMI`) Driver Wrapper

> Fixes the Adrenotools driver wrapper (`OdinHub-v0.16.1-FSR-Adrenotools-Driver.zip`) so emulators actually load it on Android.

### English

- **Fixed Adrenotools custom driver loading (`HMI` Android HAL ABI):** In `v0.16`, `libvulkan_odinhub.so` only exported desktop ICD entry points (`vk_icdGetInstanceProcAddr`) instead of Android's `hwvulkan_module_t HMI` HAL struct (248 bytes), causing every Android emulator using `libadrenotools` to fail to load it. `libvulkan_odinhub.so` now exports the exact Android `HMI` HAL module, opens the underlying `/vendor/lib64/hw/vulkan.adreno.so` via `HMI`, uses handle-keyed instance/device dispatch (safe when `libvulkan.so` overwrites dispatch pointers), and hooks `vkCreateImage` (`VkNativeBufferANDROID`) + `vkQueueSignalReleaseImageANDROID` to run **AMD FSR1 RCAS** sharpening live on every frame.
- **Updated `meta.json` (`minApi: 28`, `Vulkan 1.4.0`):** Matches standard Adrenotools Turnip driver metadata.
- **Clear technical boundary (ZeroFG vs FSR1 RCAS):**
  - **`OdinHub-v0.16.1-FSR-Adrenotools-Driver.zip` (Android HAL `HMI` wrapper):** works in emulators supporting Custom GPU Drivers (Eden, Citron, Dolphin, ARMSX2, PPSSPP, Vita3K, Fractal) without root for **AMD FSR1 RCAS** sharpening. Because Android's `/system/lib64/libvulkan.so` owns `VkSwapchainKHR` *above* the HAL driver, a HAL wrapper cannot insert extra ZeroFG 2×/3×/4× frames into SurfaceFlinger.
  - **`libVkLayer_odinhub.so` + `VK_LAYER_ODIN_graphics.json` (Vulkan Layer):** runs **ZeroFG v1.3 (2×/3×/4×) + FSR1 RCAS** at `vkQueuePresentKHR` *above* the swapchain — usable in **Wine/Winlator/GameNative** (`implicit_layer.d`) and in **debuggable Android apps** (`gpu_debug_layers`). On stock Android 15 (`ro.debuggable=0`), `libvulkan.so` restricts layers to debuggable apps only.

### Português (Brasil)

- **Corrigido carregamento do driver Adrenotools (ABI `HMI` Android HAL):** Na `v0.16`, a `libvulkan_odinhub.so` exportava apenas símbolos ICD de desktop (`vk_icdGetInstanceProcAddr`) em vez da struct Android `hwvulkan_module_t HMI` (248 bytes), fazendo com que os emuladores usando `libadrenotools` não conseguissem carregar o driver. Agora a `libvulkan_odinhub.so` exporta o módulo Android `HMI` exato, abre o `/vendor/lib64/hw/vulkan.adreno.so` subjacente via `HMI`, usa dispatch indexado por handle (seguro quando a `libvulkan.so` sobrescreve os ponteiros de dispatch) e intercepta `vkCreateImage` (`VkNativeBufferANDROID`) + `vkQueueSignalReleaseImageANDROID` para rodar **AMD FSR1 RCAS** ao vivo em cada quadro.
- **`meta.json` atualizado (`minApi: 28`, `Vulkan 1.4.0`):** Compatível com o padrão dos drivers Turnip Adrenotools.
- **Limite técnico honesto (ZeroFG vs FSR1 RCAS):**
  - **`OdinHub-v0.16.1-FSR-Adrenotools-Driver.zip` (wrapper HAL `HMI`):** funciona em emuladores com suporte a Custom GPU Driver (Eden, Citron, Dolphin, ARMSX2, PPSSPP, Vita3K, Fractal) sem root para nitidez **AMD FSR1 RCAS**. Como a `/system/lib64/libvulkan.so` do Android controla o `VkSwapchainKHR` *acima* do driver HAL, um driver Adrenotools não consegue injetar quadros extras de ZeroFG 2×/3×/4× no SurfaceFlinger.
  - **`libVkLayer_odinhub.so` + `VK_LAYER_ODIN_graphics.json` (Camada Vulkan):** roda **ZeroFG v1.3 (2×/3×/4×) + FSR1 RCAS** no `vkQueuePresentKHR` *acima* do swapchain — funciona em **Wine/Winlator/GameNative** (`implicit_layer.d`) e em **apps Android debuggable** (`gpu_debug_layers`). No Android 15 de fábrica (`ro.debuggable=0`), a `libvulkan.so` bloqueia camadas em apps release da Play Store.

### Español

- **Corregida la carga del driver Adrenotools (ABI `HMI` Android HAL):** En `v0.16`, `libvulkan_odinhub.so` solo exportaba símbolos ICD de escritorio (`vk_icdGetInstanceProcAddr`) en lugar de la estructura Android `hwvulkan_module_t HMI` (248 bytes), impidiendo que los emuladores con `libadrenotools` lo cargaran. Ahora exporta el módulo Android `HMI` exacto, abre `/vendor/lib64/hw/vulkan.adreno.so` mediante `HMI`, usa dispatch por handle e intercepta `vkCreateImage` (`VkNativeBufferANDROID`) + `vkQueueSignalReleaseImageANDROID` para ejecutar **AMD FSR1 RCAS** en vivo en cada fotograma.
- **`meta.json` actualizado (`minApi: 28`, `Vulkan 1.4.0`):** Compatible con el formato estándar de drivers Turnip Adrenotools.
- **Límite técnico claro (ZeroFG vs FSR1 RCAS):**
  - **`OdinHub-v0.16.1-FSR-Adrenotools-Driver.zip` (wrapper HAL `HMI`):** funciona en emuladores con soporte de Custom GPU Driver (Eden, Citron, Dolphin, ARMSX2, PPSSPP, Vita3K, Fractal) sin root para nitidez **AMD FSR1 RCAS**. Como `/system/lib64/libvulkan.so` gestiona `VkSwapchainKHR` *por encima* del driver HAL, un wrapper Adrenotools no puede insertar fotogramas extra de ZeroFG 2×/3×/4× en SurfaceFlinger.
  - **`libVkLayer_odinhub.so` + `VK_LAYER_ODIN_graphics.json` (Capa Vulkan):** ejecuta **ZeroFG v1.3 (2×/3×/4×) + FSR1 RCAS** en `vkQueuePresentKHR` *por encima* del swapchain — funciona en **Wine/Winlator/GameNative** (`implicit_layer.d`) y en **apps Android debuggable** (`gpu_debug_layers`).

## v0.16 — ZeroFG v1.3, AMD FSR1 RCAS, HUD SoC Temp Fix & Hide Sidebar Handle

> Real Vulkan graphics engine built in (**ZeroFG v1.3** frame generation + **AMD FSR1 RCAS** sharpening), **Adrenotools custom driver wrapper** included in the release assets, fixed **SoC temperature** readings in the Performance HUD, **Hexagon NPU/CDSP hardware diagnostics**, and the new **Hide sidebar handle** option (PR #2 by **@SullyvanMoura**).

### English

#### New

- **ZeroFG v1.3 Frame Generation (2× / 3× / 4×):** Open-source Vulkan optical-flow frame generation (Apache-2.0) built directly into Odin Hub — no external `Lossless.dll` required. Supports 2×, 3× and 4× multiplication with configurable frame pacing, controlled live from **Display** or the in-game overlay.
- **AMD FidelityFX FSR1 RCAS (Vulkan Compute):** Contrast-adaptive sharpening pass (`Quality` / `Balanced` / `Performance` + live sharpness slider) running in Vulkan compute on the Adreno GPU (~0.17–0.20 ms on Adreno 830).
- **Adrenotools Custom Driver Wrapper (`OdinHub-v0.16-ZeroFG-FSR-Driver.zip`):** Packaged in this release and also exportable in one tap from **Display › Export Adrenotools Driver (.zip)**. Wraps your device's Vulkan driver (`vulkan.adreno.so` / Turnip) with ZeroFG v1.3 + FSR1 RCAS so **any emulator supporting Custom GPU Drivers works on Android 15 without root**.
- **Hexagon NPU / FSR4 Hardware Diagnostics:** Real-time detection of Qualcomm CDSP Device Tree lock (`remoteproc-cdsp` status), FastRPC node, `libcdsprpc`, `libQnnHtpV79Skel`, and optional user QNN/FSR4 context. Reports whether the NPU is unlocked or locked by firmware DTBO and automatically falls back to `Adreno-Vulkan-FSR1-RCAS`.
- **Real On-GPU Self-Test:** New button in **Display** that executes ZeroFG v1.3 interpolation and FSR1 RCAS directly on the device's Adreno Vulkan 1.3+ GPU, verifying interpolated motion accuracy, contrast gain, and per-frame GPU time in milliseconds.
- **Hide sidebar handle (PR #2 by @SullyvanMoura):** New option in **System › Gaming Overlay** that hides the side handle while the overlay is closed without blocking touches or gestures; physical buttons and Home gestures still open the overlay inside games.
- **HUD SoC Temperature Mode (`SoC / Package` vs `Peak diode`):** New selector in **Performance HUD** settings and in the overlay's **HUD** tab.

#### Fixes

- **Abnormal SoC temperature spikes in the HUD:** Separated Linux thermal-zone parsing (strictly millidegrees, rejecting `1..1000` sensor glitches that previously parsed as false 90–100 °C peaks) from battery decicelsius parsing. Default **SoC / Package** mode now averages the cluster subsystem sensors (`cpuss-*` / `gpuss-*`) with EMA smoothing so single-core Prime micro-bursts on the Snapdragon 8 Elite no longer cause wild +20 °C jumps in idle, while the 90 °C fan safety guard continues monitoring the real hotspot.
- **Thermal zone re-discovery:** `HudSampler` no longer permanently caches empty/unreadable thermal zones if `PServerBinder` initializes after app startup.
- **Build & dependencies cleanup:** Removed duplicate ExoPlayer 2.x dependency, redundant Room `annotationProcessor`, and deprecated API warnings.

#### What the Driver (`OdinHub-v0.16-ZeroFG-FSR-Driver.zip`) Is For & How to Use It

Android 15 user builds (`ro.debuggable=0`) block global `gpu_debug_layers` on non-debuggable apps. The **OdinHub Adrenotools Driver Wrapper** solves this **without root**: it acts as a standard custom Vulkan driver that loads the device's real Adreno driver underneath while injecting **ZeroFG v1.3** and **FSR1 RCAS** into every frame — controlled live by Odin Hub's settings and in-game overlay.

1. Download `OdinHub-v0.16-ZeroFG-FSR-Driver.zip` from this release (or tap **Display › Export Adrenotools Driver (.zip)** inside Odin Hub to save it to `Download/`).
2. In **Odin Hub › Display**, turn on **ZeroFG v1.3** (2×/3×/4×) and/or **FSR1 RCAS** (changes apply live).
3. Install the `.zip` in each emulator:
   - **Eden / Citron / Sudachi / Yuzu (Switch):** `Settings › GPU Driver Manager › Install` → pick `OdinHub-v0.16-ZeroFG-FSR-Driver.zip` → select it.
   - **Dolphin (GameCube / Wii):** `Settings › Graphics Settings › Video Backend: Vulkan` → `GPU Driver › Install` → select the `.zip`.
   - **ARMSX2 / NetherSX2 / PS2 (with Custom Driver support):** `Settings › Graphics › Renderer: Vulkan` → `Custom GPU Driver › Import` → select the `.zip`.
   - **PPSSPP (PSP):** `Settings › Graphics › Backend: Vulkan` → `Custom GPU Driver` (on builds with Adrenotools support) → select the `.zip`.
   - **Vita3K (PS Vita):** `Settings › GPU › Backend: Vulkan` → `Custom Driver › Add` → select the `.zip`.
   - **Winlator / GameNative (PC / Wine containers):** Either import the `.zip` as a Custom Driver, or drop `VK_LAYER_ODIN_graphics.json` + `libVkLayer_odinhub.so` into the container's `/usr/share/vulkan/implicit_layer.d/` and set `ENABLE_ODINHUB_GFX=1`.
   - **Debuggable Android apps / Vulkan testing:** Enable via ADB or Odin Hub (`enable_gpu_debug_layers=1`, `gpu_debug_layer_app=com.dfdx047.odinhub`, `gpu_debug_layers=VK_LAYER_ODIN_graphics`).

---

### Português (Brasil)

#### Novidades

- **ZeroFG v1.3 — Geração de Quadros (2× / 3× / 4×):** Motor open-source de geração de quadros Vulkan por fluxo óptico (Apache-2.0) embutido direto no Odin Hub — **não precisa mais de `Lossless.dll` externa**. Suporta multiplicação 2×, 3× e 4× com frame pacing ajustável, controlado ao vivo pela aba **Display** ou pelo overlay dentro do jogo.
- **AMD FidelityFX FSR1 RCAS (Vulkan Compute):** Filtro de nitidez adaptativa ao contraste (`Quality` / `Balanced` / `Performance` + slider de nitidez ao vivo) rodando via compute shader na GPU Adreno (~0,17–0,20 ms na Adreno 830).
- **Wrapper de Driver Adrenotools (`OdinHub-v0.16-ZeroFG-FSR-Driver.zip`):** Incluído nesta release e também exportável em um toque em **Display › Exportar Driver Adrenotools (.zip)**. Envolve o driver Vulkan do aparelho (`vulkan.adreno.so` / Turnip) com ZeroFG v1.3 + FSR1 RCAS, fazendo **qualquer emulador com suporte a Driver Customizado funcionar no Android 15 sem root**.
- **Diagnóstico Real da NPU Hexagon / FSR4:** Verifica em tempo real se a CDSP/NPU está bloqueada no Device Tree (`remoteproc-cdsp`), nó FastRPC, `libcdsprpc`, `libQnnHtpV79Skel` e arquivos opcionais QNN/FSR4 do usuário, caindo automaticamente para `Adreno-Vulkan-FSR1-RCAS` quando a NPU está bloqueada no firmware.
- **Teste Real na GPU (ZeroFG + RCAS):** Novo botão em **Display** que executa interpolação ZeroFG v1.3 e FSR1 RCAS diretamente na GPU Vulkan 1.3+ do aparelho, validando movimento interpolado, ganho de contraste e tempo real em milissegundos.
- **Esconder puxador lateral (PR #2 por @SullyvanMoura):** Nova opção em **Sistema › Overlay de Jogos** para ocultar o puxador lateral enquanto o painel está fechado sem bloquear toques ou gestos; botões físicos e gestos do botão Home continuam abrindo o overlay dentro dos jogos.
- **Modo de Temperatura do SoC no HUD (`SoC / Pacote` vs `Pico (Hotspot)`):** Novo seletor nas configurações do HUD e na aba **HUD** do overlay.

#### Correções

- **Temperaturas anormais do SoC no HUD:** Separada a leitura das zonas térmicas Linux (estritamente miligraus, descartando glitches `1..1000` que antes viravam picos falsos de 90–100 °C) da leitura da bateria (decigraus). O modo padrão **SoC / Pacote** usa a média dos sensores de subsistema (`cpuss-*` / `gpuss-*`) com suavização EMA, acabando com os saltos bruscos de +20 °C em idle causados por micro-picos de um núcleo Prime no Snapdragon 8 Elite. A trava de segurança de 90 °C da ventoinha continua vigiando o pico real.
- **Re-descoberta de sensores térmicos:** O `HudSampler` não trava mais em lista vazia caso o `PServerBinder` demore a responder no boot.
- **Limpeza de build e dependências:** Removidos ExoPlayer 2.x duplicado, `annotationProcessor` redundante do Room e avisos de APIs obsoletas.

#### Para Que Serve o Driver (`OdinHub-v0.16-ZeroFG-FSR-Driver.zip`) e Como Usar em Cada Lugar

No Android 15 de fábrica (`ro.debuggable=0`), o sistema bloqueia `gpu_debug_layers` globais em apps release. O **Driver Wrapper Adrenotools do Odin Hub** resolve isso **sem precisar de root**: ele funciona como um driver Vulkan customizado normal que carrega o driver real da Adreno por baixo e injeta **ZeroFG v1.3** + **FSR1 RCAS** em cada quadro — obedecendo em tempo real aos controles do Odin Hub e do overlay.

1. Baixe `OdinHub-v0.16-ZeroFG-FSR-Driver.zip` nesta release (ou toque em **Display › Exportar Driver Adrenotools (.zip)** no Odin Hub para salvar em `Download/`).
2. No **Odin Hub › Display**, ative **ZeroFG v1.3** (2×/3×/4×) e/ou **FSR1 RCAS** (as mudanças valem ao vivo).
3. Instale o `.zip` em cada emulador:
   - **Eden / Citron / Sudachi / Yuzu (Switch):** `Configurações › Gerenciador de Driver de GPU › Instalar` → escolha `OdinHub-v0.16-ZeroFG-FSR-Driver.zip` → selecione o driver.
   - **Dolphin (GameCube / Wii):** `Configurações › Gráficos › Backend de Vídeo: Vulkan` → `Driver de GPU › Instalar` → selecione o `.zip`.
   - **ARMSX2 / NetherSX2 / PS2 (com suporte a Driver Customizado):** `Configurações › Gráficos › Renderizador: Vulkan` → `Driver de GPU Customizado › Importar` → selecione o `.zip`.
   - **PPSSPP (PSP):** `Configurações › Gráficos › Backend: Vulkan` → `Driver de GPU Customizado` (em builds com Adrenotools) → selecione o `.zip`.
   - **Vita3K (PS Vita):** `Configurações › GPU › Backend: Vulkan` → `Driver Customizado › Adicionar` → selecione o `.zip`.
   - **Winlator / GameNative (PC / Wine):** Importe o `.zip` como Driver Customizado, ou coloque `VK_LAYER_ODIN_graphics.json` + `libVkLayer_odinhub.so` em `/usr/share/vulkan/implicit_layer.d/` do container com `ENABLE_ODINHUB_GFX=1`.
   - **Apps Android debuggable / testes Vulkan:** Ative via ADB ou Odin Hub (`enable_gpu_debug_layers=1`, `gpu_debug_layer_app=com.dfdx047.odinhub`, `gpu_debug_layers=VK_LAYER_ODIN_graphics`).

---

### Español

#### Novedades

- **ZeroFG v1.3 — Generación de Fotogramas (2× / 3× / 4×):** Motor open-source de generación de fotogramas Vulkan por flujo óptico (Apache-2.0) integrado directamente en Odin Hub — **sin necesidad de `Lossless.dll` externa**. Soporta multiplicación 2×, 3× y 4× con frame pacing configurable, controlado en vivo desde **Display** o desde el overlay dentro del juego.
- **AMD FidelityFX FSR1 RCAS (Vulkan Compute):** Nitidez adaptativa al contraste (`Quality` / `Balanced` / `Performance` + deslizador de nitidez en vivo) ejecutándose en compute shaders de la GPU Adreno (~0,17–0,20 ms en Adreno 830).
- **Wrapper de Driver Adrenotools (`OdinHub-v0.16-ZeroFG-FSR-Driver.zip`):** Incluido en este release y exportable con un toque en **Display › Export Adrenotools Driver (.zip)**. Envuelve el driver Vulkan real del dispositivo (`vulkan.adreno.so` / Turnip) con ZeroFG v1.3 + FSR1 RCAS para que **cualquier emulador con soporte de Custom GPU Drivers funcione en Android 15 sin root**.
- **Diagnóstico Real de NPU Hexagon / FSR4:** Comprueba en tiempo real el estado del CDSP en el Device Tree (`remoteproc-cdsp`), nodo FastRPC, `libcdsprpc`, `libQnnHtpV79Skel` y contexto QNN/FSR4 opcional del usuario, cambiando automáticamente a `Adreno-Vulkan-FSR1-RCAS` si el firmware bloquea la NPU.
- **Autotest Real en GPU (ZeroFG + RCAS):** Nuevo botón en **Display** que ejecuta ZeroFG v1.3 y FSR1 RCAS directamente en la GPU Vulkan 1.3+ del dispositivo, validando interpolación real de movimiento, ganancia de contraste y tiempo en milisegundos.
- **Ocultar pestaña lateral (PR #2 por @SullyvanMoura):** Nueva opción en **Sistema › Overlay de Juegos** para ocultar la pestaña lateral cuando el panel está cerrado sin bloquear toques ni gestos; los botones físicos y gestos del botón Home siguen abriendo el overlay dentro de los juegos.
- **Modo de Temperatura del SoC en el HUD (`SoC / Package` vs `Peak diode`):** Nuevo selector en los ajustes del HUD y en la pestaña **HUD** del overlay.

#### Correcciones

- **Picos anormales de temperatura del SoC en el HUD:** Se separó el parseo de zonas térmicas Linux (estrictamente miligrados, descartando glitches `1..1000` que antes se mostraban como falsos 90–100 °C) del de batería (decigrados). El modo por defecto **SoC / Package** promedia los sensores de subsistema (`cpuss-*` / `gpuss-*`) con suavizado EMA, eliminando los saltos bruscos de +20 °C en reposo por micro-picos de un solo núcleo Prime en Snapdragon 8 Elite, mientras la protección del ventilador a 90 °C sigue vigilando el pico real.
- **Re-detección de sensores térmicos:** `HudSampler` ya no deja las zonas vacías permanentemente si `PServerBinder` arranca más tarde.
- **Limpieza de compilación y dependencias:** Eliminados ExoPlayer 2.x duplicado, `annotationProcessor` redundante de Room y advertencias de APIs obsoletas.

#### Para Qué Sirve el Driver (`OdinHub-v0.16-ZeroFG-FSR-Driver.zip`) y Cómo Usarlo en Cada Lugar

En Android 15 de fábrica (`ro.debuggable=0`), el sistema bloquea `gpu_debug_layers` globales en apps release. El **Wrapper de Driver Adrenotools de Odin Hub** lo soluciona **sin root**: actúa como un driver Vulkan personalizado normal que carga el driver Adreno real por debajo e inyecta **ZeroFG v1.3** + **FSR1 RCAS** en cada fotograma, controlado en vivo desde Odin Hub y el overlay.

1. Descarga `OdinHub-v0.16-ZeroFG-FSR-Driver.zip` desde este release (o pulsa **Display › Export Adrenotools Driver (.zip)** en Odin Hub para guardarlo en `Download/`).
2. En **Odin Hub › Display**, activa **ZeroFG v1.3** (2×/3×/4×) y/o **FSR1 RCAS** (los cambios se aplican en vivo).
3. Instala el `.zip` en cada emulador:
   - **Eden / Citron / Sudachi / Yuzu (Switch):** `Ajustes › Gestor de Drivers GPU › Instalar` → elige `OdinHub-v0.16-ZeroFG-FSR-Driver.zip` → selecciónalo.
   - **Dolphin (GameCube / Wii):** `Ajustes › Gráficos › Motor de Vídeo: Vulkan` → `Driver GPU › Instalar` → selecciona el `.zip`.
   - **ARMSX2 / NetherSX2 / PS2 (con soporte de Custom Driver):** `Ajustes › Gráficos › Renderizador: Vulkan` → `Custom GPU Driver › Importar` → selecciona el `.zip`.
   - **PPSSPP (PSP):** `Ajustes › Gráficos › Backend: Vulkan` → `Custom GPU Driver` (en builds con Adrenotools) → selecciona el `.zip`.
   - **Vita3K (PS Vita):** `Ajustes › GPU › Backend: Vulkan` → `Custom Driver › Añadir` → selecciona el `.zip`.
   - **Winlator / GameNative (PC / Wine):** Importa el `.zip` como Custom Driver, o copia `VK_LAYER_ODIN_graphics.json` + `libVkLayer_odinhub.so` a `/usr/share/vulkan/implicit_layer.d/` del contenedor con `ENABLE_ODINHUB_GFX=1`.
   - **Apps Android debuggable / pruebas Vulkan:** Activa por ADB u Odin Hub (`enable_gpu_debug_layers=1`, `gpu_debug_layer_app=com.dfdx047.odinhub`, `gpu_debug_layers=VK_LAYER_ODIN_graphics`).

## v0.15 — Odin 2 Mini

> Odin Hub now also supports the **AYN Odin 2 Mini**. On the Odin 3 it installs over v0.14 and keeps your settings, profiles and per-game rules.

### New

- **AYN Odin 2 Mini support** (Snapdragon 8 Gen 2). Clock tables for its three CPU clusters and the Adreno 740, TDP profiles (Power Save 4.5 W, Balanced 6.5 W, Triple A 9 W, slider up to 12 W), CPU cores on/off and the thermal limit, tested on the device (firmware 1.0.0.117). On this device Odin Hub uses root through KernelSU, because SELinux blocks apps from PServerBinder there. The M1/M2 options are hidden, since the device has no rear buttons.
- **Odin 2 Mini: the firmware can no longer undo your settings.** AYN's `pservice` rewrote the CPU and GPU caps *and* floors every time the performance mode changed. Outside Stock, Odin Hub now sets its values and makes those nodes read-only; Stock hands them back to the firmware.
- **Bubble Blue theme**, inspired by the PS Vita home screen. It is the default on the Odin 2 Mini.
- **Profiles you can trust at a glance.** The profile in use is marked **✓ ACTIVE**, even when you applied the same values by hand or saved the profile before this version. Link a profile to a game, in the overlay or in per-game rules, and it is applied every time the game opens; updating the profile updates every game linked to it.
- **Selected options stand out.** The TDP / Clocks mode, the TDP profile and the clock chips are filled, outlined and marked with ✓. While Clock mode is on, the remembered TDP profile is only outlined, so it no longer looks half-selected. In the overlay, each clock row scrolls to the selected frequency.
- **HUD on one straight line.** The horizontal bar never wraps to a second line any more: the window takes the exact width of the metrics and stays on screen when you drag it to an edge. This also fixes the jumps while dragging it.
- **Active profile in the HUD:** new optional **Profile** metric (System group) shows the profile in use, the game's linked profile or "Manual".
- **A small HUD stays usable.** The minimum size is now 0.8× (it was 0.6×), and the HUD keeps a 40 dp touch area, so a tiny HUD in a corner can still be grabbed.
- **Calmer sound.** The menu music is softer and the UI sounds are subtler. On update, a music volume above 25 % and an effects volume above 35 % are lowered to those values once; a lower volume you chose is kept.

### Fixes

- The overlay now shows which global profile a game follows when the game has no rule of its own.
- Turning a CPU core back on no longer leaves its cluster capped at an old frequency.
- Saved clocks from another device or an older version snap to the nearest frequency this device supports.

### Português

> O Odin Hub agora também suporta o **AYN Odin 2 Mini**. No Odin 3 ele instala por cima da v0.14 e mantém suas configurações, perfis e regras por jogo.

- **Suporte ao AYN Odin 2 Mini** (Snapdragon 8 Gen 2). Tabelas de clock dos três clusters da CPU e da Adreno 740, perfis de TDP (Economia 4,5 W, Equilibrado 6,5 W, Triple A 9 W, slider até 12 W), núcleos da CPU liga/desliga e limite térmico, testados no aparelho (firmware 1.0.0.117). Nesse aparelho o Odin Hub usa root pelo KernelSU, porque o SELinux bloqueia o PServerBinder para os apps. As opções de M1/M2 ficam escondidas, porque o aparelho não tem botões traseiros.
- **Odin 2 Mini: o firmware não desfaz mais os seus ajustes.** O `pservice` da AYN reescrevia os limites *e* os pisos da CPU e da GPU a cada troca de modo de desempenho. Fora do Stock, o Odin Hub agora aplica os seus valores e deixa esses nós só de leitura; o Stock devolve-os ao firmware.
- **Tema Azul Bolha**, inspirado na tela inicial do PS Vita. É o padrão no Odin 2 Mini.
- **Perfis que dá para confiar só de olhar.** O perfil em uso fica marcado com **✓ ATIVO**, mesmo quando você aplicou os mesmos valores à mão ou salvou o perfil antes desta versão. Ligue um perfil a um jogo, no overlay ou nas regras por jogo, e ele é aplicado sempre que o jogo abrir; atualizar o perfil atualiza todos os jogos ligados a ele.
- **As opções escolhidas se destacam.** O modo TDP / Clocks, o perfil de TDP e os chips de clock ficam preenchidos, com borda e ✓. Com o modo Clocks ligado, o perfil de TDP guardado fica só contornado, sem parecer meio selecionado. No overlay, cada linha de clock rola até a frequência escolhida.
- **HUD numa linha reta.** A barra horizontal não quebra mais para uma segunda linha: a janela tem a largura exata das métricas e fica dentro da tela quando você a arrasta até uma borda. Isso também acaba com os saltos ao arrastar.
- **Perfil ativo no HUD:** nova métrica opcional **Perfil** (grupo Sistema), que mostra o perfil em uso, o ligado ao jogo ou "Manual".
- **HUD pequeno continua usável.** O tamanho mínimo agora é 0,8× (era 0,6×), e o HUD mantém uma área de toque de 40 dp, para um HUD pequenino num canto ainda dar para pegar.
- **Som mais calmo.** A música do menu está mais suave e os sons da interface mais discretos. Na atualização, um volume de música acima de 25 % e de efeitos acima de 35 % descem para esses valores uma vez; um volume mais baixo que você escolheu fica como está.
- **Correções:** o overlay mostra qual perfil global um jogo segue quando ele não tem regra própria; religar um núcleo da CPU não deixa mais o cluster preso numa frequência antiga; clocks salvos de outro aparelho ou de uma versão antiga vão para a frequência mais próxima que o aparelho suporta.

## v0.14 — Odin 3 edition

> **Odin 3 only.** From this version on, Odin Hub supports the AYN Odin 3 only. If you use it on an Odin 2, Thor or Retroid Pocket, stay on v0.13 and skip this update. On the Odin 3 it installs over v0.11, v0.12 or v0.13 and keeps your settings and per-game rules.

### New

- **Made for the AYN Odin 3.** Clock tables, GPU control, thermal zones and TDP profiles are tuned for its Snapdragon 8 Elite (6 + 2 Oryon cores, Adreno 830, up to 1100 MHz) and were tested on the device. TDP profiles: Power Save 7 W, Balanced 10 W, Triple A 15 W, slider up to 25 W.
- **CPU cores on/off,** globally and per game (Performance > **CPU cores**, the overlay's **Cores** tab and per-game rules). The cards show which cores are really online. CPU0 never turns off, and every core comes back online in Stock, when you leave the game and at boot.
- **Clock pinning:** pin each cluster or the GPU at its cap (floor = cap) for steady frame pacing.
- **Save as global profile:** one button in the overlay and in per-game rules copies the current settings to the global profile. **Use global** drops the game's own rule.
- **HUD controls in the overlay** (new **HUD** tab): turn it on or off, presets (FPS only, Essential, Standard, Full), each metric, layout, style, position, size and background. Changes show up live.
- **Smoother HUD:** real FPS from SurfaceFlinger, frame-time graph, smooth dragging, pinch or corner resize, new styles.
- **New themes,** in groups (Odin signature, Vibrant, Retro, System) with a visual picker.
- **New icon and boot animation.**

### Fixes

- Firmware CPU floors (perf HAL, `msm_performance`) are read from the Odin 3's own path, so the app can explain why a cap won't go lower.
- Root commands run one simple command per call, and multi-step actions (such as installing an update) run as a small script. This is more reliable with PServerBinder.
- **TDP:** a small change of the target (for example 10 to 11.4 W, or a slow drag of the slider) now moves the CPU and GPU caps right away, also while charging, when AutoTDP is paused.
- **Custom fan curve:**
  - Saving a lower curve now slows the fan down right away (it used to stay at the old speed while the temperature was steady).
  - The 90 °C safety rule now looks at the hottest sensor, CPU or GPU, not only the one the curve follows.
  - A failed temperature reading now counts as "no reading" and runs the fan at 100 %, instead of keeping the previous speed.
  - Switching from Custom to another mode no longer leaves the fan stuck at a fixed speed.
  - **Stock** in the in-game overlay now follows the global fan mode, so a global custom curve is no longer switched off inside the game.
  - The curve editor no longer hides the bottom of the graph behind the gesture bar, and the line before the first point now shows the real speed (the fan stays at that point's speed, it doesn't stop).
- The HUD can read all 20 CPU temperature sensors of the Odin 3 through PServerBinder (it stopped at 16).

### Português

> **Só para o Odin 3.** A partir desta versão o Odin Hub suporta apenas o AYN Odin 3. Se você usa num Odin 2, Thor ou Retroid Pocket, continue na v0.13 e não instale esta atualização. No Odin 3 ela instala por cima da v0.11, v0.12 ou v0.13 e mantém suas configurações e regras por jogo.

- **Feito para o AYN Odin 3.** Tabelas de clock, controle da GPU, zonas térmicas e perfis de TDP ajustados ao Snapdragon 8 Elite (6 + 2 núcleos Oryon, Adreno 830, até 1100 MHz) e testados no aparelho. Perfis de TDP: Economia 7 W, Equilibrado 10 W, Triple A 15 W, slider até 25 W.
- **Ligar e desligar núcleos da CPU,** no global e por jogo (Desempenho > **Núcleos da CPU**, aba **Núcleos** do overlay e regras por jogo). Os cartões mostram quais núcleos estão realmente ligados. O CPU0 nunca desliga, e todos voltam a ligar no Stock, quando você sai do jogo e ao ligar o aparelho.
- **Fixar clocks:** fixa cada cluster ou a GPU no teto (piso = teto), para um frame pacing estável.
- **Salvar como perfil global:** um botão no overlay e nas regras por jogo copia os ajustes atuais para o perfil global. **Usar o global** apaga a regra própria do jogo.
- **Controles do HUD no overlay** (nova aba **HUD**): ligar e desligar, predefinições (Só FPS, Essencial, Padrão, Completo), cada métrica, layout, estilo, posição, tamanho e fundo, tudo em tempo real.
- **HUD mais fluido:** FPS real do SurfaceFlinger, gráfico de frame time, arrastar suave, redimensionar com pinça ou pelo canto, estilos novos.
- **Temas novos,** em grupos (Assinatura Odin, Vibrantes, Retrô, Sistema), com seletor visual.
- **Ícone e animação de abertura novos.**
- Correções: os pisos de CPU do firmware (perf HAL, `msm_performance`) são lidos no caminho do Odin 3, então o app consegue explicar por que um limite não desce mais. Os comandos root rodam um de cada vez, e as ações com vários passos (como instalar uma atualização) rodam como um pequeno script, o que é mais confiável com o PServerBinder.
- **TDP:** uma mudança pequena do alvo (por exemplo de 10 para 11,4 W, ou arrastar o slider devagar) agora move os limites de CPU e GPU na hora, também carregando, quando o AutoTDP fica em pausa.
- **Curva da ventoinha personalizada:**
  - Salvar uma curva mais baixa agora desacelera a ventoinha na hora (antes ela ficava na velocidade antiga enquanto a temperatura não mudava).
  - A regra de segurança dos 90 °C agora olha o sensor mais quente, CPU ou GPU, e não só o que a curva segue.
  - Uma leitura de temperatura que falha agora conta como "sem leitura" e põe a ventoinha a 100 %, em vez de manter a velocidade anterior.
  - Trocar do Custom para outro modo não deixa mais a ventoinha presa numa velocidade fixa.
  - O **Stock** no overlay dentro do jogo agora segue o modo global da ventoinha, então uma curva personalizada global não é mais desligada no jogo.
  - O editor da curva não esconde mais a parte de baixo do gráfico atrás da barra de gestos, e a linha antes do primeiro ponto agora mostra a velocidade real (a ventoinha fica na velocidade desse ponto, não para).
- O HUD consegue ler pelo PServerBinder os 20 sensores de temperatura da CPU do Odin 3 (parava em 16).

## v0.13 — Custom fan curve

### New

- **Custom fan curve,** in the spirit of AYN's own fan screen (Performance › Fan Control › **Custom fan curve › Edit**):
  - Drag the points on the graph, or tap one and fine-tune it with − / + (it works with the D-pad).
  - °C or °F, and the curve can follow the CPU, the GPU or whichever is hotter.
  - Current status (CPU and GPU temperature, fan speed) and an orange dot that shows where you are on the curve.
  - CPU and GPU stress tests (60 s) to watch the curve react, plus Save and Reset.
  - Adjustable smoothing, so the fan doesn't keep speeding up and slowing down.
  - **Safety:** at 90 °C or more the fan always runs at 100 %, and if no temperature can be read the fan runs at 100 %.
  - Saving turns on the new **Custom** fan mode. It's also available in the side overlay and in per-game rules.
- Odin Hub drives the fan through the firmware's manual-speed mode. If the fan doesn't respond on your device, the editor's **Advanced** section lets you pick another firmware mode or speed unit, with a **Test** button (100 % for 5 s) to check.

### Fixes

- **AYN Thor: battery, power draw and GPU load in the HUD** (they showed `--`). This firmware doesn't let apps read the battery and GPU-load nodes. Battery %, power draw and battery temperature now come from Android's own battery API, and GPU load is read through PServerBinder.
- **AutoTDP on the Thor:** it had no power reading for the same reason, so it couldn't settle on the target. It now uses the same fallback.
- **Sensor diagnostics** also lists the battery and GPU nodes (read directly, read with root, and the Android API value).

### Português

- **Curva da ventoinha personalizada,** no estilo do ecrã de ventoinha da AYN (Desempenho › Controle de Ventoinha › **Curva da ventoinha personalizada › Editar**):
  - Arraste os pontos no gráfico, ou toque num e afine com − / + (funciona com o D-pad).
  - °C ou °F, e a curva pode seguir a CPU, a GPU ou a mais quente das duas.
  - Estado atual (temperatura da CPU e da GPU, velocidade da ventoinha) e um ponto laranja que mostra onde você está na curva.
  - Testes de stress da CPU e da GPU (60 s) para ver a curva reagir, além de Guardar e Repor.
  - Suavização ajustável, para a ventoinha não ficar acelerando e desacelerando sem parar.
  - **Segurança:** a partir de 90 °C a ventoinha vai sempre a 100 %, e se não houver leitura de temperatura também vai a 100 %.
  - Guardar liga o novo modo de ventoinha **Custom**, que também aparece no overlay lateral e nas regras por jogo.
- O Odin Hub controla a ventoinha pelo modo de velocidade manual do firmware. Se a ventoinha não responder no seu aparelho, a seção **Avançado** do editor deixa escolher outro modo ou unidade de velocidade, com um botão **Testar** (100 % durante 5 s) para confirmar.
- **AYN Thor: bateria, consumo e uso da GPU no HUD** (apareciam `--`). Este firmware não deixa os apps lerem os nós da bateria e do uso da GPU. A bateria %, o consumo e a temperatura da bateria passam a vir da API de bateria do próprio Android, e o uso da GPU é lido pelo PServerBinder.
- **AutoTDP no Thor:** pelo mesmo motivo ficava sem medição de consumo e não conseguia estabilizar no alvo. Agora usa o mesmo recurso.
- **Diagnóstico dos sensores** também lista os nós da bateria e da GPU (leitura direta, leitura com root e o valor da API do Android).

## v0.12

### Fixes

- **Missing CPU / GPU temperatures in the HUD (Thor, Retroid and other 8 Gen 2 devices):** on some firmwares the system doesn't let apps read the temperature sensors directly, and Odin Hub used to skip them. Those sensors are now read through PServerBinder, all in a single call per second. Sensor names from more kernels are also recognized.
- **New: Sensor diagnostics** in the Performance HUD card. It lists every temperature sensor on the device, with its type, whether it can be read directly or only with root, and which ones the HUD uses. **Copy** and **Share** buttons make it easy to send in a bug report.

### Português

- **Temperaturas da CPU / GPU faltando no HUD (Thor, Retroid e outros 8 Gen 2):** em alguns firmwares o sistema não deixa os apps lerem os sensores de temperatura diretamente, e o Odin Hub os ignorava. Agora esses sensores são lidos pelo PServerBinder, todos numa única chamada por segundo. Também são reconhecidos os nomes de sensores de mais kernels.
- **Novo: Diagnóstico dos sensores** no cartão do HUD de Desempenho. Lista todos os sensores de temperatura do aparelho, com o tipo, se dá para ler direto ou só com root, e quais o HUD usa. Os botões **Copiar** e **Partilhar** facilitam enviar num relato de bug.

## v0.11

> **Reinstall once.** Releases are now built and signed on the developer's machine, always with the same key, so from now on updates install over the previous version, straight from the app. Older releases were signed with a different key by GitHub, so uninstall your current Odin Hub once and install this APK.

### Fixes

- **Updates install over the old version.** Every release is signed with the same key from now on.
- **Update notification:** Odin Hub checks for new versions in the background every few hours and shows a notification. Tapping it opens the update pop-up.
- **Update pop-up:** the app checks again every time you open it (at most every 30 minutes, instead of every 6 hours).
- **HUD FPS is back,** and CPU load works too. CPU load is read from the cores' idle time (no root needed), and FPS gets its own call to the system.
- **The HUD no longer cuts off new metrics:** the window grows as you add items, and the horizontal bar wraps to a second line instead of running off the screen.
- **Screen recording from the Home button** now starts. It records the whole screen without audio and needs no app-picker dialog. Files go to `Movies/OdinHub`.
- **Double tap:** the time allowed between taps is adjustable (300 / 450 / 600 / 800 ms) in the Home Button Gestures card, and the default is a little longer than before.

### Português

> **Reinstale uma vez.** As releases passam a ser compiladas e assinadas no computador do desenvolvedor, sempre com a mesma chave, então a partir de agora as atualizações instalam por cima da versão anterior, direto pelo app. As versões antigas foram assinadas pelo GitHub com outra chave, por isso desinstale o Odin Hub atual uma vez e instale este APK.

- **As atualizações instalam por cima da versão antiga.** Todas as releases passam a ter a mesma assinatura.
- **Notificação de atualização:** o Odin Hub procura versões novas em segundo plano a cada poucas horas e mostra uma notificação. Tocar nela abre o pop-up de atualização.
- **Pop-up de atualização:** o app verifica de novo sempre que você o abre (no máximo a cada 30 minutos, em vez de 6 horas).
- **O FPS voltou ao HUD,** e o uso da CPU também funciona. O uso da CPU é lido pelo tempo ocioso dos núcleos (sem root), e o FPS tem a sua própria chamada ao sistema.
- **O HUD não corta mais as métricas novas:** a janela cresce quando você adiciona itens, e a barra horizontal quebra para uma segunda linha em vez de sair da tela.
- **A gravação de tela pelo botão Home** agora inicia. Grava a tela inteira, sem áudio e sem o diálogo de escolher app. Os vídeos ficam em `Movies/OdinHub`.
- **Toque duplo:** o tempo entre toques é ajustável (300 / 450 / 600 / 800 ms) no cartão Gestos do Botão Home, e o padrão ficou um pouco maior.

## v0.10

### Fixes

- **Glass on the tab bar:** the side tab bar (PERF / DISP / CTRL / SYS) uses the Glass material too, and the active tab gets a translucent pill.
- **Prime frequencies on the Odin 3:** the clock chips always include the three highest steps, so 4204 MHz is back between 4089 and 4320 MHz. The same applies to every cluster and device.
- **CPU load in the HUD** was showing `--%` on some setups.

### Português

- **Vidro na barra de abas:** a barra lateral (PERF / DISP / CTRL / SYS) também usa o vidro, e a aba ativa ganha uma pílula translúcida.
- **Frequências do Prime no Odin 3:** os chips de clock incluem sempre os três degraus mais altos, então o 4204 MHz voltou entre 4089 e 4320 MHz. Vale para todos os clusters e aparelhos.
- **Uso da CPU no HUD** aparecia como `--%` em alguns aparelhos.

## v0.9 — Performance HUD, Glass & Auto-update

### New

- **Performance HUD:** a MangoHud-style overlay over any app. It shows FPS and 1% low, frame time with a graph, CPU and GPU load, temperature and clocks (per cluster or per core), RAM, power draw, battery and the time. Every metric is optional, and you can pick a horizontal or vertical layout. It follows the app theme. Double-tap the HUD to hide it.
- **Glass appearance:** a Liquid Glass–style mode on top of every theme.
- **Auto-update:** a pop-up with the release notes, then a one-tap download and install.
- **TDP profiles per chip,** with steps far enough apart to feel different (Odin 3: 7 / 10 / 15 W, up to 25 W).
- **Efficiency cluster:** on the 8 Gen 2 and 865 it gets its own clock row.

### Fixes

- Missing top ("boost") CPU frequencies.
- Home button gestures (the firmware's "prevent accidental Home press" was swallowing the first press).
- First-launch screens scroll in landscape.
- The GitHub / "Check for updates" buttons no longer lead to a 404 page.

### Português

- **HUD de desempenho:** sobreposição estilo MangoHud por cima de qualquer app. Mostra FPS e 1% low, frame time com gráfico, uso, temperatura e clocks da CPU e da GPU (por cluster ou por núcleo), RAM, consumo, bateria e hora. Cada métrica é opcional, e o layout pode ser horizontal ou vertical. Segue o tema do app. Dois toques no HUD o escondem.
- **Aparência de vidro:** um modo estilo Liquid Glass por cima de qualquer tema.
- **Atualização automática:** pop-up com as novidades, e depois download e instalação num toque.
- **Perfis de TDP por chip,** com degraus bem separados (Odin 3: 7 / 10 / 15 W, até 25 W).
- **Cluster de eficiência:** no 8 Gen 2 e no 865 ganha a sua própria linha de clocks.
- **Correções:** as frequências de topo ("boost") que faltavam, os gestos do botão Home, a rolagem das telas iniciais em modo paisagem e os botões do GitHub sem 404.

## v0.8

- Multi-device support (Odin 2 family, Thor, Retroid Pocket 4 / 5 / 6 / Mini / Nova) with automatic detection, AutoTDP v2 and a general code review.
- Suporte a vários aparelhos (família Odin 2, Thor, Retroid Pocket 4 / 5 / 6 / Mini / Nova) com detecção automática, AutoTDP v2 e uma revisão geral do código.
