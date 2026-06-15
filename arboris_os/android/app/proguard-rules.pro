# Preservar símbolos críticos de exportação dinâmica para FFI/JNI
# Estes símbolos são chamados via dlsym ou declarados para exportação no linker
-keepclassmembers class * {
    public static native <methods>;
}

# Blindagem total para o Core Engine do Arboris
-keep class ai.arboris.** { *; }

# Preservação do método reflexivo JNI na classe ArborisActivity
-keepclassmembers,includedescriptorclasses class ai.arboris.os.ArborisActivity {
    public void triggerHaptic();
}

# Manter símbolos de renderização 4D e telemetria cardíaca
-keepnames class * {
    public static native ** DissolveNode(...);
    public static native ** Get4DRenderBuffer(...);
    public static native ** ProcessHemodynamicPulse(...);
    public static native ** GetActiveTelemetry(...);
    public static native ** RecycleFlippedBuffers(...);
}

# Evitar remoção de interfaces nativas (Dica de performance)
-keepattributes Signature
-keepattributes *Annotation*
-dontwarn ai.arboris.**