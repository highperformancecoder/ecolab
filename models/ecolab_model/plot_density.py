#!/usr/bin/env python3
"""Plot the density of Re(lambda) for the spectrum of A in ecolab snapshots.

Left:   density of Re(lambda) (eigenvalues per species per unit Re lambda), pooled
        over the snapshots, for the full spectrum and for the bulk (top k
        singular components removed), with the Re=1 stability edge marked.
Right:  the same near the edge as a function of the distance d=1-Re(lambda),
        on log-log axes, to show how eigenvalues accumulate against the wall.
        Eigenvalues beyond the wall (d<0) are counted in 'beyond'.

Usage: plot_density.py [-o density.png] snapshot1.npz snapshot2.npz ...
Requires matplotlib.
"""
import argparse
import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from snapshot import load
from plot_spectrum import spectrum

def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('files', nargs='+')
    p.add_argument('-o', '--output', default='density.png')
    p.add_argument('--bins', type=int, default=60)
    args = p.parse_args()

    full, bulk, nsp = [], [], []
    for f in args.files:
        s = spectrum(load(f)['A'])
        full.append(s['lam'].real); bulk.append(s['lam_b'].real); nsp.append(s['n'])
    N = sum(nsp)                               # pooled species count, for normalisation
    full, bulk = np.concatenate(full), np.concatenate(bulk)

    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(11, 4))
    edges = np.linspace(min(full.min(), -8), 1.6, args.bins + 1)
    w = np.diff(edges)
    for lam, lab, col in ((full, 'A', 'tab:blue'), (bulk, 'bulk', 'tab:orange')):
        h, _ = np.histogram(lam, bins=edges)
        ax1.step(edges[:-1], h / (N * w), where='post', label=lab, color=col)
    ax1.axvline(1, color='tab:red', lw=0.8)
    ax1.set_yscale('log'); ax1.set_xlabel('Re $\\lambda$')
    ax1.set_ylabel('eigenvalues per species per unit Re $\\lambda$')
    ax1.legend(); ax1.set_title('density of Re $\\lambda$ (%d snapshots)' % len(nsp))

    for lam, lab, col in ((full, 'A', 'tab:blue'), (bulk, 'bulk', 'tab:orange')):
        d = 1 - lam
        pos = d[d > 0]
        e = np.logspace(-4, 1, 26)
        h, _ = np.histogram(pos, bins=e)
        ax2.loglog(np.sqrt(e[1:] * e[:-1]), h / (N * np.diff(e)), 'o-', ms=3,
                   label='%s (beyond wall: %d)' % (lab, int((d <= 0).sum())), color=col)
    ax2.set_xlabel('distance from edge $1-\\mathrm{Re}\\,\\lambda$')
    ax2.set_ylabel('density'); ax2.legend(fontsize=8)
    ax2.set_title('accumulation at the edge')
    fig.tight_layout(); fig.savefig(args.output, dpi=130)
    print('wrote', args.output)

if __name__ == '__main__':
    main()
