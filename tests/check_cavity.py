"""Check the curved soundboard / air joint against direct quadrature (NumPy)."""
from pathlib import Path
import sys
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from model import solve as m


def check_trace():
    # Include the removable singularity a=k in the constant-width part,
    # and independent oscillatory terms along the long and short axes.
    a = np.array([0., m.kx[0], m.kx[9], 7.053, 13.95])
    b = np.array([0., 1.15, 5., 11.6, 18.])
    joined = m.curved_trace(a,b)
    # Match the y samples, but independently integrate in x with
    # Gauss-Legendre on the physical interval [0, width(y)].
    node,weight = np.polynomial.legendre.leggauss(112)
    y = m.midpoint(224,m.L)[:,None]
    width = m.outline(y)
    x = .5*width*(node+1)
    area = (.5*m.L/len(y))*width*weight
    air = np.cos((m.W*x/width)[...,None]*a)*np.cos((m.L-y)[...,None]*b)
    mask = np.array([0, 1, m.NY, 8*m.NY+23, m.N-1])
    plate = m.norm*np.sin(x[...,None]*m.A[mask])*np.sin(y[...,None]*m.B[mask])
    rim = m.rim(x,np.broadcast_to(y,x.shape))
    basis = np.concatenate((plate,rim),axis=2)
    reference = np.einsum("xyk,xyl,xy->kl",basis,air,area)
    error = np.max(np.abs(joined[np.r_[mask,m.N:m.N+4]]-reference))
    assert error < 1.e-10, error
    print("Maximum trace error",error)


def check_normal():
    y = np.linspace(.92,m.L-.01,65)
    h = 1.e-5
    finite = (m.outline(y+h)-m.outline(y-h))/(2*h)
    error = np.max(np.abs(finite-m.width_slope(y)))
    assert error < 1.e-8, error
    print("Maximum side derivative error",error)


if __name__ == "__main__":
    check_trace()
    check_normal()
