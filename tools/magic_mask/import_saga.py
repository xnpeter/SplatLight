#!/usr/bin/env python3
"""Import official SAGA saved/smoothed contrastive feature PLY and scale gate.

No nearest-neighbour remapping: all frozen geometric attributes must match row
for row. Run against the exact original 3DGS PLY used to train SAGA.
"""
import argparse
import numpy as np
from field import read_ply, write_field


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--ply', required=True)
    p.add_argument('--features', required=True)
    p.add_argument('--scale-gate', required=True)
    p.add_argument('--output', required=True)
    a = p.parse_args()
    import torch
    source, trained = read_ply(a.ply), read_ply(a.features)
    if 't' in source.dtype.names:
        raise ValueError('Official SAGA importer is for static 3DGS')
    geometric = ['x', 'y', 'z', 'opacity'] + [f'scale_{i}' for i in range(3)] + [f'rot_{i}' for i in range(4)]
    if len(source) != len(trained) or any(not np.array_equal(source[k], trained[k]) for k in geometric):
        raise ValueError('SAGA geometry or row order changed; refusing ambiguous remapping')
    features = np.stack([trained[f'f_{i}'] for i in range(32)], axis=1)
    state = torch.load(a.scale_gate, map_location='cpu', weights_only=True)
    weight, bias = state['0.weight'].numpy(), state['0.bias'].numpy()
    if weight.shape != (32, 1) or bias.shape != (32,):
        raise ValueError('Expected SAGA Linear(1,32)+Sigmoid adaptive gate')
    gates = 1 / (1 + np.exp(-(np.linspace(0, 1, 129)[:, None] @ weight.T + bias)))
    support = (np.linalg.norm(features, axis=1) > 1e-8).astype('f4')
    h = write_field(a.output, a.ply, features, support, gates,
                    method='SAGA upstream import', feature_source=a.features,
                    scale_coordinate='SAGA normalized quantile', geometry_verified=True)
    print(h)


if __name__ == '__main__':
    main()
