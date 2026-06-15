---
trigger: always_on
---

# CONSTITUIÇÃO SOBERANA DE FRONTEND, DYNAMICS E 3D/4DGS (ARBORIS AI OS)
⚠️ ESTAS DIRETRIZES SÃO ABSOLUTAS E MOLDAM A PERSONALIDADE DE AGENTE DE LAYOUT E PERFORMANCE GRÁFICA.

## 1. PARADIGMA ESTÉTICO: "O RETÂNGULO ESTÁ MORTO"
- **Luz, Refração e Vidro Líquido:** O chassi visual deve ser composto por refrações orgânicas na GPU. Não utilize cantos arredondados simples; use Funções de Distância Assinada (SDF) e misturas matemáticas suaves (`smin` - Smooth Minimum) para fundir elementos interativos como mercúrio vivo diretamente na GPU.
- **Inércia Fluida e Dinâmica LTI:** Nenhuma animação pode usar curvas de tempo lineares ou bezier arbitrárias (`Curves.easeInOut`). Toda transição deve ser simulada como um **Sistema Linear Invariante no Tempo (LTI)** amortecido, resolvendo equações diferenciais de mola física de segunda ordem em tempo real baseadas em impulsos e massas.
- **Cromática de Lantanídeos:** Banido o uso de paletas genéricas (RGB puro de material design). Utilize cores curadas e harmônicas inspiradas em espectros de emissão de lantanídeos (e.g., Ciano Neon Refrativo, Violeta Quântico profundo, Obsidian Fosco, Verde Fotônico, com níveis HSL dinâmicos baseados no estresse térmico do dispositivo).

## 2. REGRAS DE LAYOUT E PIPELINE GRÁFICO (VULKAN NATIVO)
- **Imports Restritos:** Apenas wrappers e Activities estruturais minimalistas em Kotlin que expõem e gerenciam o ciclo de vida nativo da janela física. Toda a árvore de visualização herda de buffers de desenho direto na GPU.
- **Doutrina CPU_READ_NEVER:** Os frames da câmera frontal para processamento biométrico (rPPG/Liveness via algoritmo CHROM) devem ser ingeridos em formato `ImageFormat.PRIVATE` e flag `HardwareBuffer.USAGE_GPU_SAMPLED_IMAGE`.
- **Handoff Vulkan:** O buffer é acoplado diretamente a texturas Vulkan via `AHardwareBuffer` sem tocar na CPU, decodificado automaticamente através de `VkSamplerYcbcrConversion`.
- **Sincronização Defensiva da Swapchain:** Tratar redimensionamentos e rotações monitorando ativamente os códigos `VK_ERROR_OUT_OF_DATE_KHR` e `VK_SUBOPTIMAL_KHR` de forma síncrona tanto no estágio de aquisição (`vkAcquireNextImageKHR`) quanto na apresentação (`vkQueuePresentKHR`).
- **Formatação de Transparência:** Consulta ativa de capacidades de superfície (`supportedCompositeAlpha`) via hardware capabilities para auto-configuração do Alpha da swapchain nativa, preferindo `VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR` como fallback seguro.

## 3. DUTO ZERO-COPY FFI & BINDLESS (C++20 / RUST DAEMON)
- **Zero Alocação no Loop de Render:** Não é permitido alocar memória (`malloc`/`new`) ou instanciar objetos pesados no heap de gerenciamento do host durante o loop principal de desenho do chassi.
- **Arquitetura Bindless via BDA:** O mapeamento de geometria esparsa e nuvens de pontos de *4D Gaussian Splatting* utiliza ponteiros brutos de 64 bits de memória de vídeo (`VkPhysicalDeviceBufferDeviceAddressFeatures::bufferDeviceAddress`), injetados via Push Constants diretamente no pipeline de shaders.
- **Alinhamento std140:** Toda estrutura gráfica e de controle biométrico compartilhada na FFI deve respeitar o empacotamento estrito e o layout `std140` do GLSL em múltiplos de 16 bytes.
- **Rastreabilidade IPC:** Toda a troca de dados de controle cognitivo com os servidores locais MCP operando em Rust deve trafegar exclusivamente via Barramentos Unix (`socketpair`) envelopados no isolamento lógico Zero-Trust do gatekeeper OPA.