"""Evaluate bridge discretisation on the coupled model, before attaching strings.

Run after building grand_model. An optional argument selects a generated table.
"""
from pathlib import Path
import sys
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
PINS = np.array([21,29,35,40,41,44,48,52,57,62,68,74,81,89,98,108])


def parameters():
    table = Path(sys.argv[1]) if len(sys.argv)>1 else ROOT / "build/generated/instrument.inc"
    source = table.read_text(encoding="utf-8-sig")

    def values(name):
        start = source.index("float "+name+"[")
        data = source[source.index("{", start)+1:source.index("};", start)]
        return np.fromstring(data.replace("f", "").strip().rstrip(","), sep=",")

    w = values("omega")
    loss = values("loss")
    anchors = values("anchors")
    phi = values("port").reshape(-1, len(w))
    if not np.array_equal(anchors,np.arange(17,109)) or len(phi)!=len(anchors)+3:
        raise ValueError("unexpected bridge layout")
    if len(loss)!=len(w) or not np.all((w>0)&(loss>0)):
        raise ValueError("non-passive pole")
    return w,loss,phi[:len(anchors)]


def main():
    w,loss,full = parameters()
    compact = np.stack([np.interp(np.arange(17,109),PINS,col[PINS-17])
                         for col in full.T],axis=1)
    assert np.array_equal(compact[PINS-17],full[PINS-17])
    print("Modal shape residual relative to full, L2 over 92 positions and modes")
    for lo,hi in [(0,450),(450,2000),(2000,4000),(4000,15500)]:
        use = (w>=2*np.pi*lo)&(w<2*np.pi*hi)
        residual = np.linalg.norm((compact-full)[:,use])/np.linalg.norm(full[:,use])
        print(lo,hi,round(residual,5))
    # A modal impulse of unit magnitude contributes exp(-a*t)*cos(w*t).
    # Velocity / harmonic force at the same bridge position has no
    # microphone, room, hammer or post-processing transfer in this test.
    print("Hz | compact real mobility p10 p50 p90 | full p10 p50 p90, mm/(N s)")
    for f in [110,220,440,880,1760,3520,7040]:
        s = 2j*np.pi*f+loss
        modal = s/(s*s+w*w)
        values = []
        for matrix in (compact,full):
            y = matrix**2@modal
            if np.min(y.real)<=0:
                raise ValueError("negative input power")
            values.extend(np.percentile(1000*y.real,[10,50,90]))
        print(f,*np.round(values,4))


if __name__=="__main__":
    main()
