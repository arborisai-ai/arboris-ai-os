# Arboris OS Memory Vault — Forja 1: Estabilização Nativa (V15)

Este documento registra as lições aprendidas e as soluções arquiteturais implementadas durante a fase de estabilização da renderização soberana (Vulkan + AHB) no hardware POCO X7 Pro.

## ⚙️ Arquitetura de Renderização (Zero-Copy)
- **Engine**: Vulkan Nativo (Sovereign Engine).
- **Ponte**: `AHardwareBuffer` (AHB) em modo Zero-Copy via `ExternalMemory`.
- **Resolução de Escudo**: Pinado em **1080x2400** (Proporção 20:9). Isso evita latência de escalonamento no compositor do Android e garante mapeamento 1:1 de pixels no POCO X7 Pro.

## 🛡️ Lições do Campo de Batalha (Gotchas de Build)

### 1. Violação de ODR (One Definition Rule) em Headers de Shaders
- **Problema**: Declarar arrays `constexpr` (ex: SPIR-V constants) em arquivos `.h` incluídos em múltiplas unidades de tradução gerava erros de "multiple definition".
- **Solução**: Sempre utilizar o modificador `inline` para constantes globais em headers C++17/20+.
- **Exemplo**: `inline constexpr uint32_t my_shader_spv[] = { ... };`

### 2. Incompatibilidade NDK API 26 (ANativeWindow)
- **Problema**: `ANativeWindow_fromHardwareBuffer` e `ANativeWindow_tryAllocateBuffers` não estão disponíveis ou estão ocultos no NDK API 26.
- **Solução**: Abandone a abstração de `ANativeWindow` para escritas manuais. Utilize diretamente `AHardwareBuffer_lock` e `AHardwareBuffer_unlock` com `AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN`.
- **Dica**: Pin o header com `#define __ANDROID_API__ 26` antes dos includes do NDK para garantir visibilidade correta.

### 3. Sincronização Dart FFI (Dynamic Linking)
- **Problema**: Erro de linkagem "undefined symbol: Dart_PostInteger".
- **Solução**: Ao utilizar `dart_api_dl.h` (Dynamic Linking), as funções devem ser chamadas através do shim com o sufixo `_DL`.
- **Exemplo**: Use `Dart_PostInteger_DL(port, value)` em vez de `Dart_PostInteger`.

## 🧬 Protocolo "Blood Test" (Validação de Pipeline)
- O `AHBTextureBridge` possui o método `AHBBridge_BloodTest_PresentRed`.
- **Função**: Invadir a RAM do buffer e pintar tudo de vermelho absoluto via CPU.
- **Utilidade**: Validar se o trajeto "Memória Nativa → Textura Flutter" está aberto antes de ligar os Shaders pesados de Vulkan.

## 🌌 Forja 2: Orbe Simbionte & 4DGS
- **Raymarching**: Implementado em 64 steps com esfera delimitadora para otimização térmica.
- **Z-Buffer Híbrido**: Integração de profundidade entre o Raymarcher (SDF) e os Gaussian Splats.
- **rPPG Interaction**: O orbe pulsa em sincronia com o sinal vital via FFI.

## 🧭 Forja 3: Bússola GAIA & Grafo Social
- **Topology Engine**: Renderização de 500k arestas (`LINE_LIST`) via `UpdateSwarmEdges`.
- **Zero-Copy Swarm**: Injeção de 100k+ nós via buffers instanciados (`AuraInstanceData`) mapeados diretamente em VRAM.
- **OIR Substrate Pass**: Unificação de Gaia Planet, Auras, Edges e Splats em um único subpass de acumulação.
- **Performance**: Renderização completa em **7.2ms** (estável a 120Hz).

## ⚡ Forja 4: Harmonia Sensorial & Motor de Dirac (EM PROGRESSO)
- **Cadeia de Feedback**: Sincronização entre densidade topológica e sinais hápticos Dirac.
- **Fricção do Vazio**: Modulação Vibr-eau inversa à densidade do enxame.
- **Detecção de Massa**: Gatilhos hápticos ao cruzar clusters de alta semântica.

---
**Data:** 2026-04-22
**Status:** Matriz V15 — Forja 3 CONCLUÍDA. Forja 4 INICIADA.
**Diretiva:** "A conexão é a única física que importa."
