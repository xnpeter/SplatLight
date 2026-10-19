#!/usr/bin/env python3
"""Validate a production-exported SH3 PLY against live desktop rendering.

Requires numpy/Pillow and an experiment-enabled build for splatlight_render_project.
Does not assign or infer a training color space: the supplied project defines CST.
"""
import argparse
import json
import subprocess
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw


def integrity(source, baked):
    def header(f):
        lines = []
        while True:
            line = f.readline()
            if not line:
                raise ValueError('Truncated PLY header')
            lines.append(line)
            if line.strip() == b'end_header':
                break
        props = [line.split()[2].decode() for line in lines if line.startswith(b'property ')]
        count = next(int(line.split()[2]) for line in lines if line.startswith(b'element vertex '))
        return b''.join(lines), props, count
    with source.open('rb') as a, baked.open('rb') as b:
        ha, props, count = header(a)
        hb, other, n = header(b)
        if ha != hb or props != other or count != n:
            raise ValueError('Full export changed PLY header')
        indices = [i for i, p in enumerate(props) if p.startswith(('f_dc_', 'f_rest_'))]
        if len(indices) != 48:
            raise ValueError('Expected complete SH3')
        non_sh = [i for i in range(len(props)) if i not in indices]
        changed = 0
        for base in range(0, count, 32768):
            size = min(32768, count-base)*len(props)*4
            ra, rb = a.read(size), b.read(size)
            if len(ra) != size or len(rb) != size:
                raise ValueError('Truncated PLY payload')
            va = np.frombuffer(ra, dtype='<u4').reshape(-1, len(props))
            vb = np.frombuffer(rb, dtype='<u4').reshape(-1, len(props))
            if not np.array_equal(va[:, non_sh], vb[:, non_sh]):
                raise ValueError('Non-SH payload changed')
            changed += int(np.any(va[:, indices] != vb[:, indices], axis=1).sum())
        if a.read() != b.read():
            raise ValueError('PLY trailer changed')
    return {'gaussians': count, 'changed': changed, 'header_non_sh_and_trailer_identical': True,
            'bytes': baked.stat().st_size}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('project', type=Path)
    parser.add_argument('baked', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--binary-dir', type=Path, default=Path('build/app'))
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    project = json.loads(args.project.read_text())
    source = (args.project.parent/project['asset']).resolve()
    payload = integrity(source, args.baked)
    (args.output/'integrity.json').write_text(json.dumps(payload, indent=2))
    rows = []
    for angle in (0, -15, 15):
        view = f'view{angle:+d}'
        for mode in ('live', 'bypass'):
            folder = args.output/f'{view}-{mode}'
            with (args.output/f'{view}-{mode}.log').open('w') as log:
                subprocess.run([str(args.binary_dir/'splatlight_render_project'), str(args.project),
                                str(folder), mode, str(args.baked) if mode == 'bypass' else '-', str(angle)],
                               stdout=log, stderr=subprocess.STDOUT, check=True)
        frames = json.loads((args.output/f'{view}-live/capture.json').read_text())['frames']
        for frame in frames:
            live = np.array(Image.open(args.output/f'{view}-live'/frame['file']).convert('RGB'), dtype=np.float32)
            baked = np.array(Image.open(args.output/f'{view}-bypass'/frame['file']).convert('RGB'), dtype=np.float32)
            difference = np.abs(live-baked)
            rmse = float(np.sqrt(np.mean(difference**2)))
            rows.append(dict(view=view, **frame, rmse_255=rmse, mae_255=float(difference.mean()),
                             max_channel_255=float(difference.max()), pixels_over_2=float((difference.max(2)>2).mean()),
                             pixels_over_8=float((difference.max(2)>8).mean()),
                             psnr_db=float(20*np.log10(255/rmse)) if rmse else None))
        print(f'{view}: captured and compared {len(frames)} pairs', flush=True)
    worst = max(rows, key=lambda r: r['rmse_255'])
    summary = {'scope': '36 sampled pairs, same desktop Metal renderer, 1920x1080 RGB8, live project vs exported PLY with grading bypassed; not an HDR or continuous-time guarantee',
               'project': str(args.project), 'integrity': payload, 'frames': rows, 'worst': worst}
    (args.output/'render-errors.json').write_text(json.dumps(summary, indent=2))
    a = Image.open(args.output/f"{worst['view']}-live"/worst['file']).convert('RGB')
    b = Image.open(args.output/f"{worst['view']}-bypass"/worst['file']).convert('RGB')
    diff = Image.fromarray(np.clip(np.abs(np.asarray(a).astype(np.int16)-np.asarray(b).astype(np.int16))*8, 0, 255).astype(np.uint8))
    sheet = Image.new('RGB', (1920, 400), '#15181d'); draw = ImageDraw.Draw(sheet)
    for i, (im, label) in enumerate(((a,'Live CST'),(b,'Exported SH3 PLY'),(diff,'Absolute difference x8'))):
        draw.text((i*640+12, 12), label, fill='white'); sheet.paste(im.resize((640,360)), (i*640,40))
    sheet.save(args.output/'comparison-worst.png')
    print(json.dumps(worst, indent=2), flush=True)

if __name__ == '__main__':
    main()
