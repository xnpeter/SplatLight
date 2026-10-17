#!/usr/bin/env python3
"""Measure 8-bit displayed-frame differences; produce an honest local comparison sheet."""
import json, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont
root=Path(sys.argv[1]); rows=[]
for view in ['webview','webview-right','webview-left']:
    meta=root/(view+'-live')/'capture.json'
    if not meta.exists() or not (root/(view+'-baked')/'capture.json').exists():continue
    for frame in json.loads(meta.read_text())['frames']:
        fn=frame['file'];a=np.array(Image.open(root/(view+'-live')/fn).convert('RGB')).astype(np.float32);b=np.array(Image.open(root/(view+'-baked')/fn).convert('RGB')).astype(np.float32)
        d=np.abs(a-b); pixel=d.max(axis=2); mse=np.mean(d*d)
        item={'view':view,'time':frame['time'],'file':fn,'mae_255':float(d.mean()),'rmse_255':float(np.sqrt(mse)),'psnr_db':float(20*np.log10(255/np.sqrt(mse))) if mse else None,'max_channel_255':int(d.max()),'pixels_over_2':float(np.mean(pixel>2)),'pixels_over_8':float(np.mean(pixel>8))}
        orig=root/(view+'-original')/fn
        if orig.exists():
            o=np.array(Image.open(orig).convert('RGB')).astype(np.float32)
            roi=np.maximum(np.abs(a-o).max(axis=2),np.abs(b-o).max(axis=2))>2
            item.update({'changed_roi_pixels':int(roi.sum()),'changed_roi_mae_255':float(d[roi].mean()) if roi.any() else 0,'changed_roi_rmse_255':float(np.sqrt(np.mean(d[roi]**2))) if roi.any() else 0})
        rows.append(item)
summary={'scope':'1920x1080 displayed RGB8 frames, no perceptual claim from PSNR alone; no image alignment; same desktop renderer/camera/time/filter; source original vs baked with grade bypass','frames':rows,'worst':max(rows,key=lambda r:r['rmse_255'])}
(root/'render-errors.json').write_text(json.dumps(summary,indent=2))
worst=summary['worst'];view=worst['view'];fn=worst['file'];a=Image.open(root/(view+'-live')/fn).convert('RGB');b=Image.open(root/(view+'-baked')/fn).convert('RGB');d=np.abs(np.asarray(a).astype(np.int16)-np.asarray(b).astype(np.int16));heat=Image.fromarray(np.clip(d*8,0,255).astype(np.uint8))
try:font=ImageFont.truetype('/System/Library/Fonts/Supplemental/Arial.ttf',22)
except OSError:font=ImageFont.load_default()
# Select the fixed-size ROI with the greatest sum of squared error, not just a single hot pixel.
energy=(d.astype(np.float32)**2).sum(axis=2);size=384;best=(-1,0,0)
for y in range(0,1080-size+1,32):
 for x in range(0,1920-size+1,32):
  e=energy[y:y+size,x:x+size].sum()
  if e>best[0]:best=(e,x,y)
_,x,y=best;box=(x,y,x+size,y+size);sheet=Image.new('RGB',(1920,930),'#15181d');draw=ImageDraw.Draw(sheet)
for i,(im,label) in enumerate([(a,'Live grade'),(b,'Baked PLY'),(heat,'Absolute difference x8')]):
 draw.text((i*640+14,12),label,fill='white',font=font);sheet.paste(im.resize((640,360)),(i*640,46));draw.rectangle((i*640+x/3,46+y/3,i*640+(x+size)/3,46+(y+size)/3),outline='#58d8b4',width=2)
 sheet.paste(im.crop(box).resize((480,480)),(i*640+80,426))
draw.text((14,909),f"{view}, t={worst['time']:.3f}s | worst sampled full-frame RMSE {worst['rmse_255']:.3f}/255 | crop enlarged 1.25x",fill='white',font=font)
sheet.save(root/'comparison-worst.png');a.crop(box).save(root/'worst-live-crop.png');b.crop(box).save(root/'worst-baked-crop.png')
# Lossless animated toggle: same pixels, no invented interpolation.
a.crop(box).save(root/'worst-blink.webp',save_all=True,append_images=[b.crop(box)],duration=[800,800],loop=0,lossless=True)
print(json.dumps({'frames':len(rows),'worst':worst,'roi_worst':max((r for r in rows if 'changed_roi_rmse_255' in r),key=lambda r:r['changed_roi_rmse_255'])},indent=2))
# Plain local HTML allows a full-resolution wipe and switching across all captured samples.
assets=[{'label':f"{r['view']} / {r['time']:.3f}s",'live':r['view']+'-live/'+r['file'],'baked':r['view']+'-baked/'+r['file']} for r in rows]
html='''<!doctype html><meta charset="utf-8"><title>SH3 烘焙对比</title><style>body{background:#171a20;color:#eee;font:16px system-ui;margin:24px}select,button{font:inherit;margin:8px}#stage{position:relative;width:min(100%,1920px);aspect-ratio:16/9}img{position:absolute;width:100%;height:100%;object-fit:contain}#b{clip-path:inset(0 50% 0 0)}input{width:min(100%,1920px)}p{max-width:1000px;line-height:1.6}</style><h2>实时调色 / 烘焙 SH3</h2><p>完整 1288 万高斯；胸前 Window 跟踪 300 帧；固定曝光 +0.5、Gamma +0.3。屏幕上限两侧均为 6%。左侧为烘焙 PLY，右侧为实时调色。拖动划线比较；选择时间与机位。差异图放大 8 倍，不能代表正常观看的差异幅度。</p><select id="frames"></select><button id="toggle">左右切换</button><div id="stage"><img id="a"><img id="b"></div><input id="wipe" type="range" min="0" max="100" value="50"><p><a href="comparison-worst.png">最大误差样本及局部放大</a> · <a href="render-errors.json">全部测量结果</a></p><script>const data=DATA;const select=document.getElementById('frames'),a=document.getElementById('a'),b=document.getElementById('b'),wipe=document.getElementById('wipe');data.forEach((r,i)=>select.add(new Option(r.label,i)));function show(){const r=data[select.value];a.src=r.live;b.src=r.baked;}select.onchange=show;wipe.oninput=()=>b.style.clipPath=`inset(0 ${100-wipe.value}% 0 0)`;document.getElementById('toggle').onclick=()=>{wipe.value=wipe.value>50?0:100;wipe.oninput()};show();</script>'''.replace('DATA',json.dumps(assets));(root/'compare.html').write_text(html)
