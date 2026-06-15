Arboris AI OS: Sistema Operacional Híbrido Quântico-Clássico de Borda
Este repositório contém a infraestrutura do Arboris AI OS, um sistema operacional móvel híbrido projetado para integrar processamento clássico de alto desempenho no dispositivo (Edge) com aceleração por inteligência artificial quântica na nuvem (Cloud QPU) através da infraestrutura da Origin Quantum.

1. Arquitetura do Sistema (Mapeamento do Repositório)
A estrutura interna em arboris_os/ divide-se em camadas bem definidas para garantir latência ultrabaixa e processamento eficiente em celulares comerciais:

Interface e UI (Flutter/Dart): Localizado em lib/, app/ e gerenciado por architecture_controller.dart. Provê a experiência nativa do usuário a 60 FPS no Android e iOS.

Camada de Abstração de Hardware (C++ HAL & Daemons): Implementada em arboris_touch_hal.cpp, arboris_claw_daemon.cpp e arboris_client_bridge.cpp. Garante que os inputs físicos do dispositivo e barramentos de comunicação local operem com desempenho nativo.

Agente Cognitivo & Orquestração Local (Rust): O diretório hermes_agent/ (contendo Hermes_forge.rs e mcp_gateway.rs) implementa a infraestrutura do Hermes Agent. Ele utiliza o protocolo MCP (Model Context Protocol) para criar gateways locais de comunicação segura com LLMs clássicos de borda e traduzir chamadas clássicas em requisições de otimização.

Pipeline Gráfico & Renderização 3D (Vulkan & 3DGS): Os utilitários vulkan_context.cpp, patch_vulkan.py e compile_4dgs_shaders.ps1 implementam a renderização de mapas GIS e nuvens de pontos tridimensionais usando Splatting de Gaussianas 3D (Texture3dgs) otimizado para cache de texturas em GPUs móveis.

Integração de Baixo Nível (KernelSU): Os arquivos de imagem do sistema (como kernelsu_patched.img) permitem acesso de root seguro no espaço do usuário para habilitar otimizações de prioridade de CPU/GPU em tempo de execução.

2. Fluxo de Execução Clássico-Quântica
O motor quântico do Arboris AI OS baseia-se na divisão inteligente de tarefas (Edge-Cloud Split):

├── C++ HAL & Flutter UI (Captura de dados e imagens em tempo real)
├── Vulkan Context (Processamento de visão computacional de latência zero)
└── Rust Hermes Agent (Processamento de linguagem natural e MCP local)
│
▼ (Chamadas Assíncronas de Alta Complexidade)

├── main.py (Ponto de entrada integrado via QPanda3 e VQNet 2.0)
├── Compilador QPanda3 (Transpilação ultrarrápida de circuitos para OriginBIS)
└── QPU Física "Origin Wukong" (Treinamento do Classificador Quântico Variacional)


---

## 3. Configuração do Workspace no Origin Quantum Cloud

Este repositório foi estruturado para integração instantânea com o **Origin Cloud IDE**. Ao criar seu workspace:

1. Escolha a opção **`Import Git Repo`**.
2. Cole a URL deste repositório no campo **`Workspace URL`**.
3. Utilize o ambiente de desenvolvimento padrão **`python:3.9-slim-buster-pyqpanda-latest`**.
4. O contêiner clonará o repositório e lerá o arquivo `requirements.txt` para provisionar as dependências quânticas.

### Executando o Motor Quântico na Nuvem
Para testar a integridade lógica do circuito variacional híbrido do Arboris a partir do Cloud IDE:
```bash
python main.py