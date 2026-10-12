#version 440
layout(location=0) in vec2 local;
layout(location=1) in vec4 color;
layout(location=0) out vec4 fragColor;
void main() {
    float r=dot(local,local);if(r>9.)discard;
    float a=color.a*exp(-.5*r);if(a<.002)discard;
    fragColor=vec4(color.rgb*a,a);
}
