# OdinHub Vulkan Graphics Guide (AMD FSR1 RCAS Driver & ZeroFG v1.3 Layer)

**English** · [Português (Brasil)](#português-brasil) · [Español](#español)

---

## English

### Two distinct binaries — what each one actually does

| Asset | Interface | What it runs | Where it works |
|---|---|---|---|
| `OdinHub-v0.16.1-FSR-Adrenotools-Driver.zip` (`libvulkan_odinhub.so`) | Android Vulkan HAL (`HMI` / `hwvulkan_module_t`) | **AMD FSR1 RCAS** live compute sharpening at `vkQueueSignalReleaseImageANDROID` | Any emulator supporting Adrenotools Custom GPU Drivers (Eden, Citron, Dolphin, ARMSX2, PPSSPP, Vita3K, Fractal) — **no root required** |
| `libVkLayer_odinhub.so` + `VK_LAYER_ODIN_graphics.json` | Vulkan Loader Layer (`VK_LAYER_ODIN_graphics`) | **ZeroFG v1.3 (2×/3×/4× Frame Gen) + AMD FSR1 RCAS** at `vkQueuePresentKHR` | **Wine/Winlator/GameNative** (`implicit_layer.d`) and **debuggable Android apps** (`gpu_debug_layers`) |

> **Why ZeroFG 2×/3×/4× cannot run inside an Adrenotools driver on Android:** Android's `/system/lib64/libvulkan.so` owns `VkSwapchainKHR` and `ANativeWindow` *above* the HAL driver. A HAL wrapper (`HMI`) only receives one `vkQueueSignalReleaseImageANDROID` call per real frame (perfect for in-place **FSR1 RCAS** sharpening, but cannot enqueue extra generated frames). Frame generation requires sitting *above* `VkSwapchainKHR` (Vulkan Layer or native emulator integration).

### How to use the Adrenotools FSR1 RCAS driver
1. Download `OdinHub-v0.16.1-FSR-Adrenotools-Driver.zip` from the Release (or tap **Odin Hub › Display › Export Adrenotools Driver (.zip)**).
2. Turn on **FSR1 RCAS** in **Odin Hub › Display** and adjust sharpness live.
3. Install the `.zip` in your emulator's **GPU Driver Manager** (Eden / Citron / Dolphin / ARMSX2 / PPSSPP / Vita3K) and select **OdinHub Adreno Wrapper (FSR1 RCAS)**.

---

## Português (Brasil)

### Dois binários distintos — o que cada um faz de verdade

| Arquivo | Interface | O que roda | Onde funciona |
|---|---|---|---|
| `OdinHub-v0.16.1-FSR-Adrenotools-Driver.zip` (`libvulkan_odinhub.so`) | Android Vulkan HAL (`HMI` / `hwvulkan_module_t`) | **AMD FSR1 RCAS** (nitidez adaptativa Vulkan Compute no `vkQueueSignalReleaseImageANDROID`) | Qualquer emulador com suporte a Driver Customizado Adrenotools (Eden, Citron, Dolphin, ARMSX2, PPSSPP, Vita3K, Fractal) — **sem root** |
| `libVkLayer_odinhub.so` + `VK_LAYER_ODIN_graphics.json` | Vulkan Loader Layer (`VK_LAYER_ODIN_graphics`) | **ZeroFG v1.3 (Frame Gen 2×/3×/4×) + AMD FSR1 RCAS** no `vkQueuePresentKHR` | **Wine/Winlator/GameNative** (`implicit_layer.d`) e **apps Android debuggable** (`gpu_debug_layers`) |

> **Por que o ZeroFG 2×/3×/4× não roda dentro de um driver Adrenotools no Android:** a `/system/lib64/libvulkan.so` do Android controla o `VkSwapchainKHR` e a `ANativeWindow` *acima* do driver HAL. Um wrapper HAL (`HMI`) só recebe uma chamada `vkQueueSignalReleaseImageANDROID` por quadro real (ideal para nitidez **FSR1 RCAS** in-place, mas não consegue enfileirar quadros extras gerados no SurfaceFlinger). Geração de quadros exige rodar *acima* do `VkSwapchainKHR` (Camada Vulkan ou integração direta no emulador).

### Como usar o driver Adrenotools FSR1 RCAS
1. Baixe `OdinHub-v0.16.1-FSR-Adrenotools-Driver.zip` da Release (ou toque em **Odin Hub › Display › Exportar Driver Adrenotools (.zip)**).
2. Ative **FSR1 RCAS** em **Odin Hub › Display** e ajuste a nitidez ao vivo.
3. Instale o `.zip` no **Gerenciador de Drivers de GPU** do emulador (Eden / Citron / Dolphin / ARMSX2 / PPSSPP / Vita3K) e selecione **OdinHub Adreno Wrapper (FSR1 RCAS)**.

---

## Español

### Dos binarios distintos — qué hace cada uno realmente

| Archivo | Interfaz | Qué ejecuta | Dónde funciona |
|---|---|---|---|
| `OdinHub-v0.16.1-FSR-Adrenotools-Driver.zip` (`libvulkan_odinhub.so`) | Android Vulkan HAL (`HMI` / `hwvulkan_module_t`) | **AMD FSR1 RCAS** (nitidez adaptativa Vulkan Compute en `vkQueueSignalReleaseImageANDROID`) | Cualquier emulador con soporte de Custom GPU Drivers Adrenotools (Eden, Citron, Dolphin, ARMSX2, PPSSPP, Vita3K, Fractal) — **sin root** |
| `libVkLayer_odinhub.so` + `VK_LAYER_ODIN_graphics.json` | Vulkan Loader Layer (`VK_LAYER_ODIN_graphics`) | **ZeroFG v1.3 (Frame Gen 2×/3×/4×) + AMD FSR1 RCAS** en `vkQueuePresentKHR` | **Wine/Winlator/GameNative** (`implicit_layer.d`) y **apps Android debuggable** (`gpu_debug_layers`) |

### Cómo usar el driver Adrenotools FSR1 RCAS
1. Descarga `OdinHub-v0.16.1-FSR-Adrenotools-Driver.zip` del Release (o pulsa **Odin Hub › Display › Export Adrenotools Driver (.zip)**).
2. Activa **FSR1 RCAS** en **Odin Hub › Display** y ajusta la nitidez en vivo.
3. Instala el `.zip` en el **Gestor de Drivers GPU** de tu emulador (Eden / Citron / Dolphin / ARMSX2 / PPSSPP / Vita3K) y selecciona **OdinHub Adreno Wrapper (FSR1 RCAS)**.
