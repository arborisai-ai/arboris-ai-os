#version 450
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference2 : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require

struct Splat4D {
    vec4 pos_opacity;
    vec4 rotation;
    vec4 scale_pad;
    vec4 vel_depth;
};

layout(buffer_reference, std430) readonly buffer SplatsBuffer {
    Splat4D splats[];
};

layout(buffer_reference, std430) readonly buffer SortedIndicesBuffer {
    uvec2 keys[]; // x = depth, y = original_index
};

layout(push_constant) uniform PushConstants {
    uint64_t splat_buffer_addr;
    uint64_t sort_buffer_addr;
    mat4 view_projection;
    uint num_splats;
    uint padded_size;
} pcs;

layout(location = 0) out vec2 out_tex_coord;
layout(location = 1) out vec4 out_color;

void main() {
    uint splat_num = gl_VertexIndex / 6;
    uint vert_idx = gl_VertexIndex % 6;

    if (splat_num >= pcs.num_splats) {
        gl_Position = vec4(0.0);
        return;
    }

    SortedIndicesBuffer sorted = SortedIndicesBuffer(pcs.sort_buffer_addr);
    uint original_idx = sorted.keys[splat_num].y;

    SplatsBuffer splats = SplatsBuffer(pcs.splat_buffer_addr);
    Splat4D splat = splats.splats[original_idx];

    // Se o splat for invisível ou padding, descarta
    if (splat.pos_opacity.w <= 0.0) {
        gl_Position = vec4(0.0);
        return;
    }

    vec2 quad_offsets[6] = vec2[](
        vec2(-1.0, -1.0),
        vec2( 1.0, -1.0),
        vec2( 1.0,  1.0),
        vec2(-1.0, -1.0),
        vec2( 1.0,  1.0),
        vec2(-1.0,  1.0)
    );
    vec2 offset = quad_offsets[vert_idx];

    // Configurar coordenadas de textura locais
    out_tex_coord = offset;

    // Calcular posição do splat no espaço de projeção
    vec4 splat_center = vec4(splat.pos_opacity.xyz, 1.0);
    vec4 proj_center = pcs.view_projection * splat_center;

    // Fazer a dilatação do billboard baseada na escala do splat
    // No espaço clip-space, escalamos pelo W da projeção
    float splat_scale = splat.scale_pad.x; // Usar escala X
    vec4 offset_pos = proj_center;
    offset_pos.xy += offset * splat_scale * 0.1f * proj_center.w;

    gl_Position = offset_pos;

    // Passar a opacidade e cor (ciano soberano)
    out_color = vec4(0.0, 1.0, 1.0, splat.pos_opacity.w);
}
