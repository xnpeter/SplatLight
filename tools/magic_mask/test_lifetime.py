"""Runs in the analysis environment (numpy/scipy; no CUDA required)."""
import unittest
import numpy as np
from analyze import lifetime_links, camera_matrix

class TemporalTests(unittest.TestCase):
    def test_lifetime_bridge_and_cross_object_gate(self):
        # Primitive 0 dies; primitive 1 is its moving successor. Primitive 2 is
        # spatially close but has an incompatible appearance, so no false link.
        xyz=np.array([[0,0,0],[1,0,0],[10,0,0],[11,0,0]],dtype='f4')
        motion=np.tile([1,0,0],(4,1));center=np.array([0,1,0,1]);sigma=np.full(4,.25)
        rgb=np.array([[.2,.2,.2],[.2,.2,.2],[0,0,0],[1,1,1]])
        links=lifetime_links(xyz,motion,center,sigma,np.ones(4),rgb,np.full((4,3),.1),[0,1],.2)
        np.testing.assert_array_equal(links,[[0,1]])
    def test_camera_matches_desktop_axis_convention(self):
        c={'eye':[0,0,5],'target':[0,0,0],'up':[0,1,0]};v=camera_matrix(c)
        np.testing.assert_allclose(v@np.array([0,0,0,1]),[0,0,5,1])
        np.testing.assert_allclose(v@np.array([0,1,0,1]),[0,-1,5,1])
if __name__=='__main__':unittest.main()
