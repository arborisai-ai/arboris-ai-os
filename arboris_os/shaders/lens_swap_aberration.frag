#version 460 core
#include <flutter/runtime_effect.glsl>

uniform vec2 u_resolution;
uniform float u_time;
uniform float u_transition; // Fator de transição (0.0 -> 1.0 -> 0.0)
uniform float u_stress_intensity; // Intensidade do estresse cinético
uniform vec3 u_color; // Cor de emissão especular (Ciano)
uniform float u_vital_alpha; // Amplitude do pulso biométrico LTC em tempo real

out vec4 fragColor;

// Smooth minimum para mesclagem orgânica de campos de força
float smin(float a, float b, float k) {
    float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
}

// Ruído pseudo-aleatório bidimensional
float hash(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

// Simulação procedural de uma grade estrutural / matriz neuronal em R^3
float getStructuralGrid(vec2 uv, float scale) {
    vec2 g = uv * scale;
    vec2 id = floor(g);
    vec2 f = fract(g);
    
    // Distorção senoidal nas linhas
    float d = 1.0;
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            vec2 neighbor = vec2(float(x), float(y));
            vec2 point = neighbor + 0.5 + 0.35 * sin(u_time + hash(id + neighbor) * 6.28);
            float dist = length(f - point);
            d = smin(d, dist, 0.4);
        }
    }
    
    // Retornar bordas de célula (grade cristalizada)
    return smoothstep(0.04, 0.0, abs(d - 0.12));
}

void main() {
    // Coordenadas normalizadas (-1.0 a 1.0) com proteção contra divisão por zero
    float denom = min(u_resolution.x, u_resolution.y);
    if (denom < 1.0) denom = 1.0;
    vec2 uv = (FlutterFragCoord().xy * 2.0 - u_resolution) / denom;
    
    // ═══════════════════════════════════════════════════════════════════════
    // 1. TENSOR DE TENSÃO 3D (BIREFRINGÊNCIA FOTOELÁSTICA)
    // ═══════════════════════════════════════════════════════════════════════
    // Definimos polos de tensão física correspondentes aos painéis e mira
    vec2 pole_sight = vec2(0.0, 0.0);
    vec2 pole_oracle = vec2(-0.7, 0.7);
    vec2 pole_manto = vec2(0.7, 0.7);
    
    float s1 = 1.0 / (length(uv - pole_sight) + 0.18);
    float s2 = 1.0 / (length(uv - pole_oracle) + 0.25);
    float s3 = 1.0 / (length(uv - pole_manto) + 0.25);
    
    // O estresse é potencializado na transição cinestésica
    float stress = (s1 * 0.4 + s2 * 0.3 + s3 * 0.3) * (1.0 + u_stress_intensity * 3.0);
    
    // Franjas de interferência cromática baseadas na tensão acumulada
    float f1 = sin(stress * 8.0 - u_time * 1.5) * 0.5 + 0.5;
    float f2 = sin(stress * 10.0 - u_time * 2.0 + 1.5) * 0.5 + 0.5;
    float f3 = sin(stress * 12.0 - u_time * 2.5 + 3.0) * 0.5 + 0.5;
    
    // Composição das cores de franja (Neon Spectrum: predominância Ciano, sem rosa)
    vec3 fringe_color = vec3(f1 * 0.15, f2 * 0.6, f3 * 0.7) + vec3(f2 * 0.05, f3 * 0.5, f1 * 0.4);
    fringe_color *= u_transition * 0.5; // Apenas visível na transição, atenuado
    
    // ═══════════════════════════════════════════════════════════════════════
    // 2. ABERRAÇÃO CROMÁTICA CINÉTICA (DESLOCAMENTO DE CANAIS)
    // ═══════════════════════════════════════════════════════════════════════
    // Deslocamento radial dependendo da distância ao centro e do u_transition
    // Amostragem com deslocamento radial (seguro contra comprimento zero)
    float shift = 0.07 * u_transition * (1.0 + u_stress_intensity * 0.5);
    float len = length(uv);
    vec2 dir = len > 0.0001 ? uv / len : vec2(0.0);
    
    // Amostragem da grade neuronal deslocada para cada canal de cor (RGB)
    float scale = 8.0 - u_transition * 2.0;
    
    // Amostragem deslocada para cada canal de cor (Aberração Cromática Cinética)
    float r = getStructuralGrid(uv + dir * shift, scale);
    float g = getStructuralGrid(uv, scale);
    float b = getStructuralGrid(uv - dir * shift, scale);
    
    // Unificação dos canais com aberração cromática e atenuação para grade sutil (~6% de intensidade)
    vec3 matrix_color = vec3(r, g, b) * 0.06;
    
    // Bioluminescência ciano padrão e brilho das conexões reativas à pulsação real LTC
    matrix_color *= u_color * (0.55 + u_vital_alpha * 0.25 + sin(u_time * 2.0) * 0.05);
    
    // ═══════════════════════════════════════════════════════════════════════
    // 3. FUSÃO FINAL E VIGNETTE DE TENSÃO
    // ═══════════════════════════════════════════════════════════════════════
    vec3 final_color = mix(matrix_color, fringe_color, u_transition * 0.6);
    
    // Glow central da mira metamórfica reativo ao batimento biológico (atenuado para transparência)
    float center_glow = 0.03 / (length(uv) + 0.08);
    final_color += u_color * center_glow * (0.12 + u_vital_alpha * 0.15 + u_transition * 0.3);
    
    // Vinheta inercial reativa nas bordas
    float vignette = smoothstep(2.0, 0.45, length(uv));
    final_color *= vignette;
    
    // Efeito de escurecimento/abocanhamento cinestésico na transição
    float scanline = sin(uv.y * 300.0) * 0.04 * u_transition;
    final_color -= vec3(scanline);
    
    // Translucidez baseada na intensidade de cor para permitir a visualização do sob-leito de câmera nativa
    float alpha = max(max(final_color.r, final_color.g), final_color.b);
    alpha *= 0.6; // Cap de opacidade para garantir que a câmera domine visualmente
    fragColor = vec4(final_color, clamp(alpha, 0.0, 0.65));
}


