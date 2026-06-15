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
    return sin(p.x * 2.5 + u_time) * cos(p.y * 2.5 - u_time * 0.7);
}

void main() {
    // Questão 2.1: Colapso do canal Alpha sob falha biométrica severa (inanição orgânica)
    if (u_amplitude < -900.0) {
        fragColor = vec4(0.0);
        return;
    }

    // Normalizar coordenadas (de -1.0 a 1.0) com proteção contra divisão por zero
    float denom = min(u_resolution.x, u_resolution.y);
    if (denom < 1.0) denom = 1.0;
    vec2 uv = (FlutterFragCoord().xy * 2.0 - u_resolution) / denom;
    
    // Distorção de vidro líquido sutil nas coordenadas
    uv += vec2(noise(uv * 3.5)) * 0.025 * (0.2 + 0.8 * u_amplitude);

    // OLED Pitch Black Vácuo Absoluto (#000000)
    vec3 obsidian_black = vec3(0.0, 0.0, 0.0);
    vec3 ciano_genesis   = u_color; 
    vec3 violeta_neural  = vec3(0.72, 0.08, 0.52); // Violeta Neural Lantanídeo
    
    // Mistura de cor bioluminescente baseada na síncope cardíaca (amplitude)
    vec3 biometric_glow_color = mix(ciano_genesis, violeta_neural, u_amplitude);
    
    // SDF do Orbe Central Inferior (âncora inercial)
    vec2 orbe_pos = vec2(0.0, -0.32);
    float pulse_scale = 1.0 + 0.08 * u_amplitude;
    float d_orbe = length(uv - orbe_pos) - (0.22 * pulse_scale);
    
    float d = d_orbe;
    
    // Se a face for rastreada, faz a fusão de mercúrio vivo via smin
    if (u_face_tracked == 1.0) {
        vec2 face_pos = vec2(u_face_x * 0.8, -u_face_y * 0.8);
        float d_face = length(uv - face_pos) - (u_face_size * 0.52);
        
        // Fusão molecular suave via smin_cubic
        d = smin_cubic(d_face, d_orbe, 0.52);
    }
    
    // Efeito de pulsação especular (Bio-Pulse Glow) - Apenas o brilho de borda, sem preenchimento opaco
    float pulse_radius = 1.0 + 0.12 * u_amplitude;
    float glow = (0.038 * pulse_radius) / (abs(d) + 0.038);
    glow = pow(glow, 1.45);
    
    // O néon ciano/violeta acende progressivamente baseado no travamento real de vivacidade
    vec3 current_base_color = mix(obsidian_black, biometric_glow_color, max(u_liveness, 0.3));
    
    // Fusão final de cor purificada (apenas o glow linear de neon nas arestas)
    vec3 col = mix(obsidian_black, current_base_color * (glow * 1.5), glow);
    
    // Vinheta nas bordas para vácuo estrito
    float dist_from_center = length(FlutterFragCoord().xy / u_resolution - 0.5);
    float vignette = smoothstep(0.9, 0.4, dist_from_center);
    col *= vignette;
    
    fragColor = vec4(col, glow * vignette * max(u_liveness, 0.28));
}
