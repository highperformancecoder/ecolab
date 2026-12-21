#!/usr/bin/env python3
"""Analyse panmictic ecolab snapshots written by snapshot.dump().

For each snapshot (.npz) report, with A_ij=beta_ij/sqrt(beta_ii beta_jj):

  n          number of species
  sigma2     mean square offdiagonal entry of A, sum A_ij^2/(n(n-1))   (ecolab connectivity())
  eta        pair symmetry correlation sum A_ij A_ji / sum A_ij^2
  rho        mean cosine similarity of distinct rows of A (rowCorrelation())
  neff       participation ratio of the singular values of A: (sum s^2)^2/sum s^4
  prod       n sigma2 (1+eta)^2          -- eq (25) predicts ~1/(1-rho)
  edge_A     largest real part of the spectrum of A (stability needs < 1)
  edge_pred  elliptic law prediction sigma sqrt(n) (1+eta) for the real edge
  lam_sym    largest eigenvalue of the symmetrised (A+A^T)/2
  jac_max    largest real part of the LV Jacobian diag(r+beta n)+diag(n)beta at the
             snapshot densities
  eq_pos     fraction of species with positive interior equilibrium -beta^-1 r
  nstable    True if the interior equilibrium exists (all positive) and is stable

Low-rank / structure diagnostics:

  s1..s5     the five largest singular values of A (edge_A <= s1)
  rho_eff    1 - neff/n: row redundancy implied by the participation ratio
  prod_eff   neff sigma2 (1+eta)^2 -- eq (25) with n replaced by neff
  hub_row    participation ratio of the row weights w_i=sum_j A_ij^2; much smaller
             than n means a few rows carry most of the interaction strength (hubs)
  hub_col    the same for the column weights
  fam        participation ratio of the eigenvalues of the row cosine-similarity
             matrix (unit diagonal): ~n for independent rows, ~number of
             families of similar rows if the rows cluster
  nfam2      number of eigenvalues of that matrix above 2 (independent rows
             would give mostly O(1) eigenvalues)

Bulk diagnostics (the top k=round(neff) singular components of A removed,
leaving A_b):

  min_re     smallest real part in the spectrum of A (strongly negative
             eigenvalues are harmless for stability)
  fneg2      fraction of eigenvalues of A with real part below -2
  k          number of components removed
  nsig2_b    n sigma2 of A_b (row sum of squares of the bulk)
  eta_b      symmetry correlation of A_b
  edge_b     largest real part of the spectrum of A_b
  pred_b     elliptic law prediction sqrt(nsig2_b)(1+eta_b) for that edge

Usage: analyse_snapshots.py [-o results.csv] snapshot1.npz snapshot2.npz ...
"""
import argparse, csv, sys
import numpy as np
from snapshot import load

def analyse(filename):
    s = load(filename)
    A, beta = s['A'], s['beta']
    n = A.shape[0]
    r, dens = s['repro_rate'], s['density']
    off = A * A
    sigma2 = off.sum() / (n * (n - 1))
    eta = (A * A.T).sum() / off.sum() if off.sum() > 0 else 0.0

    norms = np.sqrt(off.sum(axis=1))
    ok = norms > 0
    C = np.zeros((n, n))
    G = A @ A.T
    C[np.ix_(ok, ok)] = G[np.ix_(ok, ok)] / np.outer(norms[ok], norms[ok])
    np.fill_diagonal(C, 0)
    rho = C.sum() / (n * (n - 1))

    sv2 = np.linalg.svd(A, compute_uv=False) ** 2
    neff = sv2.sum() ** 2 / (sv2 ** 2).sum()

    sv = np.sqrt(sv2)
    top = np.zeros(5); top[:min(5, n)] = sv[:5]  # svd returns descending order
    pr = lambda w: w.sum() ** 2 / (w ** 2).sum() if (w ** 2).sum() > 0 else 0.0
    hub_row = pr(off.sum(axis=1))
    hub_col = pr(off.sum(axis=0))
    cos = C.copy(); np.fill_diagonal(cos, 1.0)
    mu = np.linalg.eigvalsh(cos)
    fam = mu.sum() ** 2 / (mu ** 2).sum()
    nfam2 = int((mu > 2).sum())

    k = max(1, int(round(neff)))
    U, S, Vt = np.linalg.svd(A)
    Ab = A - (U[:, :k] * S[:k]) @ Vt[:k]
    fb = (Ab * Ab).sum()
    nsig2_b = fb / (n - 1)
    eta_b = (Ab * Ab.T).sum() / fb if fb > 0 else 0.0
    edge_b = np.linalg.eigvals(Ab).real.max()
    pred_b = np.sqrt(nsig2_b) * (1 + eta_b)

    lam = np.linalg.eigvals(A)
    min_re = lam.real.min()
    fneg2 = float((lam.real < -2).mean())
    edge_A = lam.real.max()
    lam_sym = np.linalg.eigvalsh((A + A.T) / 2).max()
    edge_pred = np.sqrt(sigma2 * n) * (1 + eta)

    jac = np.diag(r + beta @ dens) + dens[:, None] * beta
    jac_max = np.linalg.eigvals(jac).real.max()

    try:
        nhat = np.linalg.solve(beta, -r)
        eq_pos = float((nhat > 0).mean())
        interior = bool((nhat > 0).all())
        jeq = nhat[:, None] * beta
        stable = bool(interior and np.linalg.eigvals(jeq).real.max() < 0)
    except np.linalg.LinAlgError:
        eq_pos, stable = float('nan'), False

    return dict(file=filename, tstep=int(s['tstep']), n=n, sigma2=sigma2, eta=eta,
                rho=rho, neff=neff, prod=n * sigma2 * (1 + eta) ** 2,
                edge_A=edge_A, edge_pred=edge_pred, lam_sym=lam_sym,
                jac_max=jac_max, eq_pos=eq_pos, stable=stable,
                s1=top[0], s2=top[1], s3=top[2], s4=top[3], s5=top[4],
                rho_eff=1 - neff / n, prod_eff=neff * sigma2 * (1 + eta) ** 2,
                hub_row=hub_row, hub_col=hub_col, fam=fam, nfam2=nfam2,
                min_re=min_re, fneg2=fneg2, k=k, nsig2_b=nsig2_b, eta_b=eta_b,
                edge_b=edge_b, pred_b=pred_b)

def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('files', nargs='+')
    p.add_argument('-o', '--output', help='also write results to this CSV file')
    args = p.parse_args()

    rows = [analyse(f) for f in sorted(args.files)]
    cols = [c for c in rows[0] if c != 'file']
    print(' '.join('%10s' % c for c in cols))
    for r in rows:
        print(' '.join('%10s' % (('%.4g' % r[c]) if isinstance(r[c], float) else r[c])
                       for c in cols))
    if len(rows) > 1:
        print('\nmean over snapshots:')
        for c in cols:
            if c not in ('tstep', 'stable'):
                v = np.array([r[c] for r in rows], dtype=float)
                v = v[~np.isnan(v)]
                print('  %-9s %.4g +- %.2g (std)' % (c, v.mean(), v.std()))
    if args.output:
        with open(args.output, 'w', newline='') as f:
            w = csv.DictWriter(f, fieldnames=['file'] + cols)
            w.writeheader(); w.writerows(rows)

if __name__ == '__main__':
    main()
