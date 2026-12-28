#version 450

#include "Uniforms.glsl"

layout(location = 0) in vec2 texcoord;

layout(set = 0, binding = 0) uniform sampler2D diffuse;

layout(location = 0) out vec4 output_color;

void main()
{
    vec2 uv = texcoord;
    if(clamp_uv != 0) {
        vec2 tex_size = vec2(textureSize(diffuse, 0));
        if(tex_size.x > 0.0 && tex_size.y > 0.0) {
            vec2 half_texel = 0.5 / tex_size;
            uv = clamp(uv, half_texel, 1.0 - half_texel);
        }
    }
    output_color = vec4(tint.rgb, texture(diffuse, uv).a * tint.a);

    // Invisible pixels should not write depth, otherwise they hide what is drawn behind them later
    if(output_color.a <= 0.0) discard;
}
