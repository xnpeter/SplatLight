import unittest
import numpy as np
from rebind_layout import exact_indices

class RebindTests(unittest.TestCase):
    def setUp(self):
        self.source=np.array([(1.,2.),(3.,4.),(5.,6.)],dtype=[('x','<f4'),('opacity','<f4')])
    def test_subset_permutation(self):
        np.testing.assert_array_equal(exact_indices(self.source,self.source[[2,0]]),[2,0])
    def test_changed_record_rejected(self):
        target=self.source[[2,0]].copy();target['opacity'][0]=np.nextafter(target['opacity'][0],np.float32(10))
        with self.assertRaises(ValueError):exact_indices(self.source,target)
    def test_ambiguous_duplicates_rejected(self):
        with self.assertRaises(ValueError):exact_indices(self.source,self.source[[0,0]])
        with self.assertRaises(ValueError):exact_indices(self.source[[0,0,1]],self.source[[1]])

if __name__=='__main__':unittest.main()
