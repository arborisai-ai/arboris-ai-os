#version 450
layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oFragColor;

layout(binding = 0) uniform sampler2D uCameraTextureAHB;

// Push Constants - 8 floats (32 bytes) injetados a 120 FPS do duto nativo
layout(push_constant) uniform MotionBlock {
    vec2 device_accel;    // float 0, 1: pitch, roll
    float time;           // float 2: tempo de execução
    float amplitude;      // float 3: sinal rPPG da LTC (onda cardíaca)
    float liveness;       // float 4: nível de vivacidade biométrica
    float bpm;            // float 5: batimentos cardíacos por minuto
    float spo2;           // float 6: oxigenação sanguínea
    float touch_pressure; // float 7: pressão de toque na tela
} physical;

// Funções de Ruído procedural e simulação fractal
float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123); }
float noise(vec2 p) {
    vec2 i = floor(p); vec2 f = fract(p);
    float a = hash(i); float b = hash(i + vec2(1.0, 0.0));
    float c = hash(i + vec2(0.0, 1.0)); float d = hash(i + vec2(1.0, 1.0));
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(a, b, u.x) + (c - a) * u.y * (1.0 - u.x) + (d - b) * u.x * u.y;
}

// Alucinação Fotométrica Procedural de Mapa HDR Omnidirecional (Simulação de EnvMapNet)
// Retorna a cor HDR baseada em coordenadas de reflexão 360º (esfera)
vec3 getProceduralHDRReflection(vec3 r) {
    // Iluminação do quarto: lustre quente superior + janela fria lateral
    vec3 skyColor = vec3(0.02, 0.08, 0.18);
    vec3 groundColor = vec3(0.01, 0.02, 0.04);
    
    // Window Light (janela lateral ciano/fria)
    float windowLight = smoothstep(0.7, 1.0, dot(r, normalize(vec3(1.0, 0.2, -0.5))));
    vec3 windowColor = vec3(0.4, 0.7, 1.0) * windowLight * 4.0;
    
    // Warm Chandelier (lustre superior quente)
    float chandelier = smoothstep(0.92, 1.0, dot(r, vec3(0.0, 1.0, 0.0)));
    vec3 chandelierColor = vec3(1.2, 0.9, 0.6) * chandelier * 6.0;
    
    // Neon Ring (luz reativa de interface do OS)
    float neonRing = smoothstep(0.0, 0.2, abs(dot(r, vec3(0.0, 0.0, 1.0)) - 0.15));
    vec3 neonColor = vec3(0.0, 0.9, 0.9) * (1.0 - neonRing) * 1.5;

    return mix(groundColor, skyColor, r.y * 0.5 + 0.5) + windowColor + chandelierColor + neonColor;
}

// Mínimo Suave para mesclagem orgânica de fluidos de vidro líquido
float smin(float a, float b, float k) {
    float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
}

void main() {
    // 1. Amortecimento LTI & Micro-deslocamento reativo baseado em aceleração (120Hz)
    vec2 displacement = physical.device_accel * sin(physical.time * 2.0) * 0.015;
    vec2 uv = vTexCoord + displacement;

    // Aberração Cromática Cinética (Simula troca de lente inercial sob alta tensão)
    float transitionStress = length(physical.device_accel) * 0.08;
    vec4 camR = texture(uCameraTextureAHB, uv - vec2(transitionStress, 0.0));
    vec4 camG = texture(uCameraTextureAHB, uv);
    vec4 camB = texture(uCameraTextureAHB, uv + vec2(transitionStress, 0.0));
    vec4 camera_feed = vec4(camR.r, camG.g, camB.b, 1.0);

    // 2. Simulação de Vidro Líquido (Liquid Glass) Refrativo
    vec2 p = uv * 2.0 - 1.0;
    float r2 = dot(p, p);
    
    // Distorção de refração baseada na pressão do toque
    vec2 refract_offset = vec2(0.0);
    if (physical.touch_pressure > 0.01) {
        float touch_dist = length(p);
        refract_offset = normalize(p) * (1.0 - smoothstep(0.0, 0.4, touch_dist)) * physical.touch_pressure * 0.06;
    }
    
    vec4 refracted_feed = texture(uCameraTextureAHB, uv + refract_offset);

    // 3. Fotorrealismo Simbiótico — Image-Based Lighting (IBL)
    // Calcula vetor normal para simular superfícies tridimensionais
    vec3 normal = vec3(0.0, 0.0, 1.0);
    if (r2 < 0.6) {
        normal = normalize(vec3(p, sqrt(0.6 - r2)));
    }
    
    // Vetor de visualização (ortogonal) e vetor de reflexão
    vec3 viewDir = vec3(0.0, 0.0, 1.0);
    vec3 reflectDir = reflect(-viewDir, normal);
    
    // Invocação do Mapa HDR Omnidirecional (EnvMapNet)
    vec3 hdrReflect = getProceduralHDRReflection(reflectDir);

    // BRDF Simplificado (Fresnel Schlick + Rugosidade)
    float F0 = 0.04; // Vidro dielétrico
    float cosTheta = max(0.0, dot(normal, viewDir));
    float Fresnel = F0 + (1.0 - F0) * pow(1.0 - cosTheta, 5.0);

    // 4. Lógica de BRDF Bioluminescente para a LENTE ORGÂNICA modulada por HRV
    // HRV (Heart Rate Variability): Simula oscilação respiratória atrelada ao BPM
    float breathing_frequency = (physical.bpm / 60.0) * 3.14159;
    float hrv_pulse = sin(physical.time * breathing_frequency) * physical.amplitude;

    // Modulação da rugosidade (roughness) e emissão verde floresta pelas oscilações HRV
    float bio_roughness = mix(0.15, 0.6, 0.5 + 0.5 * hrv_pulse);
    vec3 forest_glow = vec3(0.0, 0.9, 0.4) * (0.5 + 0.5 * hrv_pulse) * physical.liveness;

    // Fusão da iluminação física IBL ao sinal cardíaco real do usuário
    vec3 specular = hdrReflect * Fresnel * (1.0 - bio_roughness);
    vec3 diffuse = refracted_feed.rgb * (1.0 - Fresnel);
    
    // Brilho biofotônico neural nas bordas (SDF do orbe de vidro)
    float dist_center = length(p);
    float glow_ring = 1.0 - smoothstep(0.48, 0.52, dist_center);
    vec3 edge_bloom = forest_glow * glow_ring * 0.8;

    // Fusão final simbiótica
    vec3 color_composition = diffuse + specular + edge_bloom;

    // Aplicar névoa biofotônica roxa-neural quando o liveness estiver oscilando (IA Escaneando)
    float pulse = 0.03 * sin(physical.time * 8.0);
    vec3 neural_glow = vec3(0.1, 0.0, 0.22) * (uv.y + pulse) * (1.0 - physical.liveness);
    
    vec3 final_composition = mix(camera_feed.rgb, color_composition, physical.liveness) + neural_glow;

    oFragColor = vec4(final_composition, 1.0);
}
