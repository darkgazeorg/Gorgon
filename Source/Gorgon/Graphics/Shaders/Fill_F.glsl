#version 130

uniform vec4      tint;

out vec4 output_color;

void main()
{
    output_color = tint;

    // Invisible pixels should not write depth, otherwise they hide what is drawn behind them later
    if(output_color.a <= 0.0) discard;
}
