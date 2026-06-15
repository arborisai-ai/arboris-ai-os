#version 450
layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oFragColor;

layout(binding = 0) uniform sampler2D uCameraTextureAHB;
layout(push_constant) uniform MotionBlock {
    vec2 device_accel; // Dados diretos do acelerômetro via NDK (120Hz)
    float time;
} physical;

void main() {
    // Escalonamento Cover preciso para o sensor da câmera frontal rotacionado
    // Tela: W/H = 1080/2400 (0.45). Câmera nativa: 640x480 (1.33). Rotacionada = 480x640 (0.75).
    // Aplicamos o fator de escala horizontal (0.6) para cobrir a tela sem esticar.
    vec2 uv = vTexCoord - 0.5;
    uv.x *= (1080.0 / 2400.0) / (480.0 / 640.0); // 0.45 / 0.75 = 0.6
    
    // Rotação corrigida para selfie portrait (cabeça para cima)
    vec2 rotUV = vec2(0.5 - uv.y, 0.5 - uv.x);
    rotUV = clamp(rotUV, 0.0, 1.0);

    // Micro-deslocamento reativo baseado na aceleração física do aparelho
    vec2 displacement = physical.device_accel * sin(physical.time * 3.1415) * 0.01;
    vec4 camera_feed = texture(uCameraTextureAHB, rotUV + displacement);
    
    // Cores 100% reais do feed de selfie
    oFragColor = vec4(camera_feed.rgb, 1.0);
}
