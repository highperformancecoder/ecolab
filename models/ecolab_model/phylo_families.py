#!/usr/bin/env python3
"""Compare phylogenetic families with the near-clone clusters of the interaction matrix.

Needs snapshots written by snapshot.dump() from a model that records the
speciation log (lineage_* arrays).

Phylogeny: each species' parent and the mutation size gdist of its speciation
event give a tree. The patristic distance between two species is the sum of
gdist along the path through their most recent common ancestor. Phylogenetic
families at threshold D are the connected components of the graph joining
extant species at patristic distance <= D (single linkage).

Matrix clusters: connected components of the graph joining i and j when both
A_ij < -thresh and A_ji < -thresh (near-clones: A_ij = -1 is an exact clone).

For each D the script reports the number of phylogenetic families and the
adjusted Rand index against the matrix clusters; and the D that maximises it.

Usage: phylo_families.py [--thresh 0.9] snapshot1.npz ...
"""
import argparse
import numpy as np
from snapshot import load

def components(adj):
    n = len(adj)
    lab = -np.ones(n, int); c = 0
    for i in range(n):
        if lab[i] >= 0: continue
        stack = [i]; lab[i] = c
        while stack:
            u = stack.pop()
            for v in np.nonzero(adj[u])[0]:
                if lab[v] < 0: lab[v] = c; stack.append(v)
        c += 1
    return lab

def adjusted_rand(a, b):
    n = len(a)
    ua, ia = np.unique(a, return_inverse=True)
    ub, ib = np.unique(b, return_inverse=True)
    cont = np.zeros((len(ua), len(ub)))
    np.add.at(cont, (ia, ib), 1)
    c2 = lambda x: x * (x - 1) / 2
    sij = c2(cont).sum(); sa = c2(cont.sum(1)).sum(); sb = c2(cont.sum(0)).sum()
    expected = sa * sb / c2(n); mx = (sa + sb) / 2
    return 1.0 if mx == expected else (sij - expected) / (mx - expected)

def patristic(ids, child, parent, dist):
    """Matrix of patristic distances between the species `ids`."""
    par = dict(zip(child.tolist(), parent.tolist()))
    blen = dict(zip(child.tolist(), dist.tolist()))
    chains = []
    for i in ids:
        chain = [(i, 0.0)]; x, d = i, 0.0         # (ancestor, distance from i)
        while x in par:
            d += blen[x]; x = par[x]; chain.append((x, d))
        chains.append(dict(chain))
    n = len(ids)
    D = np.full((n, n), np.inf)                    # inf: different root trees
    for a in range(n):
        D[a, a] = 0
        for b in range(a + 1, n):
            common = chains[a].keys() & chains[b].keys()
            if common:
                D[a, b] = D[b, a] = min(chains[a][x] + chains[b][x] for x in common)
    return D

def analyse(filename, thresh):
    s = load(filename)
    if 'lineage_child' not in s:
        raise SystemExit('%s has no speciation log' % filename)
    A = s['A']; ids = s['species'].tolist()
    mat = components((A < -thresh) & (A.T < -thresh))
    D = patristic(ids, s['lineage_child'], s['lineage_parent'], s['lineage_dist'])
    finite = D[np.isfinite(D) & (D > 0)]
    scan = np.logspace(np.log10(finite.min()), np.log10(finite.max()), 40) if finite.size else []
    best = (-2, None, None)
    rows = []
    for d in scan:
        lab = components(D <= d)
        ari = adjusted_rand(lab, mat)
        rows.append((d, lab.max() + 1, ari))
        if ari > best[0]: best = (ari, d, lab.max() + 1)
    return int(s['tstep']), len(ids), mat.max() + 1, rows, best

def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('files', nargs='+')
    p.add_argument('--thresh', type=float, default=0.9)
    p.add_argument('-v', '--verbose', action='store_true', help='print the full scan over D')
    args = p.parse_args()
    print('%10s %6s %10s | %10s %12s %8s' %
          ('tstep', 'n', 'matr.clus', 'best D', 'phylo.fam', 'ARI'))
    for f in sorted(args.files):
        t, n, nm, rows, (ari, d, nf) = analyse(f, args.thresh)
        print('%10d %6d %10d | %10.3g %12s %8.3f' % (t, n, nm, d or 0, nf, ari))
        if args.verbose:
            for dd, k, a in rows:
                print('      D=%-10.3g families=%-5d ARI=%.3f' % (dd, k, a))

if __name__ == '__main__':
    main()
