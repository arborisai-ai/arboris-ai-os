#version 450
layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oFragColor;

layout(push_constant) uniform TelemetryBlock {
    float thermal_stress;
    float pulse;
} hud;

float draw_sdf_ring(vec2 uv, float r, float t) {
    return smoothstep(t, 0.0, abs(length(uv) - r));
}

void main() {
    vec2 uv = vTexCoord * 2.0 - 1.0;
    
    // Transmutação de cor baseada no estresse térmico detectado no silício
    vec3 glow_color = mix(vec3(0.0, 0.8, 0.9), vec3(1.0, 0.1, 0.0), hud.thermal_stress);
    
    // Deformação senoidal do anel acoplada ao Bio-Pulse
    float r_dynamic = 0.6 + (sin(hud.pulse * 6.2831) * 0.03);
    float ring_sdf = draw_sdf_ring(uv, r_dynamic, 0.015);
    
    oFragColor = vec4(glow_color * ring_sdf, ring_sdf * 0.8);
}
