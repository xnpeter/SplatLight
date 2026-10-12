# 4DGS Web Viewer

A single-file WebGL2 renderer for the 4DV-compatible single-file 4D Gaussian PLY
produced by `FreeTimeGsVanilla/src/export_4dv_ply.py`. It evaluates the motion
model directly, so one file plays the whole clip — there is no per-frame
sequence and nothing to stream.

Per frame, at time `T` seconds:

```
p(T)     = xyz + motion * (T - t)
alpha(T) = sigmoid(opacity) * exp(-0.5 * ((T - t) / exp(t_scale))^2)
```

## Run it

Serve the directory that contains both the viewer and the PLY, because the
viewer fetches the file over HTTP:

```bash
cd /Users/macbook/Documents/4DGS_SSH
python3 -m http.server 8777 --bind 127.0.0.1
```

Then open:

```
http://127.0.0.1:8777/web/index.html?url=/web/data/cook_spinach_web_sh0_2m.ply
```

Dragging a `.ply` onto the window works too, and needs no server.

Controls: left-drag orbits, right-drag or shift-drag pans, wheel zooms, space
toggles playback, arrow keys step one frame.

## Recommended camera

Inferring a good viewpoint from splats alone is unreliable for a forward-facing
capture. The viewer's own heuristic misreads this class of scene: it votes on the
surface normals of disc-shaped splats to find the vertical axis, and on
cook_spinach that picks `+X`, which is actually the direction the camera rig sits
in, not up.

So an explicit camera always wins. Put a `view` block in the `.4dv.json` sidecar
next to the PLY and the viewer will use it:

```json
"view": {
  "eye": [3.7264, -0.1628, -0.1193],
  "target": [-1.7526, 0.0849, -0.0909],
  "up": [0, 0, 1]
}
```

Those numbers come from the training cameras: `eye` is the mean COLMAP camera
centre, `up` is the mean camera up snapped to the nearest world axis, and
`target` is the opacity-weighted scene centroid projected onto the rig axis. For
cook_spinach the 21 cameras sit at `x ≈ +3.7` looking down `−X` with world up
`+Z`. `?cam=ex,ey,ez;tx,ty,tz;ux,uy,uz` overrides the sidecar for quick tests.

## 屏幕上限 is the control that matters

If the image is a uniform smear of colour, this is almost certainly why, and no
amount of camera adjustment will fix it.

A trained 3DGS scene contains a few Gaussians that land centimetres from a
camera position. World-space they are unremarkable — a radius of 0.02 in a scene
12 units across — but at a depth of 0.06 that projects to a sigma of ~660 px.
Being the nearest thing in the frame they composite last, over everything else.

`屏幕上限` rejects any splat whose projected sigma exceeds that percentage of
viewport height (default 6%). Culling on *projected* extent is what makes this
work: a world-space size cutoff either keeps the near-camera offenders or throws
away legitimate large background splats seen from far away.

`巨点剔除` is the coarser world-space cutoff, expressed as a percentile of the
size distribution. It defaults to off (100%) and is only useful for inspecting
how much of a scene is made of oversized Gaussians.

## Performance notes

On the cook_spinach build (1,844,948 splats, SH0) at 3840x2160:

| | |
|---|---|
| active splats per frame | 86k – 367k (4.6% – 19.9%) |
| CPU cull + depth sort | 13 – 25 ms |
| GPU draw | 0.1 – 0.3 ms |
| frame rate | 40 – 120 fps |

The temporal model is what keeps this cheap. Culling is a single comparison per
splat, because `alpha(T) > threshold` rearranges to a plain interval test:

```
|T - t| < sigma * sqrt(2 * ln(peak_alpha / threshold))
```

The half-width is precomputed once per threshold change, so the per-frame pass
needs no `exp` or `log` at all. Only the surviving 5–20% get a depth and go
through the 16-bit counting sort.

Note that the draw cost is negligible and the CPU pass dominates. If more splats
are needed, move the cull and sort to a Web Worker or a GPU compute pass before
reaching for a smaller file.

## Spherical harmonics

The vertex shader evaluates SH the same way the original 3DGS rasterizer does:
world-space `normalize(position - camera)`, degrees 0–3, INRIA channel order.
The panel slider drops the active degree without reloading. Degree 0 uses the
8-bit DC texture. Degrees 1–3 live in a float16 2D-array texture, one layer per
coefficient, so a lower degree is a prefix of the same upload.

`?sh=0`, `?sh=1` or `?sh=2` caps what is allocated at load time. If the full
degree does not fit in CPU or GPU memory, the loader steps down on its own and
the status line shows `2/3`.

## Optimized PLY layout

FreeTimeGsVanilla's `src/export_4dv_ply.py` writes this layout by default, so
the PLY exported after training is already optimized. The result is still a
standard 4D PLY with the same attributes and bit-identical values. An older PLY
can be rewritten in place of a re-export:

```bash
python3 src/export_4dv_ply.py \
    -i cook_spinach_full_sh3.ply -o cook_spinach_full_sh3_opt.ply --no-normals \
    --view-from /path/to/4DGS_SSH/web/data/cook_spinach_web_sh0_2m.4dv.json --verify
```

It drops splats whose peak alpha never exceeds `--layout-min-alpha` (default
0.01) or whose visible interval never overlaps the clip, and orders the rest by
time level, start frame and a Morton code. `--no-playback-layout` exports the
plain order. The level and
bucket sizes go into `comment layout_*` lines. Other readers ignore them; this
viewer turns them into a few contiguous ranges per frame. The layout is used
while the cull threshold is at or above `layout_ref_alpha`, below that the
viewer falls back to its own index.

Measured on cook_spinach in Chrome on an M1 Max, 1920x1080, SH3, 30 instants:

| | original 15.0M | optimized 12.9M |
|---|---|---|
| splats tested per frame | 4.44M | 1.95M |
| splats drawn per frame | 1.45M | 0.85M (frustum cull) |
| CPU cull + sort, median | 175 ms | 23 ms |
| whole frame incl. GPU, median | 239 ms | 54 ms |
| whole frame at 3840x2160 | 248 ms | 64 ms |
| load | 13.7 s | 11.0 s |

`?bench=30` reproduces these numbers, `?res=1920x1080` fixes the canvas size,
`?frustum=0` and `?layout=0` switch the two optimizations off, and `&check=1`
adds a frame diff with the frustum test on and off.

## Large files

The loader streams the PLY and never keeps the raw file as one buffer. After
the GPU upload it drops the JS copies of position, motion, colour and SH,
keeping only the arrays the CPU cull needs. Scenes above 3 million splats also
build a time index: short-lived splats are bucketed by centre time and only
the nearby buckets are scanned each frame.

A 15M-splat SH3 file is still about 1.8 GB of float16 coefficients plus about
1 GB of geometry textures. That can load on a machine with a comfortable
margin of RAM, and it will not be smooth — the draw is cheap, the CPU cull is
not. `?sh=1` is the practical high-quality compromise when SH3 does not fit.

## Limits

- **No depth test.** Splats are alpha-composited back-to-front, so the viewer
  cannot mix with conventional geometry.
- **CPU cull.** 1.84M splats occupy roughly 136 MB of GPU textures plus about
  60 MB of CPU arrays. The time index starts at 3 million splats.
