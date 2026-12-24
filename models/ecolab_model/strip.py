#!/usr/bin/env python3
"""Remove the near-clone entries of A and test the remainder.

For each cut c in (0.9, 0.7, 0.5, 0.3, 0.2), every off-diagonal entry of A
below -c is set to zero. For the remainder, report sigma^2, eta, the real
spectral edge, the elliptic-law prediction sigma*sqrt(n)*(1+eta), the product
n sigma^2 (1+eta)^2, the number of eigenvalues with Re > 0.9, the most
negative Re, and (last column) the edge/prediction ratio of a pair-shuffled
copy of the remainder (3 draws).

Usage: strip.py snapshots/t2000000.npz ...
"""
import numpy as np, sys
from snapshot import load
rng=np.random.default_rng(5)
def st(B):
    n=len(B); s2=(B**2).sum()/(n*(n-1)); eta=(B*B.T).sum()/max((B**2).sum(),1e-300)
    ev=np.linalg.eigvals(B); pred=np.sqrt(s2*n)*(1+eta)
    return s2,eta,ev.real.max(),pred,n*s2*(1+eta)**2,(ev.real>0.9).sum(),ev.real.min()
def shuf(A):
    n=len(A); iu=np.triu_indices(n,1); u,l=A[iu],A.T[iu]; nz=np.nonzero((u!=0)|(l!=0))[0]
    pos=rng.choice(len(u),len(nz),replace=False); sw=rng.random(len(nz))<0.5
    B=np.zeros((n,n)); r,c=iu[0][pos],iu[1][pos]; pu,pl=u[nz],l[nz]
    B[r,c]=np.where(sw,pu,pl); B[c,r]=np.where(sw,pl,pu); return B
print('%-8s %-8s %6s %6s %7s | %6s %6s %6s %6s | %5s %6s | %s'%('t','cut','dens','sig2','eta','edge','pred','prod','ratio','#>.9','minRe','shuf edge/pred'))
for f in sys.argv[1:]:
    A=load(f)['A']; A=A-np.diag(np.diag(A)); n=len(A); tt=f.split('/t')[-1][:-4]
    for cut in [None,0.9,0.7,0.5,0.3,0.2]:
        B=A.copy()
        if cut: B[B<-cut]=0
        s2,eta,edge,pred,prod,n9,mn=st(B)
        sh=np.mean([(lambda r: r[2]/r[3])(st(shuf(B))) for _ in range(3)]) if cut else np.nan
        print('%-8s %-8s %6.3f %6.4f %7.3f | %6.3f %6.3f %6.2f %6.2f | %5d %6.2f | %.2f'%(tt,'none' if not cut else '<-%.1f'%cut,(B!=0).sum()/n/(n-1),s2,eta,edge,pred,prod,edge/pred,n9,mn,sh))
