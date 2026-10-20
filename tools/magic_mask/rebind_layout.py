"""Rebind analysis to an exactly verified subset/permutation of the original PLY.

Only bit-identical complete vertex records are accepted. No spatial matching,
interpolation, topology guessing, or feature reuse across changed Gaussians.
"""
import argparse
import json
import struct
from pathlib import Path
import numpy as np
from field import read_ply, sha256, write_field


def exact_indices(source, target):
    if source.dtype != target.dtype:
        raise ValueError('PLY property layouts differ')
    size = source.dtype.itemsize
    original = np.asarray(source).view(np.dtype((np.void, size))).reshape(-1)
    wanted = np.asarray(target).view(np.dtype((np.void, size))).reshape(-1)
    order = np.argsort(original)
    sorted_rows = original[order]
    if np.any(sorted_rows[1:] == sorted_rows[:-1]):
        raise ValueError('Duplicate source rows: correspondence is ambiguous')
    positions = np.searchsorted(sorted_rows, wanted)
    if np.any(positions >= len(source)) or not np.array_equal(sorted_rows[positions], wanted):
        raise ValueError('Target contains changed or unknown Gaussian records')
    indices = order[positions]
    if len(np.unique(indices)) != len(indices):
        raise ValueError('Target duplicates a Gaussian')
    return indices


def rebind(source_path, target_path, field_path, output):
    source, target = read_ply(source_path), read_ply(target_path)
    source_hash, target_hash = sha256(source_path), sha256(target_path)
    with open(field_path, 'rb') as f:
        if f.read(8) != b'SLFEAT01':
            raise ValueError('Invalid feature file')
        length = struct.unpack('<I', f.read(4))[0]
        if length > 1024 * 1024:
            raise ValueError('Oversized feature header')
        header = json.loads(f.read(length))
        offset = f.tell()
    n, d, g = header['count'], header['dimensions'], header['gate_count']
    if header['asset_sha256'] != source_hash or n != len(source) or not 1 <= d <= 64 or not 0 <= g <= 256:
        raise ValueError('Analysis does not match original PLY')
    if bool(header['dynamic']) != ('t' in source.dtype.names):
        raise ValueError('Analysis time model differs')
    if Path(field_path).stat().st_size != offset + 4 * (n * (d + 1) + g * d):
        raise ValueError('Feature payload size mismatch')
    payload = np.memmap(field_path, mode='r', dtype='<f4', offset=offset)
    indices = exact_indices(source, target)
    features = payload[:n*d].reshape(n, d)[indices]
    support = payload[n*d:n*(d+1)][indices]
    gates = payload[n*(d+1):].reshape(g, d)
    if sha256(source_path) != source_hash or sha256(target_path) != target_hash:
        raise ValueError('Source changed during correspondence validation')
    return write_field(output, target_path, features, support, gates,
                       method=header['method'], provenance=header,
                       layout_rebind={'verification': 'bit-identical complete vertex records',
                                      'source_sha256': source_hash, 'source_feature_id': header['id'],
                                      'retained': len(target), 'original': len(source)})


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ['source', 'target', 'features', 'output']:
        parser.add_argument('--' + key, required=True)
    a = parser.parse_args()
    print(json.dumps(rebind(a.source, a.target, a.features, a.output), indent=2))
