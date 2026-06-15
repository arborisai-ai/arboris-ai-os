#version 450
layout(location = 0) out vec4 outColor;

// Push Constants - Alinhamento determinístico correspondente ao C++ (12 floats)
layout(push_constant) uniform PushConstants {
    float pitch;
    float roll;
    float time;
    float amplitude;
    float liveness;
    float bpm;
    float spo2;
    float render_mode;
    float touch_x;
    float touch_y;
    float touch_pressure;
    float thermal_stress_factor; // Substitui o padding legado ocupando exatos 4 bytes
} pc;

layout(set = 0, binding = 0) uniform sampler2D texCamera;

// Funções de Ruído Procedural
float hash(vec2 p) { return fract(sin(dot(p, vec2(123.34, 456.21))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p); vec2 f = fract(p);
    float a = hash(i); float b = hash(i + vec2(1.0, 0.0));
    float c = hash(i + vec2(0.0, 1.0)); float d = hash(i + vec2(1.0, 1.0));
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(a, b, u.x) + (c - a) * u.y * (1.0 - u.x) + (d - b) * u.x * u.y;
}
float fbm(vec2 p) {
    float v = 0.0; float a = 0.5;
    for (int i = 0; i < 5; i++) { v += a * noise(p); p *= 2.0; a *= 0.5; }
    return v;
}

// Equação Polinomial de Mínimo Suave (smin) para fusão orgânica
float smin(float a, float b, float k) {
    float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
}

// SDF de Esfera em R^3
float sdSphere(vec3 p, float r) {
    return length(p) - r;
}

// SDF de Caixa Arredondada em R^3 (Round Box)
float sdRoundBox(vec3 p, vec3 b, float r) {
    vec3 q = abs(p) - b + r;
    return length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0) - r;
}

// Mapa de Distância do Cenário 3D
float map(vec3 p) {
    // 1. Orbe principal modulado por batimentos cardíacos (BPM)
    float is_alive = smoothstep(0.15, 0.7, pc.liveness);
    float pulse = sin(pc.bpm * 0.08 + pc.liveness * 0.5) * 0.5 + 0.5;
    float radius1 = (mix(0.18, 0.38, is_alive) + pulse * 0.08 * is_alive) * pc.thermal_stress_factor;
    float d1 = sdSphere(p, radius1);

    // 2. Extrusão convexa por toque na tela (SDF de Toque)
    vec2 touch_pos = (vec2(pc.touch_x, pc.touch_y) * 2.0) - 1.0;
    touch_pos.y *= (1220.0 / 2712.0); // Aspect Ratio Correct
    vec3 touch_c = vec3(touch_pos, -0.05 * pc.touch_pressure); // Puxa em Z
    float radius2 = 0.12 * pc.touch_pressure * pc.thermal_stress_factor;
    float d2 = sdSphere(p - touch_c, radius2);

    // 3. Painel Inferior (Dock/Menu Orbital) - Flutua em Z3 (Sovereign Float)
    // Modulado por touch_pressure (extrusão convexa)
    vec3 panel_pos = vec3(0.0, -0.65, -0.05 - 0.08 * pc.touch_pressure);
    vec3 panel_size = vec3(0.38, 0.07, 0.02 + 0.03 * pc.touch_pressure) * pc.thermal_stress_factor;
    float d3 = sdRoundBox(p - panel_pos, panel_size, 0.015 * pc.thermal_stress_factor);

    // 4. Submenus/Botões Orbital esquerdo e direito (Liquid Mercury)
    vec3 btn1_pos = vec3(-0.25, -0.48, -0.04 - 0.05 * pc.touch_pressure);
    float btn1_r = (0.04 + 0.01 * pc.touch_pressure) * pc.thermal_stress_factor;
    float d4 = sdSphere(p - btn1_pos, btn1_r);

    vec3 btn2_pos = vec3(0.25, -0.48, -0.04 - 0.05 * pc.touch_pressure);
    float btn2_r = (0.04 + 0.01 * pc.touch_pressure) * pc.thermal_stress_factor;
    float d5 = sdSphere(p - btn2_pos, btn2_r);

    // Fusão orgânica de todas as geometrias via Equação Polinomial smin
    float k = (0.18 - 0.06 * pc.touch_pressure) * pc.thermal_stress_factor; // Fica mais elástico/tenso sob pressão
    float d_orbe_toque = smin(d1, d2, k);
    float d_panel_btns = smin(d3, smin(d4, d5, k), k);
    
    return smin(d_orbe_toque, d_panel_btns, k);
}

// Cálculo de Normal
vec3 getNormal(vec3 p) {
    vec2 e = vec2(0.001, 0.0);
    return normalize(vec3(
        map(p + e.xyy) - map(p - e.xyy),
        map(p + e.yxy) - map(p - e.yxy),
        map(p + e.yyx) - map(p - e.yyx)
    ));
}

void main() {
    // SOBERANIA VISUAL ABSOLUTA: A câmera renderiza SEMPRE com cores naturais.
    // Nenhuma condição, película, gradiente ou overlay pode bloquear a visualização.
    // A biometria opera invisível nos compute shaders (rppg_mutator.comp).

    vec2 res = vec2(1220.0, 2712.0);
    vec2 uv = gl_FragCoord.xy / res;
    
    // Alinhamento e aspect ratio da câmera (selfie portrait)
    vec2 p_uv = uv - 0.5;
    p_uv.x *= (1220.0 / 2712.0) / (480.0 / 640.0);
    vec2 cam_uv = vec2(0.5 - p_uv.y, 0.5 - p_uv.x);
    cam_uv = clamp(cam_uv, 0.0, 1.0);
    
    // Amostragem do buffer de hardware da Câmera (VkSamplerYcbcrConversion com modelo RGB_IDENTITY)
    vec3 yuv = texture(texCamera, cam_uv).rgb;
    
    // Conversão manual YUV (NV21) para RGB (Rec. 601)
    // O driver expõe: .g = Y, .b = Cb (U), .r = Cr (V)
    float y = yuv.g;
    float u = yuv.b - 0.5;
    float v = yuv.r - 0.5;
    
    vec3 rgb;
    rgb.r = y + 1.402 * v;
    rgb.g = y - 0.344136 * u - 0.714136 * v;
    rgb.b = y + 1.772 * u;
    
    rgb = clamp(rgb, 0.0, 1.0);
    outColor = vec4(rgb, 1.0);
}
