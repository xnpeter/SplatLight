"""Numerical oracle for 32-channel compositing/adjoint, occlusion and time sampling."""
import unittest
import torch
from metal_renderer import MetalView


@unittest.skipUnless(torch.backends.mps.is_available(),'Apple Metal required')
class MetalTests(unittest.TestCase):
    def scene(self,t=0):
        x=torch.tensor([[0.,0.,2.],[.03,0.,2.3],[-.2,.1,3.]],device='mps')
        x=x+torch.tensor([[t*.2,0,0],[0,0,0],[0,0,0]],device='mps')
        q=torch.tensor([[1.,0,0,0]]*3,device='mps');s=torch.full((3,3),.15,device='mps')
        o=torch.tensor([.8,.6,.9],device='mps')*torch.exp(torch.tensor(-t*t,device='mps'))
        return MetalView(x,q,s,o,torch.eye(4,device='mps'),torch.tensor([[25.,0,16],[0,25.,12],[0,0,1]],device='mps'),32,24)

    def test_forward_and_adjoint(self):
        torch.manual_seed(4);v=self.scene();f=torch.randn(3,32,device='mps',requires_grad=True)
        pixels=torch.tensor([0,12*32+16,12*32+17,11*32+14,23*32+31])
        image,alpha,_=v.render(f,pixels)
        cpu=f.detach().cpu().requires_grad_();xy=v.xy.cpu();con=v.conics.cpu();op=v.opacity.cpu()
        expected=[];coverage=[]
        for p in pixels:
            pos=torch.tensor([int(p)%32+.5,int(p)//32+.5]);T=1.;out=torch.zeros(32)
            for g in range(3):
                d=pos-xy[g];a=min(.99,float(op[g]*torch.exp(-.5*(con[g,0]*d[0]**2+2*con[g,1]*d[0]*d[1]+con[g,2]*d[1]**2))))
                if a<1/255:continue
                if T*(1-a)<1e-4:break
                out=out+T*a*cpu[g];T*=1-a
            expected.append(out);coverage.append(1-T)
        expected=torch.stack(expected)
        torch.testing.assert_close(image[0].cpu(),expected,atol=2e-5,rtol=2e-5)
        torch.testing.assert_close(alpha.flatten().cpu(),torch.tensor(coverage),atol=2e-5,rtol=2e-5)
        gradient=torch.randn_like(expected);(image[0]*gradient.to('mps')).sum().backward();(expected*gradient).sum().backward()
        torch.testing.assert_close(f.grad.cpu(),cpu.grad,atol=2e-5,rtol=2e-5)
        full,_,_=v.render(f.detach());torch.testing.assert_close(full[0].reshape(-1,32)[pixels].cpu(),image[0].detach().cpu())

    def test_dynamic_and_sh(self):
        v=self.scene();future=self.scene(1);f=torch.ones(3,3,device='mps')
        a,_,_=v.render(f,depth=True);b,_,_=future.render(f,depth=True)
        self.assertGreater(float((a-b).abs().max()),.01)
        sh=torch.zeros(3,16,3,device='mps');sh[:,0,:]=.5/.28209479177387814
        c,_,_=v.render(sh,depth=True);torch.testing.assert_close(a,c,atol=1e-5,rtol=1e-5)
        with self.assertRaises(ValueError):v.render(f,[-1])

    def test_anisotropic_projection(self):
        x=torch.tensor([[.2,-.1,2.]])
        q=torch.tensor([[.9238795,0.,0.,.3826834]]);q=q/q.norm(dim=-1,keepdim=True)
        s=torch.tensor([[.1,.3,.2]])
        v=MetalView(x.to('mps'),q.to('mps'),s.to('mps'),torch.tensor([.8],device='mps'),
                    torch.eye(4,device='mps'),torch.tensor([[25.,0,16],[0,25.,12],[0,0,1]],device='mps'),32,24)
        w,a,b,c=q[0];r=torch.tensor([[1-2*(b*b+c*c),2*(a*b-w*c),2*(a*c+w*b)],
            [2*(a*b+w*c),1-2*(a*a+c*c),2*(b*c-w*a)],
            [2*(a*c-w*b),2*(b*c+w*a),1-2*(a*a+b*b)]])
        j=torch.tensor([[12.5,0,-1.25],[0,12.5,.625]])
        cov=j@r@torch.diag(s[0]**2)@r.T@j.T+torch.eye(2)*.3
        inv=torch.linalg.inv(cov)
        torch.testing.assert_close(v.xy.cpu(),torch.tensor([[18.5,10.75]]),atol=1e-5,rtol=1e-5)
        torch.testing.assert_close(v.conics[0].cpu(),torch.stack((inv[0,0],inv[0,1],inv[1,1])),atol=1e-5,rtol=1e-5)

if __name__=='__main__':unittest.main()
