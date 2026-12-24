#!/usr/bin/env python3
"""Test the elliptic-law edge prediction on synthetic matrices matched to snapshots.

For each snapshot, the real matrix A is compared with synthetic matrices
built from its own statistics (8 draws each):
  shuf-pairs  : the (A_ij, A_ji) pairs kept together, placed at random positions
                (keeps density, sigma^2, eta, entry distribution; destroys hubs
                and cycle/clone structure)
  shuf-values : same occupied positions (keeps hubs), pair values permuted
  gauss-dense : dense Gaussian matrix with the same sigma^2 and eta (control)
Reports the real spectral edge, the prediction sigma*sqrt(n)*(1+eta), the
product n sigma^2 (1+eta)^2, and their ratio.

Usage: synth.py snapshots/t1000000.npz ...
"""
import numpy as np, sys
from snapshot import load
rng=np.random.default_rng(3)
def st(B):
    n=len(B); s2=(B**2).sum()/(n*(n-1)); eta=(B*B.T).sum()/(B**2).sum()
    ev=np.linalg.eigvals(B)
    return n,s2,eta,ev.real.max(),np.sqrt(s2*n)*(1+eta),n*s2*(1+eta)**2
def pairs(A):
    iu=np.triu_indices(len(A),1)
    u,l=A[iu],A.T[iu]
    return iu,u,l
def shuffle_pairs(A):             # same (A_ij,A_ji) pairs, random positions
    n=len(A); iu,u,l=pairs(A); nz=(u!=0)|(l!=0)
    pu,pl=u[nz],l[nz]
    pos=rng.choice(len(u),nz.sum(),replace=False)
    sw=rng.random(nz.sum())<0.5
    B=np.zeros((n,n)); r,c=iu[0][pos],iu[1][pos]
    B[r,c]=np.where(sw,pu,pl); B[c,r]=np.where(sw,pl,pu); return B
def shuffle_values(A):            # same pattern (incl. hubs); pair values permuted over occupied pairs
    n=len(A); iu,u,l=pairs(A); nz=np.nonzero((u!=0)|(l!=0))[0]
    perm=rng.permutation(len(nz)); sw=rng.random(len(nz))<0.5
    B=np.zeros((n,n)); r,c=iu[0][nz],iu[1][nz]
    pu,pl=u[nz][perm],l[nz][perm]
    B[r,c]=np.where(sw,pu,pl); B[c,r]=np.where(sw,pl,pu); return B
def iid_gauss(A):                 # dense-equivalent: same sigma2, eta via correlated gaussians
    n=len(A); s2=(A**2).sum()/(n*(n-1)); eta=(A*A.T).sum()/(A**2).sum()
    Z=rng.standard_normal((n,n)); W=rng.standard_normal((n,n))
    B=np.sqrt(s2)*(np.sqrt((1+eta)/2)*(Z+Z.T)/np.sqrt(2) + np.sqrt((1-eta)/2)*(W-W.T)/np.sqrt(2))
    np.fill_diagonal(B,0); return B
print('%-8s %-12s %5s %7s %6s | %7s %7s %7s | %6s'%('t','model','n','dens','eta','edge','pred','prod','ratio'))
for f in sys.argv[1:]:
    A=load(f)['A']; A=A-np.diag(np.diag(A)); n=len(A)
    dens=(A!=0).sum()/n/(n-1)
    r=st(A); print('%-8s %-12s %5d %7.3f %6.3f | %7.3f %7.3f %7.2f | %6.2f'%(f.split('/t')[-1][:-4],'real',n,dens,r[2],r[3],r[4],r[5],r[3]/r[4]))
    for name,fn in [('shuf-pairs',shuffle_pairs),('shuf-values',shuffle_values),('gauss-dense',iid_gauss)]:
        R=np.array([st(fn(A)) for _ in range(8)])
        print('%-8s %-12s %5d %7s %6.3f | %7.3f %7.3f %7.2f | %6.2f  (sd ratio %.2f)'%('',name,n,'',R[:,2].mean(),R[:,3].mean(),R[:,4].mean(),R[:,5].mean(),(R[:,3]/R[:,4]).mean(),(R[:,3]/R[:,4]).std()))
