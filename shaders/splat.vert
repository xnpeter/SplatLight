#version 440
#extension GL_GOOGLE_include_directive : require
layout(location=0) in float splatIndex;
layout(location=0) out vec2 local;
layout(location=1) out vec4 color;
struct WindowGpu {
    vec4 state; // enabled, inverted, inward feather, outward feather
    vec4 info; // shape (0 ellipsoid, 1 box, 2 cylinder)
    mat4 worldToWindow;
};
struct GradeNode {
    vec4 lift; vec4 gamma; vec4 gain; vec4 offset;
    vec4 basic; // exposure, contrast, pivot, saturation
    vec4 balanceTone; // temperature, tint, shadows, highlights
    vec4 chroma; // color boost, hue degrees, luminance mix percent, reserved
    vec4 state; // enabled, mix, window count, selected window
    WindowGpu windows[8];
};
layout(std140,binding=0) uniform Params {
    mat4 view; mat4 projection; mat4 correction;
    vec4 frame; // time, width, height, max projected sigma / height
    vec4 options; // node count, selected, bypass, mask
    GradeNode nodes[16];
} u;
layout(binding=1) uniform sampler2D sourceData;
layout(binding=3) uniform sampler2D shData;
layout(std140,binding=4) uniform ShView { vec4 eyeDegree; } sh;
struct ColorTransformGpu { vec4 state; mat4 matrix; };
layout(std140,binding=2) uniform ColorTransforms { ColorTransformGpu nodes[16]; } cst;
struct AlphaNode { vec4 state; vec4 info; vec4 inputs[4]; };
layout(std140,binding=5) uniform AlphaGraph { AlphaNode nodes[16]; vec4 order[4]; vec4 info; } ag;
layout(binding=6) uniform sampler2D selectionData;
float selectionWeight(int slot,int id){if(slot==-2)return 0.;if(slot<0)return 1.;int k=slot*int(ag.info.x)+id,t=k/4,width=textureSize(selectionData,0).x;return texelFetch(selectionData,ivec2(t%width,t/width),0)[k%4];}
float combineAlpha(float a,float b,int op){if(op==1)return max(a,b);if(op==2)return max(0.,a-b);if(op==3)return abs(a-b);if(op==4)return a*b;return min(a,b);}
#include "colortransform.glsl"
vec3 applyCst(vec3 rgb,int index) {
    ColorTransformGpu effect=cst.nodes[index];
    if(effect.state.x<.5 || effect.state.w>.5)return rgb;
    int inputTransfer=int(effect.state.y),outputTransfer=int(effect.state.z);
    // Bound each stage before matrix multiplication: exp overflow must not
    // turn an exact zero matrix coefficient into 0*infinity / NaN.
    vec3 linear=clamp(vec3(cstDecode(rgb.r,inputTransfer),cstDecode(rgb.g,inputTransfer),cstDecode(rgb.b,inputTransfer)),vec3(-60000),vec3(60000));
    linear=clamp(mat3(effect.matrix)*linear,vec3(-60000),vec3(60000));
    return clamp(vec3(cstEncode(linear.r,outputTransfer),cstEncode(linear.g,outputTransfer),cstEncode(linear.b,outputTransfer)),vec3(-60000),vec3(60000));
}
vec4 data(int index) { return texelFetch(sourceData,ivec2(index%textureSize(sourceData,0).x,index/textureSize(sourceData,0).x),0); }
vec4 shFetch(int index) { int width=textureSize(shData,0).x; return texelFetch(shData,ivec2(index%width,index/width),0); }
vec3 higherSH(int id,vec3 d) {
    float x=d.x,y=d.y,z=d.z,xx=x*x,yy=y*y,zz=z*z;
    vec4 b0=vec4(-.4886025119029199*y,.4886025119029199*z,-.4886025119029199*x,1.0925484305920792*x*y);
    vec4 b1=vec4(-1.0925484305920792*y*z,.31539156525252005*(2.*zz-xx-yy),-1.0925484305920792*x*z,.5462742152960396*(xx-yy));
    vec4 b2=vec4(-.5900435899266435*y*(3.*xx-yy),2.890611442640554*x*y*z,-.4570457994644658*y*(4.*zz-xx-yy),.3731763325901154*z*(2.*zz-3.*xx-3.*yy));
    vec4 b3=vec4(-.4570457994644658*x*(4.*zz-xx-yy),1.445305721320277*z*(xx-yy),-.5900435899266435*x*(xx-3.*yy),0.);
    vec3 result;
    for(int c=0;c<3;c++){int a=id*12+c*4;result[c]=dot(shFetch(a),b0)+dot(shFetch(a+1),b1)+dot(shFetch(a+2),b2)+dot(shFetch(a+3),b3);}
    return result;
}
float windowWeight(WindowGpu window,vec3 p) {
    if(window.state.x<.5) return 1.;
    vec3 localPoint=(window.worldToWindow*vec4(p,1)).xyz;
    int shape=int(window.info.x);
    float d=shape==1?max(max(abs(localPoint.x),abs(localPoint.y)),abs(localPoint.z))
        :shape==2?max(length(localPoint.xy),abs(localPoint.z)):length(localPoint);
    float x=clamp((1.+window.state.w-d)/max(.0001,window.state.z+window.state.w),0.,1.);
    float w=x*x*(3.-2.*x);return window.state.y>.5?1.-w:w;
}
float nodeWindowWeight(GradeNode n,vec3 p) {
    float weight=0.;bool enabled=false;
    for(int i=0;i<int(n.state.z);++i) {
        if(n.windows[i].state.x<.5)continue;
        enabled=true;weight=max(weight,windowWeight(n.windows[i],p));
    }
    return enabled?weight:1.;
}
vec3 gradeLGG(vec3 c,vec3 lift,vec3 gamma,vec3 gain,vec3 offset) {
    vec3 x=c*exp2(gain)+lift*(1.-c);
    return sign(x)*exp2(min(log2(max(abs(x),vec3(1e-30)))*exp2(-gamma),vec3(log2(60000.))))+offset;
}
vec3 grade(vec3 c,GradeNode n) {
    const vec3 luma=vec3(.2126,.7152,.0722);
    c=clamp(c,vec3(-60000),vec3(60000));
    if(n.balanceTone.x!=0. || n.balanceTone.y!=0.) {
        vec3 gains=exp2(vec3(n.balanceTone.x*.0025+n.balanceTone.y*.00125,-n.balanceTone.y*.0025,
                            -n.balanceTone.x*.0025+n.balanceTone.y*.00125));
        c*=gains/dot(gains,luma);
    }
    c*=exp2(n.basic.x);
    vec3 inputColor=c;
    c=gradeLGG(inputColor,n.lift.xyz,n.gamma.xyz,n.gain.xyz,n.offset.xyz);
    if(n.chroma.z<100.) {
        vec3 masters=gradeLGG(inputColor,vec3(n.lift.w),vec3(n.gamma.w),vec3(n.gain.w),vec3(n.offset.w));
        c+=vec3((dot(masters,luma)-dot(c,luma))*(1.-n.chroma.z*.01));
    }
    c=(c-n.basic.z)*n.basic.y+n.basic.z;
    float y=dot(c,luma);
    if(n.balanceTone.z!=0. || n.balanceTone.w!=0.) {
        float positiveY=max(0.,y);
        c*=exp2(2.*(n.balanceTone.z*.01*(1.-smoothstep(0.,.5,positiveY))+n.balanceTone.w*.01*smoothstep(.5,1.,positiveY)));
        y=dot(c,luma);
    }
    vec3 chroma=c-vec3(y);
    if(n.chroma.y!=0.) {
        float angle=n.chroma.y*.017453292519943295;
        chroma=chroma*cos(angle)+cross(normalize(luma),chroma)*sin(angle);
    }
    float saturation=n.basic.w;
    if(n.chroma.x!=0.)saturation*=1.+n.chroma.x*.01*(1.-clamp(length(chroma)/max(abs(y),.0001),0.,1.));
    return clamp(vec3(y)+chroma*saturation,vec3(-60000),vec3(60000));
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
    if(sh.eyeDegree.w>0.)rgb+=higherSH(int(splatIndex),normalize(p-sh.eyeDegree.xyz));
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
    float masks[16];bool validMasks[16];
    for(int k=0;k<int(u.options.x);k++){
        int n=int(ag.order[k/4][k%4]);
        bool valid=int(ag.nodes[n].state.x)!=-2;float weight=nodeWindowWeight(u.nodes[n],p)*selectionWeight(int(ag.nodes[n].state.x),int(splatIndex));bool hasLocal=ag.nodes[n].state.w>.5;
        for(int j=0;j<int(ag.nodes[n].info.y);j++){int inputIndex=int(ag.nodes[n].inputs[j/4][j%4]);valid=valid&&validMasks[inputIndex];float v=masks[inputIndex];if(!hasLocal){weight=v;hasLocal=true;}else weight=combineAlpha(weight,v,int(ag.nodes[n].info.x));}
        validMasks[n]=valid;masks[n]=valid?(ag.nodes[n].state.y>.5?1.-weight:weight):0.;
    }
    if(u.options.z<.5) {
        for(int n=0;n<int(u.options.x);n++) {
            if(u.nodes[n].state.x>.5 && ag.nodes[n].state.z<.5) {
                float weight=masks[n]*u.nodes[n].state.y;
                if(weight>0.)rgb=mix(rgb,applyCst(grade(rgb,u.nodes[n]),n),weight);
            }
        }
    }
    if(u.options.w>.5) {
        int selected=int(u.options.y);
        float weight=ag.nodes[selected].info.z>.5?masks[selected]:windowWeight(u.nodes[selected].windows[int(u.nodes[selected].state.w)],p);
        rgb=mix(vec3(dot(rgb,vec3(.2126,.7152,.0722))*.15),vec3(.12,.95,.65),weight);
    }
    color=vec4(clamp(rgb,vec3(-60000),vec3(60000)),alpha);
}
