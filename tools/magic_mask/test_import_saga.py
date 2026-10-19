"""Interchange contract tests using synthetic upstream-format fixtures, not a quality benchmark."""
import json,struct,subprocess,sys,tempfile,unittest
from pathlib import Path
import numpy as np
import torch

class ImportTests(unittest.TestCase):
    def test_verified_geometry_and_scale_gate(self):
        with tempfile.TemporaryDirectory() as td:
            root=Path(td);geom=['x','y','z','opacity']+[f'scale_{i}' for i in range(3)]+[f'rot_{i}' for i in range(4)]
            def ply(path,names,rows):
                path.write_bytes(('ply\nformat binary_little_endian 1.0\nelement vertex 3\n'+''.join('property float '+n+'\n' for n in names)+'end_header\n').encode()+np.asarray(rows,dtype='<f4').tobytes())
            rows=np.arange(3*len(geom),dtype='f4').reshape(3,-1)*.01
            source=root/'source.ply';trained=root/'features.ply';gate=root/'gate.pt';output=root/'output.slfeatures'
            ply(source,geom,rows);ply(trained,geom+[f'f_{i}' for i in range(32)],np.concatenate((rows,np.eye(3,32)),axis=1))
            torch.save({'0.weight':torch.zeros(32,1),'0.bias':torch.zeros(32)},gate)
            command=[sys.executable,str(Path(__file__).with_name('import_saga.py')),'--ply',str(source),'--features',str(trained),'--scale-gate',str(gate),'--output',str(output)]
            subprocess.run(command,check=True,capture_output=True)
            with open(output,'rb') as f:
                self.assertEqual(f.read(8),b'SLFEAT01');header=json.loads(f.read(struct.unpack('<I',f.read(4))[0]));self.assertEqual(header['gate_count'],129);self.assertTrue(header['geometry_verified'])
            ply(trained,geom+[f'f_{i}' for i in range(32)],np.concatenate((rows[::-1],np.eye(3,32)),axis=1))
            self.assertNotEqual(subprocess.run(command,capture_output=True).returncode,0)
if __name__=='__main__':unittest.main()
