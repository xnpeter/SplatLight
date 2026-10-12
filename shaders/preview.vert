#version 440
layout(location=0) out vec2 uv;
layout(std140,binding=1) uniform Settings { vec4 options; } u;
void main() {
    vec2 p=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2);
    uv=vec2(p.x,u.options.x>.5?1.-p.y:p.y);
    gl_Position=vec4(p*2.-1.,0,1);
}
