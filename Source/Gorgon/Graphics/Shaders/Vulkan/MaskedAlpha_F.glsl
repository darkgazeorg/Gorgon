#version 450

#include "Uniforms.glsl"

layout(location = 0) in vec2 texcoord;
layout(location = 1) in vec2 maskcoord;

layout(set = 0, binding = 0) uniform sampler2D diffuse;
layout(set = 1, binding = 0) uniform sampler2D mask;

layout(location = 0) out vec4 output_color;

void main()
{
    vec2 uv = texcoord;
    vec2 muv = maskcoord;
    if(clamp_uv != 0) {
        vec2 tex_size = vec2(textureSize(diffuse, 0));
        if(tex_size.x > 0.0 && tex_size.y > 0.0) {
            vec2 half_texel = 0.5 / tex_size;
            uv = clamp(uv, half_texel, 1.0 - half_texel);
        }
        vec2 mask_size = vec2(textureSize(mask, 0));
        if(mask_size.x > 0.0 && mask_size.y > 0.0) {
            vec2 mask_half_texel = 0.5 / mask_size;
            muv = clamp(muv, mask_half_texel, 1.0 - mask_half_texel);
        }
    }
    vec4 mask_sample = texture(mask, muv);
    output_color = vec4(tint.rgb, texture(diffuse, uv).a * tint.a * mask_sample.a * mask_sample.r);

    // Invisible pixels should not write depth, otherwise they hide what is drawn behind them later
    if(output_color.a <= 0.0) discard;
}
