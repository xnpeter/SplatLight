#!/usr/bin/env python3
"""Offline SAGA-style / Split4D-inspired frozen Gaussian feature prototype.

Independent gsplat implementation. SAM masks supervise scale-conditioned
rendered affinities; FreeTimeGS adds chronological sampling and gated lifetime
correspondences. This is NOT an exact Split4D reproduction (no DINO regularizer).
For exact official SAGA features use import_saga.py instead.
"""
import argparse
import json
import math
import time
from pathlib import Path
import numpy as np
from field import read_ply, write_field, sha256


def camera_matrix(camera, angle=0):
    eye, target, up = [np.array(camera[k], dtype=np.float32) for k in ('eye', 'target', 'up')]
    up /= np.linalg.norm(up)
    delta = eye-target
    delta = delta*math.cos(angle)+np.cross(up, delta)*math.sin(angle)+up*np.dot(up, delta)*(1-math.cos(angle))
    eye = target+delta
    forward = (target-eye)/np.linalg.norm(target-eye)
    right = np.cross(forward, up); right /= np.linalg.norm(right)
    down = np.cross(forward, right)
    r = np.stack((right, down, forward))
    view = np.eye(4, dtype=np.float32); view[:3, :3] = r; view[:3, 3] = -r@eye
    return view


def lifetime_links(xyz, motion, center, sigma, opacity, rgb, scales, times, radius):
    """Bridge disappearing primitives to survivors at the NEXT time, not fixed IDs.

    Motion-extrapolate both clouds to the same time. Radius and RGB gates reduce
    cross-object leakage; these are hypotheses, never object-ID ground truth.
    """
    from scipy.spatial import cKDTree
    links = []
    for t, next_t in zip(times[:-1], times[1:]):
        a = opacity*np.exp(-.5*((t-center)/sigma)**2)
        b = opacity*np.exp(-.5*((next_t-center)/sigma)**2)
        dying = np.flatnonzero((a > .08) & (b < a*.5))
        alive = np.flatnonzero((b > .08) & (b >= a*.8))
        if not len(dying) or not len(alive):
            continue
        position = xyz+motion*(next_t-center[:, None])
        tree = cKDTree(position[alive])
        dist, match = tree.query(position[dying], k=1, workers=4)
        target = alive[match]
        limit = np.minimum(radius, 3*np.maximum(scales[dying].max(1), scales[target].max(1)))
        keep = (dist < limit) & (np.linalg.norm(rgb[dying]-rgb[target], axis=1) < .3)
        links.append(np.stack((dying[keep], target[keep]), axis=1))
    return np.concatenate(links) if links else np.empty((0, 2), dtype=np.int64)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--ply', required=True); p.add_argument('--output', required=True)
    p.add_argument('--camera'); p.add_argument('--method', choices=['saga', 'split4d'], required=True)
    p.add_argument('--sam-checkpoint'); p.add_argument('--sam-kind', choices=['sam', 'sam2'], default='sam')
    p.add_argument('--sam2-config', default='configs/sam2.1/sam2.1_hiera_s.yaml')
    p.add_argument('--steps', type=int, default=1000); p.add_argument('--width', type=int, default=480)
    p.add_argument('--frames', type=int, default=16); p.add_argument('--views', type=int, default=3)
    p.add_argument('--start', type=float, default=0); p.add_argument('--end', type=float)
    p.add_argument('--seed', type=int, default=42); p.add_argument('--lr', type=float, default=.01)
    p.add_argument('--bridge-radius', type=float, default=.1); p.add_argument('--bridge-weight', type=float, default=.1)
    p.add_argument('--mask-cache', help='Reuse masks only if exact analysis manifest matches')
    p.add_argument('--device', default='cuda'); p.add_argument('--points-per-side', type=int, default=16)
    p.add_argument('--prompt-time', type=float, help='Include the first stroke timestamp in dynamic analysis')
    p.add_argument('--prompt-points', help='JSON normalized points from the first stroke')
    a = p.parse_args()
    if a.steps < 1 or a.width < 64 or a.frames < 1 or a.views < 1:
        p.error('steps, frames, views must be positive; width >=64')
    import torch
    import torch.nn.functional as F
    if a.device == 'mps':
        from metal_renderer import MetalView
        from functools import lru_cache
        if not torch.backends.mps.is_available():raise RuntimeError('本机 Metal / MPS 不可用')
    else:
        from gsplat import rasterization
    from PIL import Image
    torch.set_num_threads(4); torch.manual_seed(a.seed); np.random.seed(a.seed)
    started = time.time(); device = torch.device(a.device)
    source = read_ply(a.ply); names = source.dtype.names; dynamic = 't' in names
    if dynamic != (a.method == 'split4d'):
        raise ValueError('saga requires static PLY; split4d requires FreeTimeGS t, t_scale, motion_0..2')
    stack = lambda fields: np.stack([source[k] for k in fields], axis=-1).astype('f4')
    xyz = stack(['x','y','z']); scales = np.exp(stack([f'scale_{i}' for i in range(3)]).clip(-20,12))
    quats = stack([f'rot_{i}' for i in range(4)]); quats /= np.maximum(np.linalg.norm(quats, axis=1, keepdims=True), 1e-8)
    opacity = 1/(1+np.exp(-source['opacity'].clip(-80,80)))
    rgb = .5+.28209479177387814*stack([f'f_dc_{i}' for i in range(3)])
    center = np.array(source['t']) if dynamic else np.zeros(len(source), 'f4')
    sigma = np.exp(source['t_scale'].clip(-20,20)) if dynamic else np.full(len(source), 1e10, 'f4')
    motion = stack([f'motion_{i}' for i in range(3)]) if dynamic else np.zeros_like(xyz)
    for array in (xyz,scales,quats,opacity,rgb,center,sigma,motion):
        if not np.isfinite(array).all():
            raise ValueError('Repair nonfinite source records before analysis')
    metadata_path = Path(a.ply).with_suffix('.4dv.json')
    metadata = json.loads(metadata_path.read_text()) if metadata_path.exists() else {}
    if a.camera:
        camera = json.loads(Path(a.camera).read_text())
    elif 'view' in metadata:
        camera = metadata['view']
    else:
        raise ValueError('Provide --camera JSON with eye, target, up, fov')
    camera.setdefault('fov',50)
    end = a.end if a.end is not None else metadata.get('clip_seconds')
    if dynamic and end is None:
        raise ValueError('Supply --end or clip_seconds metadata; do not infer clip range from Gaussian lifetimes')
    times = np.linspace(a.start, end, a.frames).tolist() if dynamic else [0.]
    if dynamic and a.prompt_time is not None:times=sorted(set(times+[float(np.clip(a.prompt_time,a.start,end))]))
    if dynamic and (end <= a.start or a.frames < 2):
        raise ValueError('Dynamic analysis needs at least two timestamps and end > start')
    height = round(a.width*9/16); focal = height*.5/math.tan(math.radians(camera['fov']*.5))
    intrinsic = torch.tensor([[focal,0,a.width/2],[0,focal,height/2],[0,0,1]], device=device)[None]
    angles = np.linspace(-.18,.18,a.views) if a.views>1 else [0.]
    prompt_pixels=[]
    for x,y in json.loads(a.prompt_points or '[]'):
        if not (math.isfinite(x) and math.isfinite(y)):raise ValueError('Invalid prompt pixel')
        prompt_pixels.append(min(height-1,max(0,int(y*height)))*a.width+min(a.width-1,max(0,int(x*a.width))))
    views = [torch.tensor(camera_matrix(camera,float(angle)),device=device)[None] for angle in angles]
    tensor = lambda v: torch.as_tensor(np.array(v), device=device, dtype=torch.float32)
    X,S,Q,O,C,T,TS,M = map(tensor,(xyz,scales,quats,opacity,rgb,center,sigma,motion))
    sh_names = [f'f_rest_{k}' for k in range(45)]
    if any(k.startswith('f_rest_') for k in names):
        if not all(k in names for k in sh_names):
            raise ValueError('Only complete SH0 or SH3 is supported')
        dc = tensor(stack([f'f_dc_{k}' for k in range(3)]))
        rest = tensor(stack(sh_names)).reshape(-1,3,15).transpose(1,2)
        C = torch.cat((dc[:,None,:],rest),dim=1)
    # No geometry parameters in optimizer. No densification, sorting or pruning.
    def render(t, view, colors, depth=False, pixels=None):
        dt = t-T; alpha = O*torch.exp(-.5*(dt/TS)**2)
        return rasterization(X+M*dt[:,None],Q,S,alpha,colors,views[view],intrinsic,
                             a.width,height,near_plane=.05,packed=True,
                             render_mode='RGB+ED' if depth else 'RGB',sh_degree=3 if colors.ndim==3 else None)
    if a.device == 'mps':
        @lru_cache(maxsize=3)
        def metal_view(t,view):
            dt=t-T
            return MetalView(X+M*dt[:,None],Q,S,O*torch.exp(-.5*(dt/TS)**2),views[view][0],intrinsic[0],a.width,height)
        def render(t,view,colors,depth=False,pixels=None):
            return metal_view(t,view).render(colors,pixels=pixels,depth=depth)
    cache = Path(a.mask_cache or (a.output+'.cache')); cache.mkdir(parents=True,exist_ok=True)
    manifest = dict(asset_sha256=sha256(a.ply),camera=camera,width=a.width,height=height,
                    times=times,angles=list(map(float,angles)),sam_kind=a.sam_kind,
                    checkpoint_sha256=sha256(a.sam_checkpoint) if a.sam_checkpoint else None,
                    points_per_side=a.points_per_side,renderer='metal-v1' if a.device=='mps' else 'gsplat',version=2)
    manifest_path = cache/'manifest.json'
    if manifest_path.exists() and json.loads(manifest_path.read_text()) != manifest:
        raise ValueError('Mask cache manifest differs; choose a new cache directory')
    manifest_path.write_text(json.dumps(manifest,indent=2))
    generator = None
    samples = []
    for frame,t in enumerate(times):
        for view in range(a.views):
            path = cache/f'{frame:04d}-{view:02d}.npz'
            if not path.exists():
                if generator is None:
                    if not a.sam_checkpoint:
                        raise ValueError('Missing --sam-checkpoint')
                    if a.sam_kind == 'sam2':
                        from sam2.build_sam import build_sam2
                        from sam2.automatic_mask_generator import SAM2AutomaticMaskGenerator
                        model = build_sam2(a.sam2_config,a.sam_checkpoint,device=device,apply_postprocessing=False)
                        generator = SAM2AutomaticMaskGenerator(model,points_per_side=a.points_per_side,points_per_batch=16,pred_iou_thresh=.75,stability_score_thresh=.88)
                    else:
                        from segment_anything import sam_model_registry,SamAutomaticMaskGenerator
                        model = sam_model_registry['vit_b'](checkpoint=a.sam_checkpoint).to(device)
                        generator = SamAutomaticMaskGenerator(model,points_per_side=a.points_per_side,pred_iou_thresh=.75,stability_score_thresh=.88)
                with torch.no_grad():
                    image,alpha,_ = render(t,view,C,True)
                color = (image[0,:,:,:3].clamp(0,1).cpu().numpy()*255).astype('uint8')
                Image.fromarray(color).save(cache/f'{frame:04d}-{view:02d}.png')
                with torch.inference_mode():
                    found = generator.generate(color)
                coverage = alpha[0,:,:,0].cpu().numpy()>.25
                masks = [m['segmentation'] & coverage for m in found]
                masks = [m for m in masks if m.sum()>=32 and m.sum()<coverage.size*.95]
                if len(masks)<2:
                    raise ValueError(f'Too few SAM masks at {frame}/{view}; inspect rendered frame and camera')
                # Backproject depth to world-space extent (rotation preserves norm).
                depth = image[0,:,:,-1].cpu().numpy(); yy,xx=np.mgrid[:height,:a.width]
                points = np.stack(((xx-a.width/2)*depth/focal,(yy-height/2)*depth/focal,depth),axis=-1)
                sizes = np.array([np.linalg.norm(np.std(points[m],axis=0))*2 for m in masks],dtype='f4')
                temporary=path.with_suffix(".pending.npz")
                np.savez_compressed(temporary,masks=np.stack(masks),sizes=sizes)
                temporary.replace(path)
                print(f'Masks {frame*a.views+view+1}/{len(times)*a.views}: {len(masks)}',flush=True)
            samples.append((t,view,path))
    del generator
    if 'model' in locals(): del model
    if device.type=='mps':torch.mps.empty_cache()
    elif device.type=='cuda':torch.cuda.empty_cache()
    features = torch.nn.Parameter(torch.randn(len(source),32,device=device)*.01)
    gate = torch.nn.Sequential(torch.nn.Linear(1,32),torch.nn.Sigmoid()).to(device)
    optimizer = torch.optim.Adam([features]+(list(gate.parameters()) if not dynamic else []),lr=a.lr)
    support = torch.zeros(len(source),dtype=torch.bool,device=device)
    links = lifetime_links(xyz,motion,center,sigma,opacity,rgb,scales,times,a.bridge_radius) if dynamic else np.empty((0,2),dtype=np.int64)
    links = torch.as_tensor(links,device=device,dtype=torch.long)
    # Small spatial neighbourhood stabilizes static SAGA-style affinities.
    neighbours = None
    if not dynamic:
        from scipy.spatial import cKDTree
        _, neighbours = cKDTree(xyz).query(xyz,k=min(8,len(xyz)),workers=4)
        neighbours=torch.as_tensor(neighbours,device=device)
    print(f'Training {a.method}: {len(source)} Gaussians, {len(links)} lifetime bridges',flush=True)
    sizes_all = np.sort(np.concatenate([np.load(path)['sizes'] for _,_,path in samples]))
    rng = np.random.default_rng(a.seed); history=[]; loaded={}
    for step in range(a.steps):
        # Chronological stream, with views shuffled within each timestamp.
        if dynamic:
            index=(step//a.views)%len(times)*a.views+int(rng.integers(a.views))
        else:
            index=int(rng.integers(len(samples)))
        t,view,path=samples[index]
        if index not in loaded:
            data=np.load(path);loaded[index]=(data['masks'],data['sizes'])
        masks,sizes=loaded[index]
        quantile=float(rng.uniform(.05,.95)) if not dynamic else .5
        scale=float(np.quantile(sizes_all,quantile))
        # At a chosen scale, finer masks merge into larger enclosing masks.
        eligible=np.flatnonzero(sizes>=scale)
        if len(eligible)<2: eligible=np.argsort(sizes)[-min(4,len(sizes)):]
        labels=np.full((height,a.width),-1,np.int32)
        for j in eligible[np.argsort(-sizes[eligible])]:labels[masks[j]]=j
        valid=np.flatnonzero(labels.ravel()>=0)
        pixels=rng.choice(valid,size=min(384,len(valid)),replace=False)
        if prompt_pixels and abs(float(angles[view]))<1e-5 and (not dynamic or abs(t-(a.prompt_time or 0))<1e-5):
            # Revisit the actual first stroke, rather than relying on random samples
            # to happen to supervise the Gaussian selected by the desktop picker.
            extra=np.array([i for i in prompt_pixels if labels.ravel()[i]>=0],dtype=np.int64)
            pixels=np.unique(np.concatenate((pixels,extra)))
        target=torch.as_tensor(labels.ravel()[pixels],device=device)
        normed=F.normalize(features,dim=-1)
        if neighbours is not None:
            neighbour=neighbours[:,step%neighbours.shape[1]]
            normed=(normed+normed[neighbour])*.5
        if device.type=='mps':
            image,alpha,_=render(t,view,normed,pixels=pixels)
            rendered=image[0]
        else:
            image,alpha,_=render(t,view,normed)
            rendered=image[0].reshape(-1,32)[torch.as_tensor(pixels,device=device)]
        selected=rendered
        if not dynamic:selected=selected*gate(torch.tensor([[quantile]],device=device))
        selected=F.normalize(selected,dim=-1)
        similarity=selected@selected.T
        upper=torch.triu(torch.ones_like(similarity,dtype=torch.bool),diagonal=1)
        positive=(target[:,None]==target[None,:]) & upper
        negative=(target[:,None]!=target[None,:]) & upper
        loss=similarity.sum()*0
        if positive.any():loss=loss+(1-similarity[positive]).mean()
        if negative.any():loss=loss+similarity[negative].relu().mean()
        # Norm regularization prevents transparency mixtures from hiding disagreement.
        loss=loss+.05*(1-rendered.norm(dim=-1)).square().mean()
        if len(links) and a.bridge_weight:
            pair=links[torch.randint(len(links),(min(8192,len(links)),),device=device)]
            loss=loss+a.bridge_weight*(1-(F.normalize(features[pair[:,0]],dim=-1)*F.normalize(features[pair[:,1]],dim=-1)).sum(-1)).mean()
        if not torch.isfinite(loss):raise ValueError('Nonfinite training loss')
        optimizer.zero_grad(set_to_none=True);loss.backward()
        support |= features.grad.abs().sum(-1)>1e-10
        optimizer.step()
        if step%25==0 or step==a.steps-1:
            row=dict(step=step,loss=float(loss.detach()),supported=int(support.sum()),seconds=time.time()-started)
            history.append(row);print(json.dumps(row),flush=True)
    if sha256(a.ply) != manifest["asset_sha256"]:
        raise ValueError("Source PLY changed during analysis; refusing to publish mismatched features")
    with torch.no_grad():
        values=F.normalize(features,dim=-1)
        if neighbours is not None:values=values[neighbours].mean(1)
        gates=gate(torch.linspace(0,1,129,device=device)[:,None]).cpu().numpy() if not dynamic else None
        header=write_field(a.output,a.ply,values.cpu().numpy(),support.float().cpu().numpy(),gates,
            method=('Split4D-inspired' if dynamic else 'SAGA-style')+' '+('Metal' if device.type=='mps' else 'gsplat')+' prototype',
            implementation='splatlight-feature-v1',seed=a.seed,steps=a.steps,mask_manifest=manifest,
            arguments=vars(a),torch_version=torch.__version__,cuda_version=torch.version.cuda,
            metal_projection_commit='84e8c3a433f71c107e9387d3f72a765436c11f6e' if device.type=='mps' else None,
            bridge_count=len(links),bridge_weight=a.bridge_weight,geometry_frozen=True,
            omissions=['DINOv2 warmup','paper sampling/loss parity','SAM video identity propagation'],
            history=history,seconds=time.time()-started)
    Path(a.output+'.report.json').write_text(json.dumps(header,indent=2))
    print('DONE '+a.output,flush=True)


if __name__ == '__main__':
    main()
