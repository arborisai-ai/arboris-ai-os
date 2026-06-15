#version 460 core
#include <flutter/runtime_effect.glsl>

uniform vec2 u_resolution;
uniform float u_time;
uniform float u_amplitude; // Pulse LTI scaling
uniform float u_liveness;  // 0.0 -> 1.0 (Lock Biométrico)
uniform vec3 u_color;      // Accent Color (#00AEEF)
uniform float u_face_x;      // Rastreamento FFI: Centro X (-1.0 a 1.0)
uniform float u_face_y;      // Rastreamento FFI: Centro Y (-1.0 a 1.0)
uniform float u_face_size;   // Rastreamento FFI: Tamanho da face
uniform float u_face_tracked;// Rastreamento FFI: Rosto detectado (1.0) ou não (0.0)

out vec4 fragColor;

// Função mestre de fusão de mercúrio líquido (Smooth Minimum Polinomial Cúbico)
float smin_cubic(float d1, float d2, float k) {
    float h = max(k - abs(d1 - d2), 0.0) / k;
    return min(d1, d2) - h * h * h * k * (1.0 / 6.0);
}

// Ruído procedural para distorção visco-elástica
float noise(in vec2 p) {
    return sin(p.x * 2.0 + u_time) * cos(p.y * 2.0 - u_time * 0.5);
}

void main() {
    // Normalizar coordenadas (de -1.0 a 1.0) com proteção contra divisão por zero
    float denom = min(u_resolution.x, u_resolution.y);
    if (denom < 1.0) denom = 1.0;
    vec2 uv = (FlutterFragCoord().xy * 2.0 - u_resolution) / denom;
    
    // Distorção de vidro líquido removida para manter pureza de luz e vácuo estrito
    
    // OLED Pitch Black Vácuo Absoluto (#050505)
    vec3 obsidian_black = vec3(0.0196, 0.0196, 0.0196);
    vec3 ciano_genesis   = u_color; // #00AEEF
    vec3 violeta_neural  = vec3(0.815, 0.125, 0.564); // Violeta Neural / Neon Magenta
    
    // Mistura de cor bioluminescente baseada na síncope cardíaca (amplitude)
    vec3 biometric_glow_color = mix(ciano_genesis, violeta_neural, u_amplitude);
    
    // Core Biométrico Ativo centrado na face do usuário
    // Apenas materializa-se quando a face está no sensor
    float d = 9999.0;
    float glow = 0.0;
    float fill = 0.0;
    
    if (u_face_tracked == 1.0) {
        // Coordenadas da face ajustadas para o Fragment Shader
        vec2 face_pos = vec2(u_face_x, -u_face_y);
        
        // Função de Distância Assinada da face amortecida LTI
        d = length(uv - face_pos) - (u_face_size * 0.65);
        
        // Efeito de pulsação especular (Bio-Pulse)
        float pulse_radius = 1.0 + 0.15 * u_amplitude;
        glow = (0.04 * pulse_radius) / (abs(d) + 0.04);
        glow = pow(glow, 1.4);
        
        fill = smoothstep(0.0, -0.05, d);
    }
    
    // O néon ciano/violeta acende progressivamente baseado no travamento real de vivacidade
    vec3 current_base_color = mix(obsidian_black, biometric_glow_color, u_liveness);
    
    // Fusão final de cor purificada (sem reflexos ou orbes secundários)
    vec3 col = obsidian_black;
    if (u_face_tracked == 1.0) {
        col = mix(obsidian_black, current_base_color * (glow * 1.2), glow);
        col += mix(vec3(0.0), current_base_color * (0.25 + 0.25 * u_amplitude), fill);
    }
    
    // Reflexo especular superior (efeito vidro 3D) removido para purificar a interface de login
    
    // Vinheta nas bordas para vácuo estrito
    float dist_from_center = length(FlutterFragCoord().xy / u_resolution - 0.5);
    float vignette = smoothstep(0.85, 0.35, dist_from_center);
    col *= vignette;
    
    fragColor = vec4(col, (glow + fill * 0.65) * vignette * max(u_liveness, 0.15));
}
