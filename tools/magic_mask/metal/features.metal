// Frozen geometry: arbitrary-channel feature compositing and its exact transpose.
// Geometry is never optimized. Pixel subsampling keeps the 32D backward small.
#include <metal_stdlib>
#include <metal_atomic>
using namespace metal;

inline float alpha_at(device const float* xy, device const float* conic,
                      device const float* opacity, int g, float2 p) {
    float2 d=p-float2(xy[2*g],xy[2*g+1]);
    float power=-0.5f*(conic[3*g]*d.x*d.x+2*conic[3*g+1]*d.x*d.y+conic[3*g+2]*d.y*d.y);
    return power>0 ? 0 : min(0.99f,opacity[g]*exp(power));
}

kernel void feature_forward(
    device const float* xy, device const float* conic, device const float* opacity,
    device const int* ids, device const int* bins, device const int* pixels,
    device const float* features, constant int& width, constant int& tiles_x,
    constant int& channels, device float* result, device float* coverage,
    uint i [[thread_position_in_grid]]) {
    int px=pixels[i]%width, py=pixels[i]/width;
    int tile=(py/16)*tiles_x+px/16;
    float2 p=float2(px+0.5f,py+0.5f);
    float T=1;
    for(int c=0;c<channels;++c) result[i*channels+c]=0;
    for(int j=bins[2*tile];j<bins[2*tile+1];++j) {
        int g=ids[j]; float a=alpha_at(xy,conic,opacity,g,p);
        if(a<1.0f/255) continue;
        float next=T*(1-a); if(next<1e-4f) break;
        for(int c=0;c<channels;++c) result[i*channels+c]+=T*a*features[g*channels+c];
        T=next;
    }
    coverage[i]=1-T;
}

kernel void feature_backward(
    device const float* xy, device const float* conic, device const float* opacity,
    device const int* ids, device const int* bins, device const int* pixels,
    device const float* grad, constant int& width, constant int& tiles_x,
    constant int& channels, device atomic_float* result,
    uint i [[thread_position_in_grid]]) {
    int px=pixels[i]%width, py=pixels[i]/width;
    int tile=(py/16)*tiles_x+px/16;
    float2 p=float2(px+0.5f,py+0.5f); float T=1;
    for(int j=bins[2*tile];j<bins[2*tile+1];++j) {
        int g=ids[j]; float a=alpha_at(xy,conic,opacity,g,p);
        if(a<1.0f/255) continue;
        float next=T*(1-a); if(next<1e-4f) break;
        for(int c=0;c<channels;++c)
            atomic_fetch_add_explicit(result+g*channels+c,T*a*grad[i*channels+c],memory_order_relaxed);
        T=next;
    }
}
