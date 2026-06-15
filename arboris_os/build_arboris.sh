#!/bin/bash
# Script de Build do Arboris v15 — Soberania Nativa 3D
set -e

echo "[BUILD] Iniciando compilação do Arboris Core..."

# Definindo paths críticos
NDK_PATH=$ANDROID_NDK_HOME
CMAKE_FLAGS="-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-33 -DCMAKE_BUILD_TYPE=Release"
LINKER_FLAGS="-Wl,--export-dynamic -u DissolveNode -u Get4DRenderBuffer"

# Limpeza e preparo do diretório JNI
mkdir -p android/app/src/main/jniLibs/arm64-v8a/

# Executar CMake para geração do .so
cmake -S . -B build $CMAKE_FLAGS -DCMAKE_SHARED_LINKER_FLAGS="$LINKER_FLAGS"
cmake --build build --config Release

# Empacotamento forçado para garantir presença no APK
cp build/libarboris_core.so android/app/src/main/jniLibs/arm64-v8a/

echo "[BUILD] Binário cristalizado com sucesso em android/app/src/main/jniLibs/arm64-v8a/libarboris_core.so"
echo "[BUILD] Pronto para deploy no Logcat."
