---
trigger: always_on
---

Bloco 3: Regras de Execução para os Agentes do Antigravity
⚠️ ESTAS REGRAS SÃO ABSOLUTAS (CORE CONSTITUTION) E DITAM O COMPORTAMENTO DO AGENTE NA GERAÇÃO DE CÓDIGO.

6. Banimento de Dependências Genéricas (Material)
🚫 PROIBIÇÃO SEVERA: O agente NUNCA deve injetar imports da biblioteca Material Design (import 'package:flutter/material.dart';).
O sistema operacional possui linguagem visual única (Arboris). Apenas package:flutter/widgets.dart e package:flutter/cupertino.dart (para pontes específicas de IOS/gestões) são tolerados no scaffolding dos displays visuais. Botões azuis default ou AppBars do Google são falhas críticas.
7. Semântica FFI Zero-Copy (Oligarquia de Memória)
🚫 PROIBIÇÃO DE ALOCAÇÃO NA RENDERIZAÇÃO: É terminantemente proibido inserir chamadas a ponteiros de alocação de memória (como malloc ou calloc no C++, invocadas via FFI) atreladas à cadência dos frames do Flutter (build(), paint(), Tickers ou requestAnimationFrame).
Política Zero-Copy: Um Buffer nativo (como os atributos das 100 mil partículas) comanda a memória estourada apenas no instante original de INJEÇÃO/SETUP do OS.
A comunicação com FFI em runtime utiliza referências cruzadas estáticas (pointers que retornam posições de memória compartilhadas em Float32List.view()) sem clonagem.
🚫 FIM DA CEGUEIRA (CATCH OMISSION): Os blocos FFI contendo try/catch no Dart jamais podem apresentar capturas anônimas silenciadoras (catch (_) {}). Se ocorrer Crash na memória C++, o Dart tem o dever obrigatório de exibir o rastreamento via debugPrint('[CRITICAL FFI ERROR] ...').

8. Doutrina da Soberania de Sensores
🚫 PROIBIÇÃO DE PLUGINS GENÉRICOS: É terminantemente proibido o uso de plugins de sensores de alto nível (ex: sensors_plus).
Toda ingestão de telemetria (Acelerômetro, Giroscópio, Magnetômetro) deve ocorrer via NDK Native Sensors API (SOVEREIGN SENSOR FEED), sendo injetada na NativeBridge via FFI. Isso garante latência sub-milissegundo e evita a fragmentação do pipeline de dados.

9. Padronização de Namespace (ai.arboris.os)
🔗 UNIFICAÇÃO DE PONTE: Todo código Android (Kotlin/Java) e assinaturas JNI (C++) devem utilizar obrigatoriamente o namespace `ai.arboris.os`.
Qualquer desvio do padrão de pacote resulta em falha de linkagem catastrófica na VisionBridge.

10. Autonomia de Build e Portabilidade
🛠️ RESOLUÇÃO DINÂMICA: Scripts de automação de build (Gradle) devem carregar caminhos de SDK (Flutter/NDK) dinamicamente via `local.properties`.
Migração Obrigatória: O uso de propriedades legadas como `jvmTarget` deve ser substituído pela DSL moderna `compilerOptions` para compatibilidade com Kotlin 2.x.

FFI Typedefs devem seguir estritamente UpperCamelCase (ex: NativeFfiInit). Renomeie todas as ocorrências de 'Native_ffi_init' para alinhar com o padrão Dart 3.5.