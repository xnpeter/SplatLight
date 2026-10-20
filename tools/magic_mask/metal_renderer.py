"""Apple Metal frozen-geometry feature renderer; no CUDA or geometry backward.

Projection/tiling/SH kernels: vendored MIT metalsplat (see metal/vendor).
Feature forward and transpose: SplatLight, supports sampled pixels and 32D fields.
"""
from functools import lru_cache
from pathlib import Path
import torch


@lru_cache(None)
def kernel(name):
    root=Path(__file__).with_name('metal')
    path=root/'features.metal' if name=='features' else root/'vendor'/f'{name}.metal'
    source=path.read_text().replace('#include "common.metal"',(root/'vendor/common.metal').read_text())
    return torch.mps.compile_shader(source)


class FeatureRaster(torch.autograd.Function):
    @staticmethod
    def forward(ctx, features, xy, conics, opacity, ids, bins, pixels, width, tiles_x):
        n,c=features.shape
        out=torch.empty((len(pixels),c),device='mps',dtype=torch.float32)
        alpha=torch.empty(len(pixels),device='mps',dtype=torch.float32)
        if len(pixels):
            kernel('features').feature_forward(xy,conics,opacity,ids,bins,pixels,features.contiguous(),
                width,tiles_x,c,out,alpha,threads=len(pixels))
        ctx.save_for_backward(xy,conics,opacity,ids,bins,pixels)
        ctx.shape=(n,c);ctx.width=width;ctx.tiles_x=tiles_x
        ctx.mark_non_differentiable(alpha)
        return out,alpha

    @staticmethod
    def backward(ctx, grad, _):
        xy,conics,opacity,ids,bins,pixels=ctx.saved_tensors
        result=torch.zeros(ctx.shape,device='mps',dtype=torch.float32)
        if len(pixels):
            kernel('features').feature_backward(xy,conics,opacity,ids,bins,pixels,grad.contiguous(),
                ctx.width,ctx.tiles_x,ctx.shape[1],result,threads=len(pixels))
        return (result,)+(None,)*8


class MetalView:
    """Projection is cached per time/view, with source Gaussian indices unchanged."""
    @torch.no_grad()
    def __init__(self, means, quats, scales, opacity, view, intrinsic, width, height):
        if means.device.type!='mps' or means.dtype!=torch.float32:
            raise ValueError('MetalView requires float32 MPS geometry')
        n=len(means); self.width=width; self.height=height; self.tiles_x=(width+15)//16
        self.opacity=opacity.contiguous();self.means=means;self.view=view
        def empty(*shape,dtype=torch.float32):return torch.empty(shape,device='mps',dtype=dtype)
        xy=empty(n,2);depth=empty(n);conics=empty(n,3);radii=empty(n);valid=empty(n);comp=empty(n)
        kernel('project').project_forward(means.contiguous(),scales.contiguous(),quats.contiguous(),
            view[:3,:3].contiguous().flatten(),view[:3,3].contiguous(),
            float(intrinsic[0,0]),float(intrinsic[1,1]),float(intrinsic[0,2]),float(intrinsic[1,2]),
            float(width),float(height),.05,.3,xy,depth,conics,radii,valid,comp,threads=n)
        rects=empty(n,4);extent=(2*(opacity*255).clamp_min(1).log()).sqrt().contiguous()
        lib=kernel('tiling');lib.ellipse_rects(xy,conics,radii,valid,extent,rects,threads=n)
        tiles_y=(height+15)//16;counts=empty(n,dtype=torch.int32)
        lib.tile_counts(rects,valid,self.tiles_x,tiles_y,16.,counts,threads=n)
        inclusive=counts.to(torch.int64).cumsum(0);total=int(inclusive[-1])
        if total>50_000_000:raise ValueError('画面高斯覆盖过密，请缩小分析分辨率或调整视角')
        if total:
            keys=empty(total,dtype=torch.int64);ids=empty(total,dtype=torch.int32)
            lib.tile_pairs(rects,depth,valid,(inclusive-counts).to(torch.int32),self.tiles_x,tiles_y,16.,keys,ids,threads=n)
            order=torch.argsort(keys,stable=True);self.ids=ids[order].contiguous()
            boundaries=torch.arange(self.tiles_x*tiles_y+1,device='mps')
            offsets=torch.searchsorted(keys[order]>>32,boundaries)
            self.bins=torch.stack((offsets[:-1],offsets[1:]),dim=-1).to(torch.int32).contiguous()
        else:
            self.ids=torch.zeros(1,device='mps',dtype=torch.int32)
            self.bins=torch.zeros((self.tiles_x*tiles_y,2),device='mps',dtype=torch.int32)
        self.xy=xy;self.conics=conics;self.depth=depth

    def render(self, features, pixels=None, depth=False):
        if features.device.type!='mps' or features.dtype!=torch.float32 or len(features)!=len(self.xy):
            raise ValueError('Feature buffer must match the float32 MPS source geometry')
        full=pixels is None
        if full:pixels=torch.arange(self.width*self.height,device='mps',dtype=torch.int32)
        else:pixels=torch.as_tensor(pixels,device='mps',dtype=torch.int32).contiguous()
        if pixels.ndim!=1 or (len(pixels) and (int(pixels.min())<0 or int(pixels.max())>=self.width*self.height)):
            raise ValueError('Pixel indices outside view')
        if features.ndim==3:
            if features.shape[1:]!=(16,3):raise ValueError('Only complete SH3 is supported')
            eye=-(self.view[:3,:3].T@self.view[:3,3])
            dirs=torch.nn.functional.normalize(self.means-eye,dim=-1).contiguous()
            rgb=torch.empty((len(features),3),device='mps')
            kernel('sh').sh_forward(features.contiguous(),dirs,3,16,rgb,threads=len(features))
            features=(rgb+.5).clamp_min(0)
        if features.ndim!=2:raise ValueError('Expected N by channels')
        if depth:features=torch.cat((features,self.depth[:,None]),dim=-1)
        result,alpha=FeatureRaster.apply(features,self.xy,self.conics,self.opacity,self.ids,self.bins,pixels,self.width,self.tiles_x)
        if depth:result=torch.cat((result[:,:-1],result[:,-1:]/alpha[:,None].clamp_min(1e-10)),dim=-1)
        shape=(1,self.height,self.width) if full else (1,len(pixels))
        return result.reshape(*shape,-1),alpha.reshape(*shape,1),{}
