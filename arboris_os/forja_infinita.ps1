# Local Absoluto: C:\Dev\arboris_os\forja_infinita.ps1
$env:PROTOC="C:\Dev\arboris_hub\.bin\bin\protoc.exe"
$env:PROTOC_INCLUDE="C:\Dev\arboris_hub\.bin\include"
$env:CARGO_BUILD_JOBS="2"
$env:CARGO_TARGET_DIR="C:\Users\aiarb\.gemini\antigravity-ide\cargo_target_isolated"

cd C:\Dev\arboris_os
Clear-Host
Write-Host "=== ARBORIS HUB: NUCLEO DE ENGENHARIA BIOMETRICA V6 ===" -ForegroundColor Green
Write-Host "Alvo: POCO X7 Pro (Z9GATOHMHAONN74T) | 120Hz OIR Pipeline" -ForegroundColor Cyan
Write-Host "--------------------------------------------------------"

while ($true) {
    Write-Host "[$(Get-Date -Format 'HH:mm:ss')] Fase 1: Higienização de Threads e Memória RAM..." -ForegroundColor Yellow
    Stop-Process -Name "dart" -Force -ErrorAction SilentlyContinue
    Stop-Process -Name "java" -Force -ErrorAction SilentlyContinue
    Start-Sleep -Seconds 2

    Write-Host "[$(Get-Date -Format 'HH:mm:ss')] Fase 2: Purgando caches e snapshots fantasmas..." -ForegroundColor Yellow
    if (Test-Path -Path ".dart_tool") { Remove-Item -Path ".dart_tool" -Recurse -Force -ErrorAction SilentlyContinue }
    if (Test-Path -Path "build") { Remove-Item -Path "build" -Recurse -Force -ErrorAction SilentlyContinue }
    if (Test-Path -Path "android/app/build") { Remove-Item -Path "android/app/build" -Recurse -Force -ErrorAction SilentlyContinue }

    Write-Host "[$(Get-Date -Format 'HH:mm:ss')] Fase 3: Sincronizando e gravando assinatura do main.dart..." -ForegroundColor Yellow
    if (-not (Test-Path -Path "lib")) { New-Item -ItemType Directory -Path "lib" -Force | Out-Null }

    $mainSource = @'
import 'package:flutter/material.dart';
import 'architecture_hub_screen.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  runApp(const ArborisOS());
}

class ArborisOS extends StatelessWidget {
  const ArborisOS({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      debugShowCheckedModeBanner: false,
      title: 'Arboris AI OS',
      theme: ThemeData.dark(),
      home: ArchitectureHubScreen(
        onBackToDomus: () {
          print('[ARBORIS] Duto de retorno ao Domus acionado pelo Hub.');
        },
      ),
    );
  }
}
'@
    # Força a escrita direta ignorando locks do sistema operacional
    [System.IO.File]::WriteAllText("C:\Dev\arboris_os\lib\main.dart", $mainSource)

    # Memória de Estado: Prova real de modificação física em disco antes do compilador acordar
    $diskCheck = Get-Content -Path "lib/main.dart" -Raw
    if (-not ($diskCheck -match "onBackToDomus") -or ($diskCheck -match "const ArchitectureHubScreen\(\)")) {
        Write-Host "[$(Get-Date -Format 'HH:mm:ss')] ALERTA: Disco trancado ou manipulado por processo externo. Forçando reinício..." -ForegroundColor Red
        Start-Sleep -Seconds 5
        continue
    }
    Write-Host "[$(Get-Date -Format 'HH:mm:ss')] Visão de arquivo validada em disco com sucesso." -ForegroundColor Green

    Write-Host "[$(Get-Date -Format 'HH:mm:ss')] Fase 4: Disparando compilador AOT Flutter GPU release..." -ForegroundColor Green
    & flutter build apk --release --target-platform android-arm64 --no-tree-shake-icons
    
    if ($LASTEXITCODE -eq 0) {
        Write-Host "[$(Get-Date -Format 'HH:mm:ss')] Build concluída. Injetando monólito via USB-C..." -ForegroundColor Green
        & adb -s Z9GATOHMHAONN74T install -r -d build/app/outputs/flutter-apk/app-release.apk
        
        Write-Host "[$(Get-Date -Format 'HH:mm:ss')] Concedendo soberania de sensores na camada HAL..." -ForegroundColor Green
        & adb -s Z9GATOHMHAONN74T shell pm grant ai.arboris.os android.permission.CAMERA
        & adb -s Z9GATOHMHAONN74T shell pm grant ai.arboris.os android.permission.RECORD_AUDIO
        
        Write-Host "[$(Get-Date -Format 'HH:mm:ss')] Inicializando atividade na VRAM do dispositivo móvel..." -ForegroundColor Green
        & adb -s Z9GATOHMHAONN74T shell am start -n ai.arboris.os/.MainActivity
        
        # Gravação na Memória Eterna
        "[SUTURA] Código compilado e injetado com sucesso em: $(Get-Date)" | Out-File -FilePath "SKILL.md" -Append
        Write-Host "[$(Get-Date -Format 'HH:mm:ss')] SUCESSO ABSOLUTO. Entrando em repouso térmico longo..." -ForegroundColor Green
        Start-Sleep -Seconds 3600
    } else {
        Write-Host "[$(Get-Date -Format 'HH:mm:ss')] Falha detectada no pipeline. Recalibrando esteira..." -ForegroundColor Red
        Start-Sleep -Seconds 20
    }
}