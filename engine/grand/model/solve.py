"""Build the reduced coupled operator. No sound files or fitted audio filters.

The build calls this generator once per resolution. All lengths are in
metres, material constants in SI. See docs/en/physics.md or docs/ru/physics.md.
"""
import argparse
import os
from pathlib import Path

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--detailed", action="store_true", help="use the curved cavity and HD basis")
    parser.add_argument("--output-dir", type=Path, required=True)
    args = parser.parse_args()
    os.environ.setdefault("OPENBLAS_NUM_THREADS", "5")

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
PI = np.pi
W, L, DY = 1.53, 2.13, .205
DETAILED = __name__ == "__main__" and args.detailed
NX, NY = (46,64) if DETAILED else (38,52)
AIR_LIMIT = 1400 if DETAILED else 1120
ROOM_LIMIT = 210 if DETAILED else 180
N = NX*NY
# Soundboard grain follows the long axis. RT-0425, section 2.
RHO, EX, EY, G, NU = 390., .90e9, 11.6e9, .75e9, .37
T = .0090
AIR, C = 1.29, 340.
LID, SLOPE = .225, .69
SR, TAIL = 96000, 1440
BRIDGE_NODES = np.array([21,29,35,40,41,44,48,52,57,62,68,74,81,89,98,108])
SCALE = np.loadtxt(ROOT / "model/scale.csv", delimiter=",", encoding="utf-8-sig")
# SI unit-norm sine basis, plus rigid translations and rotations of the case.
kx = PI*np.arange(1, NX+1)/W
ky = PI*np.arange(1, NY+1)/L
A, B = np.repeat(kx, NY), np.tile(ky, NX)
norm = 2/np.sqrt(W*L)
body = 4


def position(note):
    return np.array([np.interp(note,SCALE[:,0],SCALE[:,i]) for i in (4,5)]) + [0,DY]


def rim(x,y):
    # Vertical translation, two rocking coordinates, and twist.
    a,b = 2*x/W-1,2*y/L-1
    return np.stack((np.ones_like(a),a,b,a*b),axis=-1)


def shape(x,y):
    return np.column_stack((norm*np.sin(np.outer(x,A))*np.sin(np.outer(y,B)),rim(x,y)))


def diagonalize(mass, stiffness):
    r = np.linalg.inv(np.linalg.cholesky(mass))
    s = r@stiffness@r.T
    z,q = np.linalg.eigh((s+s.T)*.5)
    assert z.min() > 0 and np.isfinite(z).all()
    return np.sqrt(z), r.T@q


def midpoint(n,length):
    return (np.arange(n)+.5)*(length/n)


def outline(y):
    # Right outline and the diagonal cut-off bar at the tail.
    return W - .84*np.maximum(0,y-.88)**1.48


def thickness(x,y):
    # Model D thickness endpoints. The smooth interpolation is a design
    # assumption, not a measured thickness map. Preserve the 6 mm skirt
    # in the numerical extension outside the supported wood.
    width = np.maximum(.001,outline(y))
    h = np.sin(PI*np.clip(x/width,0,1))*np.sin(PI*np.clip(y/L,0,1))
    return .006+(T-.006)*np.maximum(0.,h)**.55


def plate():
    # Build mass, slope and curvature Gramians for a nonuniform panel.
    # Separable sine/cosine products avoid a dense cells x modes matrix.
    x,y = (midpoint(160,W),midpoint(224,L)) if DETAILED else (midpoint(128,W),midpoint(160,L))
    sx,cx = np.sin(np.outer(x,kx)),np.cos(np.outer(x,kx))
    sy,cy = np.sin(np.outer(y,ky)),np.cos(np.outer(y,ky))
    X,Y = np.meshgrid(x,y,indexing="ij")
    r = rim(X,Y)
    cell = W*L/X.size
    t = thickness(X,Y)
    def gram(weight,fx=sx,fy=sy):
        def products(f):
            return (f[:,:,None]*f[:,None,:]).reshape(len(f),-1)
        g = (norm**2*cell)*(products(fx).T@weight@products(fy))
        return g.reshape(NX,NX,NY,NY).transpose(0,2,1,3).reshape(N,N)

    wood = gram(t)
    inertia = gram(t**3/12,cx,sy)*np.outer(A,A)+gram(t**3/12,sx,cy)*np.outer(B,B)
    mass = np.zeros((N+body,N+body))
    mass[:N,:N] = RHO*(wood+inertia)
    cases = np.array([86,39,48,29])
    cross = np.einsum("ui,vj,uvw->ijw",sx,sy,t[...,None]*r,optimize=True)
    mass[:N,N:] = norm*RHO*cell*cross.reshape(N,body)
    mass[N:,:N] = mass[:N,N:].T
    mass[N:,N:] = np.diag(cases)+RHO*cell*r.reshape(-1,body).T@(t[...,None]*r).reshape(-1,body)
    # Plane stress. The curvature terms scale as thickness cubed and
    # the shallow-crown stretching energy as thickness. Use a symmetric
    # shear correction evaluated at the mean panel thickness per wave.
    a,b = A*A,B*B
    C0 = EX*np.outer(a,a)+EY*np.outer(b,b)+NU*EX*(np.outer(a,b)+np.outer(b,a))
    D = t**3/(12*(1-NU**2*EX/EY))
    bend = gram(D)*C0 + gram(t**3/12,cx,cy)*(4*G*np.outer(A*B,A*B))
    t0 = t[X<outline(Y)].mean()
    shear = (5/6)*t0*(.065e9*a+.65e9*b)
    factor = 1/np.sqrt(1+np.diag(bend)/shear)
    stiffness = np.zeros_like(mass)
    stiffness[:N,:N] = bend*np.outer(factor,factor)+wood*(EY/21.**2)
    stiffness[N:,N:] = np.diag(cases*(2*PI*np.array([44,70,114,148]))**2)
    # Rim restraint acts on the normal slope.
    for i in range(NY):
        for edge in (np.ones(NX),(-1.)**np.arange(1,NX+1)):
            stiffness[i:N:NY,i:N:NY] += (2*70000/W)*np.outer(edge*kx,edge*kx)
    for i in range(NX):
        for edge in (np.ones(NY),(-1.)**np.arange(1,NY+1)):
            idx = slice(i*NY,(i+1)*NY)
            stiffness[idx,idx] += (2*70000/L)*np.outer(edge*ky,edge*ky)

    # Elastic foundation outside the curved rim. The outer sine
    # rectangle is only the computational embedding of the plate.
    bx,by = np.meshgrid(midpoint(128 if DETAILED else 82,W),midpoint(176 if DETAILED else 105,L))
    mask = bx>outline(by)
    rest = shape(bx[mask],by[mask])[:,:N]
    stiffness[:N,:N] += (4.e10*W*L/bx.size)*(rest.T@rest)

    def beams(segments,width,height,rho,e):
        # Integrate each beam on its own centreline. Use the actual
        # directional curvature, including the mixed derivative.
        rows = []
        spans = []
        for start,end in segments:
            start,end = np.array(start),np.array(end)
            length = np.linalg.norm(end-start)
            tx,ty = (end-start)/length
            n = max(6,int(np.ceil(length/(.007 if DETAILED else .010))))
            s = midpoint(n,1.)
            x,y = (start[:,None]+(end-start)[:,None]*s)
            # Round off the end of the rib over its outer 12 percent.
            h = height*(.40+.60*np.minimum(1,np.minimum(s,1-s)/.12)) if rho==RHO else np.full(n,height)
            spans.append((len(rows),len(rows)+n))
            rows.extend(zip(x,y,h,np.full(n,length/n),np.full(n,tx),np.full(n,ty)))
        x,y,h,ds,u,v = np.array(rows).T
        p = shape(x,y)
        sa,ca = np.sin(np.outer(x,A)),np.cos(np.outer(x,A))
        sb,cb = np.sin(np.outer(y,B)),np.cos(np.outer(y,B))
        slope = norm*(ca*sb*np.outer(u,A)+sa*cb*np.outer(v,B))
        # Composite beam, parallel-axis theorem with effective flange.
        area = width*h
        panel = thickness(x,y)
        flange = (.085 if rho==RHO else .105)*panel
        rest = EX*u**4 + EY*v**4 + 4*G*(u*v)**2
        ea,eb = area*e,flange*rest
        ei = e*area*h**2/12 + ea*eb/(ea+eb)*((panel+h)/2)**2
        mass[:] += p.T@((ds*rho*area)[:,None]*p)
        # Minimise the Timoshenko bending and shear energies jointly
        # along each continuous beam. Approximate rotary inertia by the
        # resulting static section rotations. Ribs have independent ends.
        shear = (5/6)*area*(.65e9 if rho==RHO else 1.08e9)
        for i,j in (spans if rho==RHO else [(0,len(rows))]):
            q = slice(i,j)
            step = .5*(ds[q][1:]+ds[q][:-1])
            k = .5*(ei[q][1:]+ei[q][:-1])/step
            grad = np.diff(np.eye(j-i),axis=0)
            kb = grad.T@(k[:,None]*grad)
            ks = (ds*shear)[q]
            rotation = np.linalg.solve(kb+np.diag(ks),ks[:,None]*slope[q])
            slip = slope[q]-rotation
            stiffness[:N,:N] += rotation.T@kb@rotation+slip.T@(ks[:,None]*slip)
            inertia = (ds*rho*area*h*h/12)[q]
            mass[:N,:N] += rotation.T@(inertia[:,None]*rotation)

    ribs=[]
    for i,y in enumerate(np.linspace(.11,L-.09,15)):
        end = outline(y)-.020
        ribs.append(((.045,y-.035),(end,y+.024+.038*np.sin(.43*i))))
    beams(ribs,.024,.026,RHO,EY)
    bridges = [(position(a),position(b)) for a,b in zip(BRIDGE_NODES,BRIDGE_NODES[1:]) if b!=41]
    beams(bridges[:3],.032,.037,750.,13.7e9)
    beams(bridges[3:],.032,.037,750.,13.7e9)
    omega, u = diagonalize(mass,stiffness)
    print("Plate Hz",np.round(omega[:10]/(2*PI),1),"count to 1/5/15 kHz",
          np.searchsorted(omega/(2*PI),[1000,5000,15000]),flush=True)
    return omega,u,mass


def width_slope(y):
    return -.84*1.48*np.maximum(0,y-.88)**.48


def curved_trace(a,b):
    # At z=0 the trace of cos(a*W*x/width(y)) couples to sin(k*x).
    # Integrate in x analytically, including the removable singularity
    # at k*width=a*W. The same integral drives both sides of the joint.
    y = midpoint(224,L)
    w = outline(y)
    def integral(z):
        return .5*z*np.sinc(.5*z/PI)**2
    z = kx[:,None,None]*w[:,None]
    p = a*W
    ix = .5*w[:,None]*(integral(z-p)+integral(z+p))
    py = np.cos(np.outer(L-y,b))
    trace = (np.sin(np.outer(ky,y))@(ix*py)).reshape(N,-1)*norm
    # Constant and linear rim coordinates in x, then in y.
    base = np.sinc(p/PI)
    linear = base-.5*np.sinc(.5*p/PI)**2
    t = w[:,None]*py
    v = t*base
    r = t*((2/W)*w[:,None]*linear-base)
    u = 2*y/L-1
    return (L/len(y))*np.vstack((trace,v.sum(axis=0),r.sum(axis=0),u@v,u@r))


def wedge():
    # Air pressure with inertive loading at two openings. Rigid hinge,
    # back wall and inclined lid have the natural Neumann condition.
    # Coordinates (x,y,z/h(x)). Full gradient in the transformed metric.
    ix,iy,iz = np.indices((14,19,6) if DETAILED else (12,16,4)).reshape(3,-1)
    # Robin basis: a pad of exterior air moves through each aperture.
    # Its effective length is an estimate, fixed over the low band.
    sideEnd,frontEnd = .245,.165
    def roots(index,length,depth):
        lo,hi = index*PI/length,(index+.5)*PI/length
        for _ in range(50):
            k = .5*(lo+hi)
            small = k*length+np.arctan(k*depth)<(index+.5)*PI
            lo,hi = np.where(small,k,lo),np.where(small,hi,k)
        return k
    a,b,c = roots(ix,W,sideEnd),roots(iy,L,frontEnd),iz*PI
    keep = a*a+b*b+(c/(LID+SLOPE*W*.55))**2 < (2*PI*AIR_LIMIT/C)**2
    a,b,c = a[keep],b[keep],c[keep]
    nx,ny,nz = (36,50,14) if DETAILED else (28,36,10)
    u,y,t = np.meshgrid(midpoint(nx,W),midpoint(ny,L),midpoint(nz,1.),indexing="ij")
    u,y,t = u.ravel(),y.ravel(),t.ravel()
    # Map u=x*W/width(y), t=z/h(x). Differentiate at fixed physical
    # coordinates. The volume Jacobian and the side area are distinct.
    scale = outline(y)/W if DETAILED else 1.
    x = u*scale
    h = LID + SLOPE*x
    v = np.sqrt((W*L/len(x))*h*scale)[:,None]
    X,Y,Z = np.outer(u,a),np.outer(L-y,b),np.outer(t,c)
    U = np.cos(X)*np.cos(Y)*v
    F = U*np.cos(Z)
    mass = F.T@F
    z = -c*np.sin(Z)*U/h[:,None]
    dx = -a*np.sin(X)*np.cos(Y)*np.cos(Z)*v - (SLOPE*t)[:,None]*z
    dy = b*np.cos(X)*np.sin(Y)*np.cos(Z)*v
    if DETAILED:
        dx += (1/scale[:,None]-1)*(-a*np.sin(X)*np.cos(Y)*np.cos(Z)*v)
        dy += (u*width_slope(y)/outline(y))[:,None]*(a*np.sin(X)*np.cos(Y)*np.cos(Z)*v)
    def mouth(side):
        length = L if side else W
        s,t = np.meshgrid(midpoint(104,length),midpoint(64,1.))
        u = np.full(s.size,W) if side else s.ravel()
        y = s.ravel() if side else np.zeros(s.size)
        x = outline(y) if side and DETAILED else u
        h = LID+SLOPE*x
        z = t.ravel()*h
        tr = np.cos(np.outer(u,a))*np.cos(np.outer(L-y,b))*np.cos(np.outer(t,c))
        da = (h*length/s.size)[:,None]
        if side and DETAILED:
            da *= np.hypot(1.,width_slope(y))[:,None]
        return np.array([x,y,z]),tr,da/(sideEnd if side else frontEnd)
    mouths = [mouth(True),mouth(False)]
    loads = sum(tr.T@(tr*area) for _,tr,area in mouths)
    omega,q = diagonalize(mass,C*C*(dx.T@dx+dy.T@dy+z.T@z+loads))
    # Surface trace at z=0. Integrate with the same spatial basis used
    # for the plate. The air pressure does equal and opposite work.
    if DETAILED:
        join = np.sqrt(AIR)*C*(curved_trace(a,b)@q)
    else:
        n,m = 104,144
        u,w = midpoint(n,W),midpoint(m,L)
        px,py = np.cos(np.outer(u,a)),np.cos(np.outer(L-w,b))
        ix = np.sin(np.outer(u,kx)).T@px
        iy = np.sin(np.outer(w,ky)).T@py
        trace = np.einsum("im,jm->ijm",ix,iy).reshape(N,-1)*norm
        r = np.einsum("ijb,ik,jk->bk",rim(*np.meshgrid(u,w,indexing="ij")),px,py,optimize=True)
        join = (np.sqrt(AIR)*C*W*L/(n*m))*(np.vstack((trace,r))@q)
    print("Air Hz",np.round(omega[:7]/(2*PI),1), "count",len(omega),flush=True)
    # Particle velocity normal to the two open ends. If acoustic
    # momentum b satisfies b'=-omega*q then u=C grad(psi)b/(omega sqrt(rho)).
    # The weak Robin boundary gives the integrated normal derivative.
    apertures = []
    for side,((loc,tr,area),depth) in enumerate(zip(mouths,[sideEnd,frontEnd])):
        normal = np.array([0.,-1.,0.]) if side else np.array([1.,0.,0.])
        if not side and DETAILED:
            slope = width_slope(loc[1])
            normal = np.column_stack((np.ones_like(slope),-slope,np.zeros_like(slope)))
            normal /= np.hypot(1.,slope)[:,None]
        apertures.append((loc,(-tr*area)@q*(C/(np.sqrt(AIR)*omega)),depth,normal))
    return omega,join,apertures

def radiation(omega,V):
    # Far-field power of each mass-normalised mode. Integrate the squared
    # spatial Fourier transform over the propagating wavenumber disk.
    # A baffled plane waves out on each side. Below the air cutoff we
    # already account for the open lid side in the losses of the wedge.
    # The spatial transform is analytic for the sine/rim embedding.
    def basis(k,n,length):
        shift = np.arange(1,n+1)*PI/length
        def integral(a):
            b = .5*length*a
            return length*np.exp(-1j*b)*np.sinc(b/PI)
        a = k[:,None]
        sine = (integral(a-shift)-integral(a+shift))/(2j)
        z = .5*length*k
        grad = np.zeros_like(z)
        ix = z!=0
        grad[ix] = (np.cos(z[ix])-np.sinc(z[ix]/PI))/z[ix]
        return sine,integral(k),1j*length*grad*np.exp(-1j*z)

    dk = .85
    loss = np.zeros_like(omega)
    # Subcell average of 1/cos(theta) at grazing angles, integrating
    # the radial weight exactly up to the sound cone.
    for j in range(0,len(omega),32):
        sl = slice(j,j+32)
        k = omega[sl]/C
        # Above coincidence the structural support is well inside the
        # acoustic cone. The high-k tail beyond the basis is negligible.
        lim = k.max()+dk
        cap = 139 if DETAILED else 112
        x = dk*np.arange(0,np.ceil(min(lim,cap)/dk))
        y = dk*np.arange(-np.ceil(min(lim,cap)/dk),np.ceil(min(lim,cap)/dk)+1)
        sx,x0,x1 = basis(x,NX,W)
        sy,y0,y1 = basis(y,NY,L)
        b = V[:N,sl].T.reshape(-1,NX,NY)
        f = norm*((sx@b)@sy.T)
        for i,(u,v) in enumerate(((x0,y0),(x1,y0),(x0,y1),(x1,y1))):
            f += V[N+i,sl,None,None]*np.outer(u,v)
        q = np.hypot(x[:,None],y)
        r0,r1 = np.maximum(0,q-.5*dk),q+.5*dk
        cutoff = k[:,None,None]
        def height(z):
            return np.sqrt(np.maximum(0,cutoff**2-z**2))
        weight = 2*cutoff*(height(r0)-height(r1))/(r1*r1-r0*r0)
        weight[:,1:] *= 2
        loss[sl] = AIR*C*(dk/(2*PI))**2*np.sum(weight*abs(f)**2,axis=(1,2))
    print("Baffled radiation rates per s, p10/50/90",np.round(np.percentile(loss,[10,50,90]),2))
    return loss


def opening_loss(omega,openings,momentum):
    # Radiate each coupled mode through both apertures coherently. For
    # unit peak mass-normalised velocity the stored energy is 1/2 J;
    # average acoustic power in watts then equals amplitude loss in 1/s.
    # Integrate the far-field Kirchhoff amplitude over a Fibonacci sphere.
    count = 768 if DETAILED else 384
    i = np.arange(count)+.5
    z = 1-2*i/count
    xy = np.sqrt(1-z*z)*np.exp(1j*PI*(3-np.sqrt(5))*i)
    rays = np.column_stack((xy.real,xy.imag,z))
    k = omega/C
    # Composite patches smaller than a quarter wavelength at crossover.
    g = 4 if DETAILED else 8
    def pool(a):
        return a.reshape(64//g,g,104//g,g,-1).mean(axis=(1,3)).reshape(64*104//(g*g),-1)
    cols = np.searchsorted(omega,2*PI*(800 if DETAILED else 640))
    amplitude = np.zeros((cols,count),complex)
    for loc,weight,depth,normal in openings:
        dots = pool(loc.T)@rays.T
        flux = (pool(weight)*(g*g))@momentum[:,:cols]
        if normal.ndim==2:
            # The normal rotates across the tail. Integrate the normal
            # flux, since the total scalar flux alone loses directivity.
            vector = [(pool(weight*coord[:,None])*(g*g))@momentum[:,:cols]
                      for coord in normal.T[:2]]
        for j in range(cols):
            phase = np.exp(1j*k[j]*dots)
            if normal.ndim==2:
                dipole = sum((v[:,j]@phase)*rays[:,d] for d,v in enumerate(vector))
                amplitude[j] += flux[:,j]@phase + 1j*k[j]*depth*dipole
            else:
                amplitude[j] += (flux[:,j]@phase)*(1+1j*k[j]*depth*(rays@normal))
    loss = np.zeros(len(k))
    loss[:cols] = AIR*C/(8*PI)*k[:cols]**2*np.mean(abs(amplitude)**2,axis=1)
    return loss


def couple():
    wp,u,mass = plate()
    wa,j,openings = wedge()
    n = np.searchsorted(wp, 2*PI*18500)
    wp,u = wp[:n], u[:,:n]
    # Energy variables: velocity of plate, acoustic momentum on the
    # right; strain of plate, pressure on the left. D has units 1/s.
    # qdot=D v, vdot=-D^T q. An SVD yields coupled modes of both fields.
    g = j.T@u
    d = np.block([[np.diag(wp),np.zeros((n,len(wa)))],[g,np.diag(wa)]])
    z,vec = np.linalg.eigh(d.T@d)
    omega = np.sqrt(z)
    keep = np.searchsorted(omega, 2*PI*15500)
    omega,vec = omega[:keep],vec[:,:keep]
    left = d@vec/omega
    V = u@vec[:n]
    aperture = (openings,vec[n:])
    air = .5*((left[n:]**2).sum(axis=0)+(vec[n:]**2).sum(axis=0))
    # Modal structural loss and radiation through the pressure-release
    # openings. The material and radiation loss terms are diagonalized.
    eta = .011+.006/(1+(omega/(2*PI*380))**2)
    diffuse = (C/(2*W)+C/(2*L))*air
    resolved = opening_loss(omega,openings,vec[n:])
    t = np.clip((omega/(2*PI)*(1120/AIR_LIMIT)-360)/270,0,1)
    escape = resolved+(diffuse-resolved)*(t*t*(3-2*t))
    print("Resolved aperture losses",np.round(escape[:22],1),flush=True)
    # The finite lid and curved rim are not a complete Kirchhoff
    # surface. Blend resolved and diffuse power estimates in the low band.
    loss = .5*omega*eta*(1-air) + .55*escape + .45*diffuse
    loss += radiation(omega,V)*(1-.5/(1+(omega/(2*PI*650))**4))
    assert np.max(abs(vec.T@vec-np.eye(keep))) < 1.e-7
    assert np.max(abs(left.T@left-np.eye(keep))) < 1.e-6
    print("Coupled Hz",np.round(omega[:10]/(2*PI),1),"count",keep,flush=True)
    # A separate contact at every key, including the low extension.
    loc = np.array([position(k) for k in range(17,109)])
    patch = shape(loc[:,0],loc[:,1])
    patch[:,:N] *= np.exp(-.5*((.010*A)**2+(.009*B)**2))
    # Three broad bearing / action seats on the front rail. Unlike
    # bridge pins, the rail transmits load over a wider patch of wood.
    seats = shape(np.array([.205,.765,1.325]), np.full(3,.085))
    seats[:,:N] *= np.exp(-.5*((.054*A)**2+(.032*B)**2))
    phi = np.vstack((patch,seats))@V
    # Mobility at the bridge, m/s per N.
    for f in [110,220,440,880,1760,3520,7040]:
        w = 2*PI*f
        s = 1j*w+loss
        y = phi[:92]**2@(s/(s*s+omega**2))
        print("f",f,"Re(Y) mm/N/s p10/50/90",np.round(np.percentile(1000*y.real,[10,50,90]),3))
    # Participation of the pressure field is retained for diagnostics.
    return omega,loss,phi,V,aperture,air

def field(point, omega,loss,phi,V,aperture,lower_offset=None):
    # Retarded Rayleigh integral. Factor the 2-D spatial quadrature into
    # a travel time histogram and sine transforms. No sample recording.
    x,y = (midpoint(448,W),midpoint(624,L)) if DETAILED else (midpoint(320,W),midpoint(448,L))
    mx,my,mz = point
    shift = 2*(LID + SLOPE*mx - mz)/(1+SLOPE**2)
    receivers = [(mx,my,mz,1.),(mx-shift*SLOPE,my,mz+shift,.63),
                 (mx,my,-1.47-mz,-.67)]
    if lower_offset is not None:
        # Underside pressure has opposite polarity to the upper face.
        # Reverse this channel at the microphone before mixing. Retain
        # the specular floor image and the exact acoustic flight times.
        assert -.735 < mz < 0
        receivers = [(mx,my,mz,1.),(mx,my,-1.47-mz,.67)]
    hx = np.zeros((TAIL,NX,len(y)))
    hr = np.zeros((TAIL,body))
    sx = np.sin(np.outer(x,kx))
    sy = np.sin(np.outer(y,ky))
    area = W*L/(len(x)*len(y))
    # Use the resolved air field at long wavelengths, geometrical
    # propagation above the useful resolution of the air basis.
    transition = np.clip((omega/(2*PI)*(1120/AIR_LIMIT)-195)/370,0.,1.)
    blend = transition**2*(3-2*transition)
    # Match the power of the two propagation estimates where their
    # phases decorrelate as the air basis loses spatial resolution.
    ray = np.sin(.5*PI*blend)
    if lower_offset is not None:
        # The lower diaphragm faces the underside directly.
        h = np.zeros((TAIL,len(omega)),complex)
    else:
        openings, projection = aperture
        flux = np.zeros((TAIL,projection.shape[0]))
        # Kirchhoff surface terms for the two open faces. For an outward
        # normal n the compact aperture load is p=rho*d*du_n/dt. Include
        # pressure as well as velocity: the normal derivative of the
        # retarded Green function contributes cos(theta)*(1/r + d/dt/c).
        dipole = np.zeros_like(flux)
        for loc,weight,depth,normal in openings:
            delta = np.array(point)[:,None]-loc
            r = np.linalg.norm(delta,axis=0)
            arm = depth*(normal@delta if normal.ndim==1 else np.einsum('ij,ji->i',normal,delta))/r
            t = r*(SR/C)
            i = t.astype(int)
            assert i.max()+2 < TAIL
            for k,sub in enumerate((1+i-t,t-i)):
                gain = AIR/(4*PI)*sub/r
                np.add.at(flux,i+k,weight*(gain*(1+arm/r))[:,None])
                np.add.at(dipole,i+k,weight*(gain*arm/C)[:,None])
        # In the conservative eigenbasis acceleration is -omega*strain.
        # An imaginary trace weight gives exactly that quadrature, without
        # taking a noisy numerical second derivative of the flight kernel.
        h = (flux@projection+1j*omega*(dipole@projection))*np.cos(.5*PI*blend)
    for rx,ry,rz,gain in receivers:
        if gain<0:
            h += (np.column_stack(((norm*(hx@sy)).reshape(TAIL,N),hr))@V)*ray
            hx.fill(0)
            hr.fill(0)
        for i,b in enumerate(y):
            n = np.searchsorted(x,outline(b))
            r = np.sqrt((x[:n]-rx)**2+(b-ry)**2+rz*rz)
            tau = (r if lower_offset is None else r+lower_offset)*(SR/C)
            j = tau.astype(int)
            assert j.max()+2 < TAIL
            w = gain*(AIR/(2*PI))*area/r
            if gain==.63:
                # The specular point must lie on the finite lid.
                f = (LID+SLOPE*x[:n])/(rz-SLOPE*(rx-x[:n]))
                xx,yy = x[:n]+f*(rx-x[:n]),b+f*(ry-b)
                border = np.minimum(np.minimum(xx,outline(yy)-xx),np.minimum(yy,L-yy))
                w *= np.clip(border/.052,0,1)
            basis = rim(x[:n],np.full(n,b))
            for k,sub in enumerate((1+j-tau,tau-j)):
                f = (w*sub)[:,None]
                np.add.at(hx[:,:,i],j+k,sx[:n]*f)
                np.add.at(hr,j+k,basis*f)
    h += np.column_stack(((norm*(hx@sy)).reshape(TAIL,N),hr))@V
    # Propagate each mode from its own arrival time to a common delay.
    # After this horizon the rest is exact in terms of the CURRENT
    # coupled state at that delay. Only the flight interval is a FIR.
    rot = np.exp((-loss+1j*omega)/SR)
    trace = np.zeros(len(omega),complex)
    prefix = np.empty((TAIL,len(omega)))
    for i in range(TAIL):
        trace += h[i]
        prefix[i] = trace.real
        trace *= rot
    flight = prefix@phi.T
    assert np.isfinite(flight).all()
    return flight,trace.real,-trace.imag


def room_field(data,near,far):
    # Low-frequency reflected field of a rectangular studio. Coordinates
    # are in metres relative to the soundboard, above a 735 mm floor gap.
    # The upper aperture volume flow and the lower plate have opposite signs.
    omega,loss,phi,V,(openings,projection),air = data
    size = np.array([7.85,4.71,3.89])
    origin = np.array([2.65,1.49,.735])
    index = np.indices(tuple(1+(2*ROOM_LIMIT*size/C).astype(int))).reshape(3,-1).T
    k = index*PI/size
    freq = C*np.linalg.norm(k,axis=1)/(2*PI)
    use = (freq>0)&(freq<ROOM_LIMIT)
    freq,k = freq[use],k[use]
    # Smooth handover to the statistical room network.
    taper = np.clip((ROOM_LIMIT-freq)/(ROOM_LIMIT-110),0.,1.)
    norm2 = 2.**(index[use]!=0).sum(axis=1)/np.prod(size)
    gain = AIR*C*C*norm2*(taper*taper*(3-2*taper))
    def field_at(pos):
        p = pos+origin
        return np.cos(np.outer(k[:,0],p[:,0]))*np.cos(np.outer(k[:,1],p[:,1]))*np.cos(np.outer(k[:,2],p[:,2]))
    flux = sum(field_at(loc.T)@weight for loc,weight,_,_ in openings)@projection
    u,v = np.meshgrid(midpoint(116 if DETAILED else 94,W),midpoint(160 if DETAILED else 128,L))
    keep = u<outline(v)
    x,y = u[keep],v[keep]
    bottom = field_at(np.column_stack((x,y,np.zeros_like(x))))@shape(x,y)
    flux -= (W*L/u.size)*(bottom@V)
    # Room pressure satisfies p'' + 2a p' + w^2 p = rho c^2 dQ/dt.
    # Exclude direct arrivals. A gradual onset keeps the reflected kernel
    # continuous and avoids duplicating the direct wave at t=0.
    delay = .009
    a = np.log(1000)/1.42
    b = np.sqrt((2*PI*freq)**2-a*a)
    r = -a+1j*b
    c = gain*(1+1j*a/b)*np.exp(r*delay)
    # Partial fractions of the convolution with the instrument velocity.
    # For each room pole there is also a residue on every instrument pole.
    z = -loss+1j*omega
    direct = np.zeros_like(flux,dtype=complex)
    residues = []
    for pole,coeff in [(r,c),(r-155,-c)]:
        u = 1/(z[None,:]-pole[:,None])
        v = 1/(z[None,:]-pole.conj()[:,None])
        direct += .5*flux*(coeff[:,None]*u+coeff.conj()[:,None]*v)
        residues.append((-.5*flux*coeff[:,None]*(u+v.conj()))@phi.T)
    sources = np.vstack(residues)
    receivers = field_at(np.vstack((near,far))).T
    weights = np.tile(receivers,(1,2))
    state = receivers@direct
    assert np.max(abs(state.real@phi.T + weights@sources.real))<1.e-6
    return delay,np.r_[r,r-155],sources,weights,state


def emit(data,filename):
    w,loss,phi,V,aperture,air = data
    # These are recording settings, not measured locations.
    # One direct pair per position. Keep the receiver spacing short
    # compared to the distance to the plate, especially in the far field.
    def receiver(point):
        return field(point,w,loss,phi,V,aperture)

    near = np.array([[2.108,.229,1.227], [2.166,.535,1.122]])
    far = np.array([[2.650,.242,1.303], [2.685,.423,1.307]])
    left,right = map(receiver,near)
    distantL,distantR = map(receiver,far)
    # Align the lower spot to the average flight time of the main
    # pair at the bridge pin of A1. Use one delay for both channels.
    # This is microphone placement and alignment, not extra radiation.
    spot = np.array([.603,1.22,-.595])
    anchor = np.r_[position(33),0.]
    offset = np.linalg.norm(near-anchor,axis=1).mean()-np.linalg.norm(spot-anchor)
    print("Lower spot alignment ms",round(1000*offset/C,4),flush=True)
    below = field(spot,w,loss,phi,V,aperture,lower_offset=offset)
    wallA = receiver((.658,-.928,.983))
    wallB = receiver((2.015,1.280,.985))
    print("Pressure modes with > 50% air participation",int((air>.50).sum()))
    with open(filename,"w",encoding="ascii",newline="\n") as f:
        def array(name,data):
            a = np.asarray(data)
            sz = "".join("["+str(n)+"]" for n in a.shape)
            f.write("inline constexpr float "+name+sz+" = {\n")
            for row in a.reshape(-1,a.shape[-1]):
                for i in range(0,len(row),8):
                    f.write("    "+",".join("%.8ef"%v for v in row[i:i+8])+",\n")
            f.write("};\n")
        f.write("// Generated by model/solve.py from geometry and material constants.\n")
        f.write("namespace grand::detail::model {\n")
        f.write("inline constexpr int count=%d, ports=%d, rate=%d, delay=%d;\n"%
                (len(w),len(phi),SR,TAIL))
        f.write("inline constexpr double span=%.9f, farSpan=%.9f;\n"%
                (np.linalg.norm(near[0]-near[1]),np.linalg.norm(far[0]-far[1])))
        lag,poles,src,weights,pickup = room_field(data,near,far)
        f.write("inline constexpr double roomLag=%.9f;\n"%lag)
        array("roomDecay",poles.real)
        array("roomOmega",poles.imag)
        array("roomReal",src.real)
        array("roomImag",src.imag)
        array("roomPickup",weights)
        array("roomV",pickup.real)
        array("roomX",-pickup.imag)
        array("anchors",np.arange(17,109))
        array("scale",SCALE[:,:4])
        array("omega",w)
        array("loss",loss)
        array("port",phi)
        array("airFraction",air)
        for label,(head,v,x) in (("left",left),("right",right),
                                 ("farLeft",distantL),("farRight",distantR),
                                 ("front",wallA),("side",wallB),("below",below)):
            array(label+"Head",head.T)
            array(label+"Velocity",v)
            array(label+"Strain",x)
        f.write("} // namespace grand::detail::model\n")


if __name__ == "__main__":
    args.output_dir.mkdir(parents=True, exist_ok=True)
    output = args.output_dir / ("instrument_hd.inc" if DETAILED else "instrument.inc")
    temporary = output.with_suffix(".inc.part")
    emit(couple(), temporary)
    temporary.replace(output)
