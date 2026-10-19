#!/usr/bin/env python3
"""Render reproducible feature-query evidence; no SAM-as-ground-truth claims."""
import argparse,json,struct
from pathlib import Path
import numpy as np
from field import read_ply,sha256
from analyze import camera_matrix


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--ply',required=True);p.add_argument('--field',required=True);p.add_argument('--camera',required=True);p.add_argument('--output',required=True)
    p.add_argument('--seed-pixel',nargs=2,type=int,default=[205,155]);p.add_argument('--times',nargs='+',type=float,default=[0,3,6,9.96]);p.add_argument('--threshold',type=float,default=.7);a=p.parse_args()
    import torch
    import torch.nn.functional as F
    from gsplat import rasterization
    from PIL import Image,ImageDraw
    torch.set_num_threads(4);device='cuda';root=Path(a.output);root.mkdir(parents=True,exist_ok=True)
    with open(a.field,'rb') as file:
        assert file.read(8)==b'SLFEAT01';h=json.loads(file.read(struct.unpack('<I',file.read(4))[0]));offset=file.tell()
    assert h['asset_sha256']==sha256(a.ply)
    n,dim=h['count'],h['dimensions'];data=np.memmap(a.field,mode='r',dtype='<f4',offset=offset)
    features=torch.tensor(np.array(data[:n*dim]).reshape(n,dim),device=device)
    support=torch.tensor(np.array(data[n*dim:n*(dim+1)]),device=device)
    gates=data[n*(dim+1):].reshape(h['gate_count'],dim)
    if len(gates):features*=torch.tensor(np.array(gates[len(gates)//2]),device=device)
    features=F.normalize(features,dim=-1)
    src=read_ply(a.ply);stack=lambda names: torch.tensor(np.stack([src[k] for k in names],axis=-1),device=device)
    xyz=stack(['x','y','z']);q=F.normalize(stack([f'rot_{k}' for k in range(4)]),dim=-1);scale=stack([f'scale_{k}' for k in range(3)]).exp();opacity=torch.tensor(np.array(src['opacity']),device=device).sigmoid();rgb=.5+.28209479177387814*stack([f'f_dc_{k}' for k in range(3)])
    dynamic='t' in src.dtype.names;center=torch.tensor(np.array(src['t']),device=device) if dynamic else torch.zeros(n,device=device);sigma=torch.tensor(np.array(src['t_scale']),device=device).exp() if dynamic else torch.full((n,),1e10,device=device);motion=stack([f'motion_{k}' for k in range(3)]) if dynamic else torch.zeros_like(xyz)
    camera=json.loads(Path(a.camera).read_text());height,width=216,384;focal=height*.5/np.tan(np.deg2rad(camera.get('fov',50)*.5));K=torch.tensor([[focal,0,width/2],[0,focal,height/2],[0,0,1]],dtype=torch.float32,device=device)[None]
    def render(t,colors,angle=0):
        dt=t-center;alpha=opacity*torch.exp(-.5*(dt/sigma)**2);view=torch.tensor(camera_matrix(camera,angle),device=device)[None]
        return rasterization(xyz+motion*dt[:,None],q,scale,alpha,colors,view,K,width,height,near_plane=.05,packed=True)[0][0]
    color=torch.zeros((n,1),device=device,requires_grad=True);out=render(a.times[0],color);x,y=a.seed_pixel;out[y,x,0].backward();contribution=color.grad[:,0];idx=int(torch.argmax(contribution*(support>0)));assert float(contribution[idx])>0
    similarity=features@features[idx];u=((similarity-a.threshold)/.08+.5).clamp(0,1);weights=u*u*(3-2*u)*(support>0)
    alive0=opacity*torch.exp(-.5*((a.times[0]-center)/sigma)**2)>.01
    fixed=weights*alive0
    records=[];sheet=Image.new('RGB',(width*3,(height+24)*len(a.times)))
    for row,t in enumerate(a.times):
        with torch.no_grad():
            original=render(t,rgb).clamp(0,1);graded=render(t,rgb*(1-weights[:,None])+rgb*torch.tensor([1.6,.7,.7],device=device)*weights[:,None]).clamp(0,1)
            matte=render(t,weights[:,None]);baseline=render(t,fixed[:,None]);alive=opacity*torch.exp(-.5*((t-center)/sigma)**2)>.01
            record=dict(time=t,selected_alive=int(((weights>.5)&alive).sum()),selected_newborn=int(((weights>.5)&alive&~alive0).sum()),matte_mass=float(matte.sum()),first_frame_ids_mass=float(baseline.sum()))
            records.append(record)
            highlight=original*.35+matte*torch.tensor([.05,.65,.35],device=device)
            images=[original,highlight.clamp(0,1),graded]
            for col,image in enumerate(images):
                im=Image.fromarray((image.cpu().numpy()*255).astype('uint8'));im.save(root/f'{row}-{col}.png');sheet.paste(im,(col*width,row*(height+24)));ImageDraw.Draw(sheet).text((col*width+4,row*(height+24)+height+3),f't={t:g} '+['source','selection','grade'][col],fill='white')
    with torch.no_grad():
        novel=render(a.times[-1],rgb*(1-weights[:,None])+rgb*torch.tensor([1.6,.7,.7],device=device)*weights[:,None],.09).clamp(0,1)
        Image.fromarray((novel.cpu().numpy()*255).astype('uint8')).save(root/'novel-view.png')
    sheet.save(root/'contact-sheet.png');report=dict(feature_id=h['id'],seed_index=idx,seed_pixel=a.seed_pixel,threshold=a.threshold,frames=records,method=h['method'],caveat='Diagnostic coverage and images, not independently annotated accuracy. Training masks are not ground truth.')
    (root/'validation.json').write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
if __name__=='__main__':main()
