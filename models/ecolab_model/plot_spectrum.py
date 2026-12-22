#!/usr/bin/env python3
"""Plot the spectrum of the normalised interaction matrix A in the complex plane
for panmictic ecolab snapshots written by snapshot.dump().

Each panel shows the eigenvalues of A (dots), the vertical line Re(z)=1 (the
stability edge), the ellipse predicted by Girko's law from sigma^2 and eta
(dashed), and, in red, the eigenvalues removed with the top k=round(neff)
singular components (the 'bulk' of analyse_snapshots.py is what remains).

Usage: plot_spectrum.py [-o spectra.png] [--cols 4] snapshot1.npz snapshot2.npz ...
Requires matplotlib.
"""
import argparse
import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from snapshot import load

def spectrum(A):
    n = A.shape[0]
    off = A * A
    sigma2 = off.sum() / (n * (n - 1))
    eta = (A * A.T).sum() / off.sum()
    sv2 = np.linalg.svd(A, compute_uv=False) ** 2
    neff = sv2.sum() ** 2 / (sv2 ** 2).sum()
    k = max(1, int(round(neff)))
    U, S, Vt = np.linalg.svd(A)
    Ab = A - (U[:, :k] * S[:k]) @ Vt[:k]
    return dict(n=n, sigma2=sigma2, eta=eta, neff=neff, k=k,
                lam=np.linalg.eigvals(A), lam_b=np.linalg.eigvals(Ab))

def draw(ax, s, tstep):
    R = np.sqrt(s['n'] * s['sigma2'])
    th = np.linspace(0, 2 * np.pi, 400)
    ax.plot(R * ((1 + s['eta']) * np.cos(th)), R * ((1 - s['eta']) * np.sin(th)),
            'k--', lw=0.8, label='elliptic law')
    ax.axvline(1, color='tab:red', lw=0.8)
    ax.plot(s['lam'].real, s['lam'].imag, '.', ms=3, color='tab:blue', label='A')
    ax.plot(s['lam_b'].real, s['lam_b'].imag, 'o', mfc='none', ms=4, mew=0.6,
            color='tab:orange', label='bulk')
    ax.axhline(0, color='0.8', lw=0.5); ax.set_aspect('equal', adjustable='datalim')
    ax.set_title('t=%d  n=%d  edge=%.2f' % (tstep, s['n'], s['lam'].real.max()),
                 fontsize=8)
    ax.tick_params(labelsize=7)

def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('files', nargs='+')
    p.add_argument('-o', '--output', default='spectra.png')
    p.add_argument('--cols', type=int, default=4)
    args = p.parse_args()

    snaps = [(int(np.load(f)['tstep']), f) for f in args.files]
    snaps.sort()
    rows = -(-len(snaps) // args.cols)
    fig, axes = plt.subplots(rows, args.cols, figsize=(3.4 * args.cols, 3.2 * rows),
                             squeeze=False)
    for ax, (t, f) in zip(axes.flat, snaps):
        draw(ax, spectrum(load(f)['A']), t)
    for ax in axes.flat[len(snaps):]:
        ax.axis('off')
    axes.flat[0].legend(fontsize=6, loc='upper left')
    fig.supxlabel('Re $\\lambda$'); fig.supylabel('Im $\\lambda$')
    fig.tight_layout()
    fig.savefig(args.output, dpi=130)
    print('wrote', args.output)

if __name__ == '__main__':
    main()
