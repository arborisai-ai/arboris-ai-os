#version 460 core
#include <flutter/runtime_effect.glsl>

// ═══════════════════════════════════════════════════════════════════════════════
// ARBORIS AI OS — ORBE SIMBIONTE (Mercúrio Vivo)
// Fragment Shader: Liquefação SDF polinomial (smin) com reflexo AHB procedural
// ═══════════════════════════════════════════════════════════════════════════════

uniform vec2 u_resolution;
uniform float u_time;
uniform vec3 u_color;        // Cor base institucional (Ciano Soberano)
uniform float u_amplitude;   // Amplitude do pulso biométrico LTC [0.0, 1.0]
uniform float u_expand;      // Fator de expansão radial do dock [0.0, 1.0]

out vec4 fragColor;

// ─── Smooth Minimum Polinomial (Liquefação Orgânica) ────────────────────────
float smin(float a, float b, float k) {
    float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
}

// ─── SDF: Esfera 2D (Disco) ────────────────────────────────────────────────
float sdCircle(vec2 p, float r) {
    return length(p) - r;
}

// ─── Ruído Procedural de Distorção Fluida ───────────────────────────────────
float fluidNoise(vec2 p, float t) {
    return sin(p.x * 3.0 + t * 1.2) * cos(p.y * 2.8 - t * 0.9) * 0.5
         + sin(p.x * 5.5 - t * 0.7) * cos(p.y * 4.2 + t * 1.1) * 0.25;
}

void main() {
    // Normalizar coordenadas para [-1, 1] com aspecto corrigido e proteção contra divisão por zero
    float denom = min(u_resolution.x, u_resolution.y);
    if (denom < 1.0) denom = 1.0;
    vec2 uv = (FlutterFragCoord().xy * 2.0 - u_resolution) / denom;

    // ═════════════════════════════════════════════════════════════════════════
    // 1. DISTORÇÃO DE VIDRO LÍQUIDO INERCIAL
    // ═════════════════════════════════════════════════════════════════════════
    float distort = 0.02 + u_amplitude * 0.03;
    uv.x += fluidNoise(uv * 2.0, u_time) * distort;
    uv.y += fluidNoise(uv * 2.0 + vec2(3.14), u_time * 1.1) * distort;

    // ═════════════════════════════════════════════════════════════════════════
    // 2. CAMPOS DE DISTÂNCIA ASSINADA (SDF) — NÚCLEO + 4 BOTÕES RADIAIS
    // ═════════════════════════════════════════════════════════════════════════

    // Pulsação biométrica do núcleo central (estabilizada para zero pulsação)
    float corePulse = 0.32;
    float dCore = sdCircle(uv, corePulse);

    // Posições dos 4 botões radiais em arco fanning amplo ACIMA do orbe principal (Y negativo em frag coord)
    float radialDist = 0.85 * u_expand; // Distância aumentada de 0.55 para 0.85 para não se tocarem
    float btnRadius = 1.25 * (0.08 + 0.03 * u_expand); // Aumentado em 25%

    vec2 posLeft   = vec2(-0.9063 * radialDist, -0.4226 * radialDist);   // Oeste (Rede) - 155 graus (ângulo amplo esquerda)
    vec2 posTop    = vec2(-0.4226 * radialDist, -0.9063 * radialDist);   // Norte (Lentes) - 115 graus (ângulo meio-esquerda)
    vec2 posRight  = vec2( 0.4226 * radialDist, -0.9063 * radialDist);   // Leste (Calibrar) - 65 graus (ângulo meio-direita)
    vec2 posBottom = vec2( 0.9063 * radialDist, -0.4226 * radialDist);   // Sul   (Gaia) - 25 graus (ângulo amplo direita)

    float dTop    = sdCircle(uv - posTop,    btnRadius);
    float dBottom = sdCircle(uv - posBottom, btnRadius);
    float dRight  = sdCircle(uv - posRight,  btnRadius);
    float dLeft   = sdCircle(uv - posLeft,   btnRadius);

    // ═════════════════════════════════════════════════════════════════════════
    // 3. LIQUEFAÇÃO POLINOMIAL (smin) — FUSÃO DE MERCÚRIO ORGÂNICA
    // ═════════════════════════════════════════════════════════════════════════
    // O fator k controla a suavidade da mesclagem
    // Quando u_expand=0, os botões estão no centro e fundem-se totalmente ao núcleo
    // Quando u_expand=1, as pontes metálicas se esticam e se desprendem
    float blendK = 0.25 + 0.15 * (1.0 - u_expand);

    float d = dCore;
    d = smin(d, dTop,    blendK);
    d = smin(d, dBottom, blendK);
    d = smin(d, dRight,  blendK);
    d = smin(d, dLeft,   blendK);

    // ═════════════════════════════════════════════════════════════════════════
    // 4. ILUMINAÇÃO ESPECULAR BLINN-PHONG & REFLEXO AHB PROCEDURAL
    // ═════════════════════════════════════════════════════════════════════════

    // Normal procedural estimada a partir do gradiente do SDF
    float eps = 0.005;
    // Recalcular SDF em pontos adjacentes para obter gradiente
    vec2 uvR = uv + vec2(eps, 0.0);
    vec2 uvU = uv + vec2(0.0, eps);

    float dR = sdCircle(uvR, corePulse);
    dR = smin(dR, sdCircle(uvR - posTop, btnRadius), blendK);
    dR = smin(dR, sdCircle(uvR - posBottom, btnRadius), blendK);
    dR = smin(dR, sdCircle(uvR - posRight, btnRadius), blendK);
    dR = smin(dR, sdCircle(uvR - posLeft, btnRadius), blendK);

    float dU = sdCircle(uvU, corePulse);
    dU = smin(dU, sdCircle(uvU - posTop, btnRadius), blendK);
    dU = smin(dU, sdCircle(uvU - posBottom, btnRadius), blendK);
    dU = smin(dU, sdCircle(uvU - posRight, btnRadius), blendK);
    dU = smin(dU, sdCircle(uvU - posLeft, btnRadius), blendK);

    vec3 normal = normalize(vec3((dR - d) / eps, (dU - d) / eps, 0.4));

    // Direção da luz virtual (levemente acima e à esquerda)
    vec3 lightDir = normalize(vec3(-0.4, 0.6, 1.0));
    float diffuse = max(dot(normal, lightDir), 0.0);

    // Blinn-Phong specular (dual-lobe for high-gloss metallic finish)
    vec3 viewDir = vec3(0.0, 0.0, 1.0);
    vec3 halfVec = normalize(lightDir + viewDir);
    float spec1 = pow(max(dot(normal, halfVec), 0.0), 128.0); // Sharp peak
    float spec2 = pow(max(dot(normal, halfVec), 0.0), 32.0);  // Soft glow
    float spec = spec1 * 0.85 + spec2 * 0.25;

    // Reflexo iridescente AHB procedural com dispersão espectral aprimorada
    float fresnel = pow(1.0 - max(dot(normal, viewDir), 0.0), 4.0);
    vec3 iridescence = vec3(
        0.5 + 0.5 * sin(fresnel * 9.42 - u_time * 0.7),
        0.5 + 0.5 * sin(fresnel * 9.42 - u_time * 0.7 + 2.09),
        0.5 + 0.5 * sin(fresnel * 9.42 - u_time * 0.7 + 4.19)
    );

    // ═════════════════════════════════════════════════════════════════════════
    // 5. COMPOSIÇÃO FINAL DE COR
    // ═════════════════════════════════════════════════════════════════════════

    // Glow bioluminescente
    float glow = 0.035 / (abs(d) + 0.035);
    glow = pow(glow, 1.5);

    // Borda refratária (glass edge)
    float edge = smoothstep(0.015, 0.0, abs(d));

    // Preenchimento interno do corpo líquido
    float fill = smoothstep(0.0, -0.04, d);

    // Caustica líquida interna baseada em ruído e refração
    float caustic = fluidNoise(uv * 4.0 - normal.xy * 0.2, u_time * 1.3) * fill * 0.15;

    // Cor base institucional modulada pela biometria
    vec3 baseCol = u_color * (0.7 + 0.3 * u_amplitude);

    // Fusão final de todos os elementos
    vec3 col = baseCol * glow * 1.3;                           // Aura ciano
    col += baseCol * edge * 1.4;                                // Borda refratária com alta intensidade
    col += (baseCol + caustic) * fill * (0.35 + 0.2 * diffuse); // Corpo com iluminação e caustica interna
    col += vec3(spec) * fill * 0.95;                            // Ponto especular dual-lobe
    col += iridescence * fresnel * fill * 0.45 * u_expand;      // Iridescência AHB (só em expansão)

    // Reflexo especular superior orgânico (distorcido pelo fluxo de mercúrio)
    vec2 specUV = uv + fluidNoise(uv * 3.5, u_time * 0.8) * 0.025;
    vec2 specPos = specUV - vec2(-0.12, 0.18);
    float specHighlight = smoothstep(0.18, 0.0, length(specPos)) * fill * 0.6;
    col += vec3(specHighlight);

    // Vinheta sombria nas bordas
    float vignette = smoothstep(1.5, 0.3, length(uv));
    col *= vignette;

    // Alpha: translucidez calculada dinamicamente
    float alpha = clamp(glow * 0.8 + fill * 0.85 + edge * 0.6, 0.0, 1.0) * vignette;

    fragColor = vec4(col, alpha);
}
