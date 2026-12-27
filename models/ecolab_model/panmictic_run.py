from ecolab_model import panmictic_ecolab as ecolab
from random import random
import math
from snapshot import dump

# initial number of species
nsp=100

ecolab.repro_min(-0.1)
ecolab.repro_max(0.1)
ecolab.odiag_min(-1e-4)
ecolab.odiag_max(1e-4)
ecolab.mut_max(1e-3)
ecolab.sp_sep(0.1)
ecolab.gen_bias(0.0)

def randomList(num, min, max):
    return [random()*(max-min)+min for i in range(num)]

ecolab.species(range(nsp))
ecolab.density(nsp*[100])

ecolab.repro_rate(randomList(nsp, ecolab.repro_min(), ecolab.repro_max()))
ecolab.interaction.diag(randomList(nsp, -1e-3, -1e-3))
ecolab.random_interaction(3,0)
                  
ecolab.interaction.val(randomList(len(ecolab.interaction.val), ecolab.odiag_min(), ecolab.odiag_max()))

ecolab.mutation(nsp*[ecolab.mut_max()])
ecolab.migration(nsp*[1e-5])
                  
from plot import plot
from GUI import gui, statusBar, windows

from tkinter import Tk,ttk
from weakref import ref
from ecolab import ecolabHome
#connectionPlot=Tk()
#connectionPlot.wm_title('Connections')
#connectionPlot.eval('load '+ecolabHome()+'/lib/ecolab.so')
#connectionPlot.eval('image create cairoSurface connectionCanvas -surface ecolab_model panmictic_ecolab.connectionPlot')
#ttk.Label(connectionPlot, image='connectionCanvas').pack(fill='both',expand=True)
#windows.append(ref(connectionPlot))
#ecolab.updateConnectionPlot()

out=open('nsp-connectivity',"w")
print("#t nsp connectivity symmetry rowCorrelation",file=out,flush=True)
extinctionCascades=[]

lifetimes=open('lifetimes','w')

def step():
    ecolab.generate(100)
    b4mutConn=ecolab.connectivity()
    ecolab.mutate()
    b4ExtConn=ecolab.connectivity()
#    ecolab.updateConnectionPlot()
    extinctions=len(ecolab.species)-ecolab.nsp()
    for l in ecolab.lifetimes()():
        print(l,file=lifetimes)
    lifetimes.flush()
    ecolab.condense()
    conn=ecolab.connectivity()
    symm=ecolab.symmetry()
    rho=ecolab.rowCorrelation()
    nsp=len(ecolab.species)
    statusBar.configure(text='t=%e nsp=%d'%(ecolab.tstep(), nsp))
    if ecolab.tstep()<20000: return
    print(ecolab.tstep(),nsp,conn,symm,rho,nsp*conn*(1+symm)**2*(1-rho))
    print(ecolab.tstep(),nsp,conn,symm,rho,file=out,flush=True)
    if ecolab.tstep() % 100000 == 0:
        dump(ecolab, 'snapshots/t%d.npz' % ecolab.tstep())
    #plot('No. species',ecolab.tstep(),nsp)
    #plot('Connectivity',ecolab.tstep(),[ecolab.connectivity(),mutConn-extConn])
    #    #plot('Density',ecolab.tstep(),ecolab.density(), pens=ecolab.species())
    #    plot('Conn-Nsp',ecolab.connectivity(),nsp)
    #    plot('Conn*diversity',ecolab.tstep(),ecolab.connectivity()*nsp)

gui(step,ecolab)
#while ecolab.tstep()<1e7:
#    step()


