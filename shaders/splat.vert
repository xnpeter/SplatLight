#version 440
layout(location=0) in float splatIndex;
layout(location=0) out vec2 local;
layout(location=1) out vec4 color;
struct GradeNode {
    vec4 lift; vec4 gamma; vec4 gain; vec4 offset;
    vec4 basic; // exposure, contrast, pivot, saturation
    vec4 state; // enabled, mix, window enabled, invert
    vec4 windowInfo; // feather
    mat4 worldToWindow;
};
layout(std140,binding=0) uniform Params {
    mat4 view; mat4 projection; mat4 correction;
    vec4 frame; // time, width, height, max projected sigma / height
    vec4 options; // node count, selected, bypass, mask
    GradeNode nodes[16];
} u;
layout(binding=1) uniform sampler2D sourceData;
vec4 data(int index) { return texelFetch(sourceData,ivec2(index%2048,index/2048),0); }
float windowWeight(GradeNode n,vec3 p) {
    if(n.state.z<.5) return 1.;
    float d=length((n.worldToWindow*vec4(p,1)).xyz);
    float x=clamp((1.-d)/max(.0001,n.windowInfo.x),0.,1.);
    float w=x*x*(3.-2.*x);return n.state.w>.5?1.-w:w;
}
vec3 grade(vec3 c,GradeNode n) {
    c=clamp(c,vec3(-60000),vec3(60000))*exp2(n.basic.x);
    vec3 x=c*exp2(n.gain.xyz)+n.lift.xyz*(1.-c);
    c=sign(x)*exp2(min(log2(max(abs(x),vec3(1e-30)))*exp2(-n.gamma.xyz),vec3(log2(60000.))))+n.offset.xyz;
    c=(c-n.basic.z)*n.basic.y+n.basic.z;
    float y=dot(c,vec3(.2126,.7152,.0722));
    return clamp(vec3(y)+(c-y)*n.basic.w,vec3(-60000),vec3(60000));
}
void main() {
    local=vec2(0);color=vec4(0);gl_Position=vec4(2,2,2,1);
    if(splatIndex<0.)return;
    int i=int(splatIndex)*5;
    vec4 pt=data(i),mo=data(i+1),so=data(i+2),q=data(i+3);
    vec3 rgb=data(i+4).rgb;
    float dt=u.frame.x-pt.w;
    vec3 p=pt.xyz+mo.xyz*dt;
    float v=dt/mo.w;
    float alpha=so.w*exp(-.5*v*v);
    vec4 camera=u.view*vec4(p,1);
    if(alpha<.01 || camera.z>-.05) return;
    float w=q.x,x=q.y,y=q.z,z=q.w;
    mat3 R=mat3(1.-2.*(y*y+z*z),2.*(x*y+w*z),2.*(x*z-w*y),
                2.*(x*y-w*z),1.-2.*(x*x+z*z),2.*(y*z+w*x),
                2.*(x*z+w*y),2.*(y*z-w*x),1.-2.*(x*x+y*y));
    mat3 M=mat3(u.view)*R*mat3(so.x,0,0,0,so.y,0,0,0,so.z);
    mat3 cov=M*transpose(M);
    float fx=u.projection[0][0]*u.frame.y*.5;
    float fy=u.projection[1][1]*u.frame.z*.5;
    float zz=camera.z*camera.z;
    vec3 jx=vec3(fx/-camera.z,0,fx*camera.x/zz);
    vec3 jy=vec3(0,fy/-camera.z,fy*camera.y/zz);
    float a=dot(jx,cov*jx)+.3,b=dot(jx,cov*jy),c=dot(jy,cov*jy)+.3;
    float mid=.5*(a+c),rad=sqrt(max(0.,.25*(a-c)*(a-c)+b*b));
    float l1=mid+rad,l2=max(.01,mid-rad);
    if(u.frame.w>0. && l1>pow(u.frame.z*u.frame.w,2.))return;
    vec2 e1=abs(b)>1e-8?normalize(vec2(b,l1-a)):(a>=c?vec2(1,0):vec2(0,1));
    vec2 e2=vec2(-e1.y,e1.x);
    local=vec2((gl_VertexIndex&1)==0?-3.:3.,(gl_VertexIndex&2)==0?-3.:3.);
    vec2 delta=local.x*e1*sqrt(l1)+local.y*e2*sqrt(l2);
    vec4 clip=u.projection*camera;
    clip.xy+=delta*2./u.frame.yz*clip.w;
    gl_Position=u.correction*clip;
    if(u.options.z<.5) {
        for(int n=0;n<int(u.options.x);n++) {
            if(u.nodes[n].state.x>.5) {
                float weight=windowWeight(u.nodes[n],p)*u.nodes[n].state.y;
                if(weight>0.)rgb=mix(rgb,grade(rgb,u.nodes[n]),weight);
            }
        }
    }
    if(u.options.w>.5) {
        float weight=windowWeight(u.nodes[int(u.options.y)],p);
        rgb=mix(vec3(dot(rgb,vec3(.2126,.7152,.0722))*.15),vec3(.12,.95,.65),weight);
    }
    color=vec4(clamp(rgb,vec3(-60000),vec3(60000)),alpha);
}
