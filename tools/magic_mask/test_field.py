import json
import struct
import tempfile
import unittest
from pathlib import Path
import numpy as np
from field import read_ply, write_field, sha256

class FieldTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.root=Path(self.temp.name);self.ply=self.root/'a.ply'
        self.ply.write_bytes(b'ply\nformat binary_little_endian 1.0\nelement vertex 3\nproperty float x\nproperty float y\nproperty float z\nend_header\n'+np.arange(9,dtype='<f4').tobytes())
    def tearDown(self):self.temp.cleanup()
    def test_roundtrip_identity(self):
        path=self.root/'a.slfeatures';features=np.eye(3,dtype='f4');h=write_field(path,self.ply,features,[1,1,0],method='test')
        with open(path,'rb') as f:
            self.assertEqual(f.read(8),b'SLFEAT01');size=struct.unpack('<I',f.read(4))[0];read=json.loads(f.read(size));values=np.frombuffer(f.read(),dtype='<f4')
        self.assertEqual(h,read);self.assertEqual(h['asset_sha256'],sha256(self.ply));self.assertEqual(h['count'],3);np.testing.assert_equal(values[:9],features.ravel());self.assertFalse(h['dynamic'])
        self.assertEqual(list(read_ply(self.ply)['x']),[0,3,6])
    def test_rejects_mismatch_and_nonfinite(self):
        path=self.root/'b.slfeatures'
        with self.assertRaises(ValueError):write_field(path,self.ply,np.zeros((2,3)),[1,1])
        with self.assertRaises(ValueError):write_field(path,self.ply,np.full((3,3),np.nan),[1,1,1])
        with self.assertRaises(ValueError):write_field(path,self.ply,np.ones((3,3)),[1,-1,1])
        self.assertFalse(path.exists())

if __name__=='__main__':unittest.main()
