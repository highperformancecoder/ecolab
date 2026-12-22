"""Dump and reload snapshots of a panmictic ecolab model for numpy analysis.

Usage in a model script:
    from snapshot import dump
    dump(ecolab, 'snapshots/t%d.npz' % ecolab.tstep())
"""
import numpy as np

def dump(ecolab, filename):
    """Save the interaction matrix and species data of a panmictic model.

    Stored arrays (all numpy):
      diag, row, col, val   sparse interaction matrix beta (offdiagonal in row/col/val)
      density, repro_rate   per-species densities and growth rates
      species               species ids
      tstep                 time step of the snapshot
      lineage_child, lineage_parent, lineage_time, lineage_dist
                            the full speciation log (all species ever created, extinct
                            included): child id, parent id, time step and mutation
                            size of each event. Species present at the start of the
                            run have no entry (roots). Absent if the model was built
                            without the log.
    """
    lineage = {}
    if hasattr(ecolab, 'lineageChild'):
        lineage = dict(lineage_child=np.array(ecolab.lineageChild(), dtype=np.int64),
                       lineage_parent=np.array(ecolab.lineageParent(), dtype=np.int64),
                       lineage_time=np.array(ecolab.lineageTime()),
                       lineage_dist=np.array(ecolab.lineageDist()))
    np.savez_compressed(
        filename,
        diag=np.array(ecolab.interaction.diag()),
        row=np.array(ecolab.interaction.row()),
        col=np.array(ecolab.interaction.col()),
        val=np.array(ecolab.interaction.val()),
        density=np.array(ecolab.density()),
        repro_rate=np.array(ecolab.repro_rate()),
        species=np.array(ecolab.species()),
        tstep=ecolab.tstep(),
        **lineage,
    )

def load(filename):
    """Reload a snapshot. Returns a dict of the stored arrays, plus
    beta   dense interaction matrix (diagonal included)
    A      normalised offdiagonal matrix A_ij=beta_ij/sqrt(beta_ii beta_jj), zero diagonal
    """
    s=dict(np.load(filename))
    n=len(s['diag'])
    beta=np.zeros((n,n))
    beta[s['row'],s['col']]=s['val']
    beta[np.arange(n),np.arange(n)]=s['diag']
    A=beta/np.sqrt(np.outer(s['diag'],s['diag']))
    np.fill_diagonal(A,0)
    s['beta']=beta; s['A']=A
    return s
