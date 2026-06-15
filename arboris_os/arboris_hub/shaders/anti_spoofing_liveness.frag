#version 450
layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 oFragColor;

layout(binding = 0) uniform sampler2D u4DGS_SplatTexture;
layout(push_constant) uniform SecurityBlock {
    float liveness_confidence; 
} security;

void main() {
    vec4 color = texture(u4DGS_SplatTexture, vTexCoord);
    
    // Dissolução Anti-Spoofing: Abaixo de 0.85 a interface se desintegra no Éter
    float alpha_mask = step(0.85, security.liveness_confidence);
    
    if (alpha_mask == 0.0) {
        // Colapso total do canal Alpha (Interface Desintegrada)
        discard;
    }
    
    oFragColor = vec4(color.rgb, color.a * alpha_mask);
}
