# Plano de Implementação: Esferas Proativas, Deformações Biométricas e Login Automático no Módulo Despertar

Este plano detalha a transição do Módulo Despertar (Liquid Heart) de um fluxo de login reativo (estático com arrasto manual) para um sistema de **Soberania Biométrica Proativa**. Sob esta nova arquitetura, o enxame de esferas 3D age de forma proativa (buscando o rosto), converge e se deforma em tempo real baseado nas assinaturas biométricas e hemodinâmicas do utilizador (rPPG), e efetua o login automaticamente.

## User Review Required

> [!IMPORTANT]
> - **Morte à Fricção (Login Automático):** A verificação de login será totalmente automatizada. Assim que a varredura hemodinâmica facial (`_scanProgress`) atingir 100% sob vivacidade validada (`_liveness >= 0.85`), a transição para a tela `Domus` será disparada de forma imediata e assíncrona, eliminando a exigência do gesto de arrasto vertical (swipe) do orbe central.
> - **Modo de Busca Dinâmica (Enxame Proativo):** Se a câmera não detectar uma face (`faceTracked == false`), as esferas não encolherão ou ficarão estáticas. Elas sofrerão uma perturbação orbital trigonométrica tridimensional contínua (enxame fluido), flutuando ativamente em torno do centro como um organismo à procura de uma semente biológica.
> - **Deformação Cardiovascular Dinâmica (rPPG):** Quando a face for detectada, o enxame se ordenará de volta à máscara e sofrerá deformações pulsantes tridimensionais (ao longo das normais dos vértices) em perfeita sincronia com a onda sistólica/hemodinâmica (`_amplitude`) do rPPG, gerando um efeito de esculpimento orgânico em tempo real.

## Open Questions

> [!NOTE]
> Para obter detalhes matemáticos e diretrizes de deep research, consulte o artefato [questionnaire_deep_research_biometrics.md](file:///C:/Users/aiarb/.gemini/antigravity-ide/brain/06ff79ad-e241-4075-8130-1afb6b79a7f8/questionnaire_deep_research_biometrics.md).

> [!WARNING]
> - **Sensibilidade Háptica de Desbloqueio:** O Choque de Dirac (ressonância háptica dupla de 232 Vpp a 230 Hz) será disparado no microssegundo da autorização automática. Deseja que a vibração seja contínua durante a fase de convergência facial final ou apenas no instante exato da liberação da swapchain?
> - **Velocidade de Escultpimento:** A varredura biométrica está calibrada para levar exatamente 2.0 segundos (a 60Hz/120Hz). A velocidade com que a máscara se deforma das esferas flutuantes para o rosto deve ser linear ou seguir um amortecimento crítico (inercial LTI)?

## Proposed Changes

### Módulo Despertar (Frontend Flutter / Dart)

---

#### [MODIFY] [login_page.dart](file:///c:/Dev/arboris_os/arboris_hub/lib/modules/login/login_page.dart)

- **Atualização na Cinemática do Loop de Quadros (`_updateLoop`)**:
  - Implementar o cálculo dinâmico da deformação tridimensional para enxame orbital proativo quando `faceTracked == false`. Usar frequências cruzadas seno/cosseno e fases exclusivas por vértice para dispersar as 289 partículas de forma harmônica na tela.
  - Implementar a transição suave de colapso do enxame para a máscara facial genérica no instante em que `faceTracked` vira `true` (usando `_scanProgress` para amortecer e zerar o deslocamento caótico orbital).
  - Adicionar o algoritmo de deformação biométrica baseada em normais de vértice acelerada pelo pulso cardíaco rPPG. Cada ponto da malha sofrerá micro-desvios radiais sincronizados com `_amplitude` e a coordenada $Y$ do ponto para simular ondas hemodinâmicas cruzando a máscara do rosto.
  - Substituir a lógica de conclusão de varredura. Quando `_scanProgress == 1.0` e `_liveness >= 0.85`, acionar `_triggerWakeupTransition()` automaticamente sem exigir o gesto de arrasto (zerar a dependência gestual do orbe).
  
- **Atualização no HUD de Texto e Estado**:
  - Mudar a mensagem default de face ausente para `"BUSCANDO ASSINATURA BIOMÉTRICA..."`.
  - Simplificar o glifo do orbe central para servir como sinalizador da área de convergência, desativando os gestos de drag (`onPanStart`, `onPanUpdate`, `onPanEnd`).

- **Atualização do FaceMeshPainter**:
  - Adaptar a pintura dos nós das esferas gaussianas para refletirem com maior fidelidade a variação de profundidade $Z$ calculada, aplicando gradientes de opacidade e tamanho baseados no pulso biológico.

---

### Verificação e Validação Técnico-Visual

## Verification Plan

### Automated Tests
- Compilar o APK Release do Arboris Hub via PowerShell na raiz do workspace:
  ```powershell
  powershell -ExecutionPolicy Bypass -File .\ignicao_soberana.ps1
  ```
- Validar que a build conclui sem warnings na compilação do Gradle ou na injeção do monólito C++ no compilador AOT do Dart.

### Manual Verification
- Iniciar o app no celular POCO X7 Pro.
- **Caso 1 (Ausência de Rosto):** Posicionar o celular na mesa e verificar se as esferas gaussianas entram no modo orbital flutuante proativo (como um enxame de mercúrio vivo girando na tela), exibindo `"BUSCANDO ASSINATURA BIOMÉTRICA..."`.
- **Caso 2 (Alinhamento de Rosto):** Posicionar a face no sensor. Verificar se as esferas orbitais convergem instantaneamente para a máscara genérica de rosto e começam a pulsar e se deformar em ondas com base na biometria e pulso hemodinâmico.
- **Caso 3 (Login Automático):** Certificar que assim que a barra de progresso atinge 100% e o status mostra `"BIOMETRIA AUTORIZADA"`, o login é efetuado automaticamente (o app vibra com o Choque de Dirac e transiciona para o Domus de imediato sem necessidade de arrastar a tela).
- Capturar tela final via ADB e gerar walkthrough com os resultados.
