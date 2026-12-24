#!/usr/bin/env python3
"""Coarse-grain near-clone families to single types and test the elliptic-law edge.

Families are the connected components of links with A_ij and A_ji both < -thresh
(as in phylo_families.py, but needing no speciation log). Two family-level
matrices are built from the normalised matrix A:

  rep   : one representative species per family (random draw, averaged over
          --draws draws; also the most abundant member, 'top')
  block : the mean of A over each pair of families (diagonal set to zero)

For each, report n_f, sigma^2, eta, the real-axis spectral edge, the elliptic-law
prediction sigma*sqrt(n_f)*(1+eta), and the critical product n_f sigma^2 (1+eta)^2
(equal to 1 when the edge of the elliptic law sits at 1; the edge ratio
edge/pred is then also 1 if the law holds).

Usage: coarse_grain.py [--thresh 0.9] [--draws 20] [-o out.csv] snapshots/*.npz
"""
import argparse, csv
import numpy as np
from snapshot import load
from phylo_families import components

def stats(B):
    n = len(B)
    if n < 3: return None
    off = B - np.diag(np.diag(B))
    s2 = (off**2).sum() / (n * (n - 1))
    eta = (off * off.T).sum() / (off**2).sum()
    ev = np.linalg.eigvals(off)
    edge = ev.real.max()
    ellipse = np.sqrt(s2 * n) * (1 + eta)
    return dict(n=n, s2=s2, eta=eta, edge=edge, pred=ellipse,
                prod=n * s2 * (1 + eta)**2, ratio=edge / ellipse,
                maxre=ev.real.max(), minre=ev.real.min())

def analyse(filename, thresh, draws, rng):
    s = load(filename); A = s['A']; n = len(A)
    lab = components((A < -thresh) & (A.T < -thresh))
    nf = lab.max() + 1
    out = dict(tstep=int(s['tstep']), n=n, nf=nf)
    full = stats(A)
    out.update({'full_' + k: v for k, v in full.items() if k in ('s2', 'eta', 'edge', 'prod')})
    members = [np.nonzero(lab == f)[0] for f in range(nf)]
    # random representatives
    res = []
    for _ in range(draws):
        idx = [rng.choice(m) for m in members]
        r = stats(A[np.ix_(idx, idx)])
        if r: res.append(r)
    for k in ('s2', 'eta', 'edge', 'pred', 'prod', 'ratio'):
        out['rep_' + k] = np.mean([r[k] for r in res]) if res else np.nan
    out['rep_prod_sd'] = np.std([r['prod'] for r in res]) if res else np.nan
    # most abundant member
    dens = np.asarray(s['density'], float)
    idx = [m[np.argmax(dens[m])] for m in members]
    r = stats(A[np.ix_(idx, idx)])
    if r:
        for k in ('s2', 'eta', 'edge', 'pred', 'prod', 'ratio'):
            out['top_' + k] = r[k]
    # block means
    P = np.zeros((nf, n)); P[lab, np.arange(n)] = 1
    cnt = P.sum(1)
    Bm = (P @ A @ P.T) / np.outer(cnt, cnt)
    # within-family means contribute to the diagonal only; drop them
    r = stats(Bm)
    if r:
        for k in ('s2', 'eta', 'edge', 'pred', 'prod', 'ratio'):
            out['blk_' + k] = r[k]
    return out

def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('files', nargs='+')
    p.add_argument('--thresh', type=float, default=0.9)
    p.add_argument('--draws', type=int, default=20)
    p.add_argument('--seed', type=int, default=1)
    p.add_argument('-o', '--output')
    a = p.parse_args()
    rng = np.random.default_rng(a.seed)
    rows = [analyse(f, a.thresh, a.draws, rng) for f in sorted(a.files)]
    keys = list(dict.fromkeys(k for r in rows for k in r))
    print('%9s %4s %4s | %7s %7s %7s | %7s %7s %7s | %7s %7s' %
          ('tstep', 'n', 'nf', 'prodFul', 'prodRep', 'prodTop', 'edgeRep', 'predRep',
           'ratioRp', 'etaRep', 'prodBlk'))
    for r in rows:
        g = lambda k: r.get(k, np.nan)
        print('%9d %4d %4d | %7.2f %7.2f %7.2f | %7.3f %7.3f %7.3f | %7.3f %7.2f' %
              (r['tstep'], r['n'], r['nf'], g('full_prod'), g('rep_prod'), g('top_prod'),
               g('rep_edge'), g('rep_pred'), g('rep_ratio'), g('rep_eta'), g('blk_prod')))
    if a.output:
        with open(a.output, 'w', newline='') as f:
            w = csv.DictWriter(f, keys); w.writeheader(); w.writerows(rows)

if __name__ == '__main__':
    main()
