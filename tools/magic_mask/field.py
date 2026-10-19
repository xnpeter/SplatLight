"""Versioned, source-order-preserving selection interchange (numpy only)."""
import hashlib
import json
import os
import struct
import uuid
from pathlib import Path
import numpy as np


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(4 * 1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()


def read_ply(path):
    """Same float32, vertex-only subset as the desktop; preserves every row."""
    with open(path, 'rb') as f:
        if f.readline().strip() != b'ply':
            raise ValueError('Not a PLY')
        props, count, binary, vertex = [], 0, False, False
        for _ in range(10000):
            line = f.readline().decode('ascii').strip().split()
            if line == ['end_header']:
                break
            if line[:1] == ['format']:
                binary = line[1] == 'binary_little_endian'
            if line[:1] == ['element']:
                vertex = line[1] == 'vertex'
                if vertex:
                    count = int(line[2])
                elif int(line[2]):
                    raise ValueError('Only vertex PLY supported')
            if line[:1] == ['property'] and vertex:
                if len(line) != 3 or line[1] not in ('float', 'float32'):
                    raise ValueError('Only float32 properties supported')
                props.append(line[2])
        else:
            raise ValueError('Invalid PLY header')
        if not binary or not 0 < count <= 16777216 or len(set(props)) != len(props):
            raise ValueError('Unsupported PLY')
        offset = f.tell()
    data = np.memmap(path, mode='r', dtype=[(p, '<f4') for p in props], offset=offset, shape=(count,))
    return data


def write_field(path, ply, features, support, gates=None, **metadata):
    features = np.asarray(features, dtype='<f4')
    support = np.asarray(support, dtype='<f4')
    gates = np.empty((0, features.shape[1]), '<f4') if gates is None else np.asarray(gates, dtype='<f4')
    source = read_ply(ply)
    n, dim = features.shape
    if n != len(source) or not 1 <= dim <= 64 or support.shape != (n,) or gates.shape[1] != dim:
        raise ValueError('Feature dimensions do not match source order')
    if not all(np.isfinite(a).all() for a in (features, support, gates)):
        raise ValueError('Nonfinite feature payload')
    if np.any((support < 0) | (support > 1)) or np.any((gates < 0) | (gates > 1)):
        raise ValueError('Support and gates must lie in [0,1]')
    header = dict(metadata, id=str(uuid.uuid4()), asset_sha256=sha256(ply), count=n,
                  dimensions=dim, dynamic='t' in source.dtype.names, gate_count=len(gates), version=1)
    raw = json.dumps(header, ensure_ascii=False, allow_nan=False).encode()
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name(path.name + '.tmp-' + uuid.uuid4().hex)
    try:
        with open(temporary, 'wb') as f:
            f.write(b'SLFEAT01' + struct.pack('<I', len(raw)) + raw)
            for a in (features, support, gates):
                a.tofile(f)
            f.flush()
            os.fsync(f.fileno())
        os.replace(temporary, path)
    finally:
        temporary.unlink(missing_ok=True)
    return header
