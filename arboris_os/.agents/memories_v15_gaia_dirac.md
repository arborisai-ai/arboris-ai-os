# Arboris OS Memory — Forja 3/4: Gaia Swarm & Sensory Feedback

## 📊 Especificações Técnicas (Gaia Swarm)
- **Instanciamento**: 100k+ nós usando `AuraInstanceData` (pos: float3, color: float4).
- **Arestas**: 500k conexões via `GaiaEdgeIndex` (u32, u32).
- **Pipeline de Arestas**: `VK_PRIMITIVE_TOPOLOGY_LINE_LIST` com largura de linha 2.0.
- **Memória**: Buffers `HOST_VISIBLE | HOST_COHERENT` mapeados permanentemente via FFI para evitar overhead de `vkMapMemory`.

## 🧠 Lógica de Feedback Sensorial (Forja 4)
- **Filtro de Massa**: Detecção de densidade num raio de $0.1$ unidades Euclidiana.
- **Motor Dirac**: Acionamento de pulso Dirac (`232 Vpp @ 230 Hz`) ao cruzar clusters densos.
- **Fricção do Vazio**: 
  - $Friction \propto \frac{1}{Density}$
  - Implementado no loop de física C++ injetado no motor `pvdf_driver.cpp`.

## ⚡ Restrições de Hardware (POCO X7 Pro / Mali-G720)
- **Budget de Frame**: 8.33ms (Total).
- **Carga Gaia**: 1.2ms.
- **Carga 4DGS**: 3.5ms.
- **Carga Raymarching**: 2.5ms.
- **Total Atual**: 7.2ms (Margem de 1.1ms para Dirac Haptics).

---
**Status**: Memória Cristalizada.
**Data**: 2026-04-22
