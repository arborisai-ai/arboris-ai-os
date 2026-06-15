# Task: Resolução de Linkagem JNI/FFI e Sincronização de Rendering no Arboris OS

Checklist de implementação e testes:

- `[x]` Pilar 1: Configurar regras cirúrgicas no `proguard-rules.pro`
- `[x]` Pilar 2 e 3: Implementar blindagem JNI em `ArborisJNI.cpp` (`SafeInvokeHapticFeedback`)
- `[x]` Pilar 4: Declarar infraestrutura de Native Ports em `arboris_ffi_bridge.cpp` e vincular ao `nativeDrawFrame` em `ArborisJNI.cpp`
- `[x]` Pilar 4: Mapear novas assinaturas FFI em `lib/core/native_bridge.dart` e `arboris_hub/lib/core/native_bridge.dart`
- `[x]` Pilar 4: Escutar a porta de callback de transição em `lib/modules/login/login_page.dart` e `arboris_hub/lib/modules/login/login_page.dart`
- `[x]` Compilar e Realizar Deploy no Dispositivo (`ignicao_soberana.ps1` e `deploy.ps1`)
- `[x]` Verificar estabilidade de rendering (sem congelamento de swapchain) e transição de login para a tela Domus
- `[x]` Gerar walkthrough.md com resultados dos testes
