#version 440
layout(location=0) in vec2 uv;
layout(location=0) out vec4 color;
layout(binding=0) uniform sampler2D source;
void main() { color=vec4(clamp(texture(source,uv).rgb,0.,1.),1); }
