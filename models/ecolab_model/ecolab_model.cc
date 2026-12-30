/*
  @copyright Russell Standish 2000-2013
  @author Russell Standish
  This file is part of EcoLab

  Open source licensed under the MIT license. See LICENSE for details.
*/

#include "ecolab.h"
#include "arrays.h"
using namespace ecolab;
using array_ns::array;
using array_ns::pack;
using array_ns::pcoord;
#include "sparse_mat.h" 

#if defined(__GNUC__) && !defined(__ICC)
#pragma GCC diagnostic ignored "-Wunused-local-typedefs"
#endif

#include "ecolab_model.h"
#include "pythonBuffer.h"
#include "plot.h"

#include "ecolab_model.cd"

#include "ecolab_epilogue.h"

#include <atomic>
#include <cmath>
#include <unordered_map>
#include <vector>

using namespace classdesc;

namespace model
{
#ifndef __SYCL_DEVICE_ONLY__
  PanmicticModel panmictic_ecolab;
  CLASSDESC_ADD_GLOBAL(panmictic_ecolab);
#endif
  DeviceType<SpatialModel> spatial_ecolab;
  CLASSDESC_ADD_GLOBAL(spatial_ecolab);
  CLASSDESC_PYTHON_MODULE(ecolab_model);
}

void ModelData::random_interaction(unsigned conn, double sigma)
{
  interaction.init_rand(conn,sigma);  
  foodweb = interaction;
}

void PanmicticModel::generate(unsigned niter)
{
  if (tstep==0) makeConsistent();
  EcolabPoint::generate(niter,*this);
  tstep+=niter;
} 

/* Rounding function, randomly round up or down, in the range 0..INT_MAX */
int EcolabPoint::ROUND(Float x) 
{
  Float dum;
  const Float maxInt=Float(std::numeric_limits<int>::max()-1);
  if (x<=0) return 0;
  if (x>=maxInt) return maxInt;
  //printf("ROUND inner x=%g, modf=%g, rand()=%u, rand.max=%u, rand.min=%u\n",x,std::fabs(std::modf(x,&dum)),rand(),rand.max(),rand.min());
  return std::fabs(std::modf(x,&dum))*(rand.max()-rand.min()) > (rand()-rand.min()) ?
    (int)x+1 : (int)x;
}

template <class E, class P>
struct RoundArray
{
  const E& expr;
  P& point;
  RoundArray(P& point, const E& expr): expr(expr), point(point) {}
  using value_type=int;
  size_t size() const {return expr.size();}
  int operator[](size_t i) const {return point.ROUND(expr[i]);}
};

namespace ecolab::array_ns
{template <class E, class P> struct is_expression<RoundArray<E,P>>: public true_type {};}

template <class E>
RoundArray<E,EcolabPoint> EcolabPoint::roundArray(const E& expr)
{return RoundArray<E,EcolabPoint>(*this,expr);}

void EcolabPoint::generate(unsigned niter, const ModelData& model)
{
  array<int,LocalAllocator<int>> lDensity(density), tmp(density.size());
  //auto& lDensity=density;
  //array<int,Allocator<int>> tmp(density.size(), density.allocator());
  
  for (unsigned step=0; step<niter; step++)
    {
      array_ns::map(lDensity.size(),  [&](size_t i){
        Float ir=model.interaction.diag[i]*lDensity[i];
        for (auto j: model.oDiagIdx[i])
          ir+=model.interaction.val[j]*lDensity[model.interaction.col[j]];
        tmp[i]=ROUND(lDensity[i] + lDensity[i] * (model.repro_rate[i] + ir));
      });
      groupBarrier(); // synchronises threads on each iteration
      lDensity.swap(tmp);
    }
  density=lDensity;
  assert(all(density>=0));
//  // sequential/non-GPU version
//  for (unsigned i=0; i<niter; i++)
//    {density = roundArray(density + density * (model.repro_rate + model.interaction*density));}
}

unsigned EcolabPoint::nsp() const
{return sum(density!=0);}

array<unsigned> SpatialModel::nsp()
{
  EcolabPoint::UnsignedArray nsp(size());
  groupedForAll([nsp=nsp.data()](const EcolabCell& c,size_t i) {
    nsp[i]=c.nsp();
  });
  return nsp;
}

void EcolabPoint::condense(const ModelData::BoolArray& mask, size_t mask_true)
{
  if (mask_true==0) {
    density.clear();
    return;
  }
  LocalArray tmp(mask_true);
  if (groupLeader())
    for (size_t i=0, j=0; i<density.size(); ++i)
      if (mask[i] && j<mask_true) 
        tmp[j++] = density[i];
  groupBarrier();
  density=tmp;
}

void ModelData::condense(const ModelData::BoolArray& mask, size_t mask_true)   /* remove extinct species */
{
  auto map = enumerate( mask );
  array<bool> mask_off = mask[ interaction.row ] && mask[ interaction.col ];

  create = pack(create, mask, mask_true); 
  species = pack(species, mask, mask_true); 
  repro_rate = pack(repro_rate, mask, mask_true); 
  mutation = pack(mutation, mask, mask_true); 
  migration = pack(migration, mask, mask_true);
  interaction.diag = pack(interaction.diag, mask, mask_true);

  auto mask_off_true=sum(mask_off);

  interaction.val = pack(interaction.val, mask_off, mask_off_true); 
  interaction.row = map[pack(interaction.row, mask_off,mask_off_true)];
  interaction.col = map[pack(interaction.col, mask_off,mask_off_true)];

  computeODiagIdx();
  foodweb = interaction;
}

unsigned PanmicticModel::condense()
{
  array<bool> mask=density != 0;
  size_t mask_true=sum(mask);
  if (mask.size()==mask_true) return 0; /* no change ! */
  ModelData::condense(mask,mask_true);
  EcolabPoint::condense(mask, mask_true);
  return mask.size()-mask_true;
}

unsigned SpatialModel::condense()
{
  DeviceType<BoolArray> mask(species.size(),false);
  groupedForAll([mask=mask->data()](const EcolabCell& c,size_t){
    array_ns::map(c.density.size(),[&](size_t i) {
      if (c.density[i]) 
        mask[i]=true;
    });
  });
  
  
#ifdef MPI_SUPPORT
  decltype(mask) recv(mask->size());
  MPI_Allreduce(mask->data(),recv->data(),mask->size(),MPI_C_BOOL,MPI_LOR,MPI_COMM_WORLD);
  mask->swap(*recv);
#endif
  
  size_t mask_true=sum(*mask);
  if (mask->size()==mask_true) return 0; /* no change ! */
  ModelData::condense(*mask,mask_true);

  groupedForAll([mask=&*mask, mask_true](EcolabCell& c,size_t){
    c.condense(*mask, mask_true);
  });
  return mask->size()-mask_true;
}



/* 
   Mutate operator 
*/


void PanmicticModel::mutate()
{
  array<double> mut_scale(sp_sep * repro_rate * mutation * (tstep - last_mut_tstep));
  last_mut_tstep=tstep;
  array<unsigned> new_sp;
  new_sp <<= EcolabPoint::mutate(mut_scale);
  ModelData::mutate(new_sp);
  computeODiagIdx();
  density<<=array<int>(new_sp.size(),1);
}

void SpatialModel::mutate()
{
  DeviceType<array<Float,ModelData::Allocator<Float>>> mut_scale(species.size());
  *mut_scale=sp_sep * repro_rate * mutation * int(tstep - last_mut_tstep);
  assert(all(*mut_scale<=1));
  last_mut_tstep=tstep;

  // this bit of merde is because this line of code needs to compile
  // in kernel code, even though it runs on the host.
  auto deviceAllocator=cell(0,0).density.allocator();
  static vector<EcolabPoint::UnsignedArray,ModelData::Allocator<EcolabPoint::UnsignedArray>>
    newSp(size(),EcolabPoint::UnsignedArray(deviceAllocator));
  newSp.resize(size());
  
  DeviceType<size_t> numNewSp(0);
  groupedForAll([newSp=newSp.data(),mut_scale=&*mut_scale,numNewSp=&*numNewSp,this](EcolabCell& c,size_t i) {
    assert(all(c.density>=0));
    newSp[i]=c.mutate(*mut_scale);
#ifdef __SYCL_DEVICE_ONLY__
    if (groupLeader())
      sycl::atomic_ref<size_t,sycl::memory_order::acq_rel,sycl::memory_scope::device>
        (*numNewSp)+=newSp[i].size();
#else
#ifdef _OPENMP
#pragma omp atomic
#endif
    *numNewSp+=newSp[i].size();
#endif
  });

  array<unsigned> new_sp;
  
  DeviceType<array<unsigned,ModelData::Allocator<unsigned>>> cell_ids(*numNewSp);
  
  // TODO - this is a kind of scan - can it be done on device?
  size_t j=0, offs=0;
  for (auto& i: *this)
    {
      auto& nsp=newSp[j++];
      new_sp<<=nsp;
      for (size_t k=0; k<nsp.size(); ++k)
        (*cell_ids)[offs+k]=i.id();
      offs+=nsp.size();
    }

  // deallocate on device
  groupedForAll([newSp=newSp.data()](EcolabCell& c,size_t i) {
    newSp[i].clear();
    assert(newSp[i].refCnt()==0);
  });
   

#ifdef MPI_SUPPORT
  MPIbuf b; b<<new_sp<<(*cell_ids); b.gather(0);
  if (myid()==0)
    {
      new_sp.resize(0); cell_ids->resize(0);
      for (unsigned i=0; i<nprocs(); i++) 
	{
	  array<int> n,c;
	  b>>n>>c;
	  new_sp<<=n; (*cell_ids)<<=c;
	}
      ModelData::mutate(new_sp);
    }
  MPIbuf() << (*cell_ids) << *(ModelData*)this << bcast(0)
           >> (*cell_ids) >> *(ModelData*)this;
#else
  ModelData::mutate(new_sp);
#endif
  if (new_sp.size()==0) return;

  computeODiagIdx();
  mut_scale->clear();
  newSp.clear();

  // set the new species density to 1 for those created on this cell
  groupedForAll([cell_ids=&*cell_ids](EcolabCell& c,size_t) {
    c.density <<= (*cell_ids)==c.id;
    assert(all(c.density>=0));
  });
}

template <class E>
EcolabPoint::UnsignedArray EcolabPoint::mutate(const E& mut_scale)
{
  /* calculate the number of mutants each species produces */
  if (density.size()==0) return {density.allocator()};
#ifdef __SYCL_DEVICE_ONLY__
  LocalArray speciations=roundArray(mut_scale * density);
  //UnsignedArray speciations(roundArray(mut_scale * density), density.allocator());
  auto nsp=density.size();
//  //  auto new_sp = gen_index(speciations);
  LocalArray offsets(nsp+1);
  //UnsignedArray offsets(nsp+1,density.allocator());
  unsigned* offs_p=offsets.data();
  const unsigned* sp_p=speciations.data();
  sycl::joint_exclusive_scan(syclGroup(),sp_p,sp_p+nsp,offs_p,sycl::plus<unsigned>());
  groupBarrier();
  unsigned numSpeciations=0;
  if (localThreadId()==0) {
    // do not do array operations: data(), operator[] when not in full
    // group scope, because of COW semantics
    numSpeciations=offs_p[nsp]=offs_p[nsp-1]+sp_p[nsp-1];
  }
  numSpeciations=sycl::group_broadcast(syclGroup(),numSpeciations,0);
  
  if (numSpeciations==0) return {density.allocator()};
  
  density-=speciations;

  //LocalArray new_sp(numSpeciations);
  UnsignedArray new_sp(numSpeciations, density.allocator());
  array_ns::map(nsp, [offs_p,new_sp=new_sp.data()](size_t i) {
    for (auto j=offs_p[i]; j<offs_p[i+1]; ++j)
      new_sp[j]=i;
  });
  
  groupBarrier();
  return new_sp;
#else
  array<unsigned> speciations=roundArray(mut_scale * density);
  auto new_sp = gen_index(speciations);
  if (new_sp.size())
    density-=speciations;
  return new_sp;
#endif
}

// Given by the variance of the offdiagonal components, when each diagonal component is normalised to 1
Float ModelData::connectivity() const
{
  if (species.size()==0) return 0;
  array<Float> v=(interaction.val*interaction.val)/(interaction.diag[interaction.row]*interaction.diag[interaction.col]);
  // divide by total number of offdiagonal components, as the data is sparse
  return sum(v)/(species.size()*(species.size()-1));
}

namespace
{
  // normalised offdiagonal entries A_ij=β_ij/√(β_ii β_jj)
  array<Float> normalisedOffDiag(const sparse_mat<Float,ModelData::Allocator>& m)
  {
    array<Float> r(m.val.size());
    for (size_t k=0; k<r.size(); ++k)
      r[k]=m.val[k]/std::sqrt(m.diag[m.row[k]]*m.diag[m.col[k]]);
    return r;
  }
}

Float ModelData::symmetry() const
{
  auto a=normalisedOffDiag(interaction);
  std::unordered_map<unsigned long long,Float> entries;
  auto key=[](unsigned long long i, unsigned long long j) {return (i<<32)|j;};
  for (size_t k=0; k<a.size(); ++k)
    entries[key(interaction.row[k],interaction.col[k])]=a[k];
  Float num=0, den=0;
  for (size_t k=0; k<a.size(); ++k)
    {
      den+=a[k]*a[k];
      auto t=entries.find(key(interaction.col[k],interaction.row[k]));
      if (t!=entries.end()) num+=a[k]*t->second;
    }
  return den>0? num/den: 0;
}

Float ModelData::rowCorrelation() const
{
  size_t n=species.size();
  if (n<2) return 0;
  auto a=normalisedOffDiag(interaction);
  std::vector<Float> norm2(n,0);
  std::vector<std::vector<std::pair<unsigned,Float>>> byCol(n); // (row, A_row,col)
  for (size_t k=0; k<a.size(); ++k)
    {
      norm2[interaction.row[k]]+=a[k]*a[k];
      byCol[interaction.col[k]].emplace_back(interaction.row[k],a[k]);
    }
  // dot products of distinct rows: Σ_k A_ik A_jk, only nonzero where supports overlap
  std::unordered_map<unsigned long long,Float> dot;
  for (auto& col: byCol)
    for (auto& x: col)
      for (auto& y: col)
        if (x.first<y.first)
          dot[((unsigned long long)x.first<<32)|y.first]+=x.second*y.second;
  Float sum=0;
  for (auto& d: dot)
    {
      auto i=d.first>>32, j=d.first&0xffffffff;
      if (norm2[i]>0 && norm2[j]>0)
        sum+=2*d.second/std::sqrt(norm2[i]*norm2[j]); // both orderings
    }
  return sum/(n*(n-1));
}

/* do the offdiagonal mutations */
void do_row_or_col(array<double>& tmp, Float range, Float minval, Float gdist, Float gen_bias)
{
  double r;
  unsigned ntrue;
  int j, pos;

  /* create or delete some connections */
  r = (2.0*rand())/RAND_MAX - 1+gen_bias;
  r = (r>0)? r/(1+gen_bias): r/(1-gen_bias); 
  if (r!=0) ntrue=(int)(1/fabs(r))-1;
  else ntrue = tmp.size();

  if (ntrue>tmp.size()) ntrue=tmp.size();

  if (r>0)
    for (unsigned j=0; j<ntrue; j++)
      {
	pos = (int)((tmp.size()-1) * ((double) rand()/RAND_MAX) +.5);
	if (tmp[pos]==0.0)
	  tmp[pos] = range *((double) rand()/RAND_MAX) + minval;
      }
  else
    for (unsigned j=0; j<ntrue; j++)
      {
	pos = (int)((tmp.size()-1) * ((double) rand()/RAND_MAX) +.5);
	tmp[pos]=0;
      }

  /* mutate values */
  array<double> diff(tmp.size());
  diff=merge(tmp!=0.0,range*gdist,0.0);
  gspread(tmp,diff);
}  

/* only run on processor 0 */
void ModelData::mutate(const array<int>& new_sp)
{
  if (new_sp.size()==0) return;

  static int sp_cntr=-1;    /* used to label newly created species */
  if (sp_cntr==-1)
    sp_cntr=max(species)+1;

  /* calculate the genetic distances for the mutants from the parents*/
  array<double> gdist(new_sp.size());
  fillprand(gdist);
  gdist *= mutation[new_sp];

  /* 
     change phenotypes randomly, according a normal distribution 
     with std dev gdist 
  */

  array<double> new_repro_rate(repro_rate[new_sp]);
  double range = repro_max - repro_min;
  gspread( new_repro_rate, range*gdist );
  repro_rate <<= new_repro_rate;

  array<double> new_mutation(mutation[new_sp]);
  if (!fixMutation)
    lgspread( new_mutation, gdist );
  /* limit mutation rate to mut_max */
  mutation <<=  merge( new_mutation < mut_max, new_mutation, mut_max);

  array<double> new_migration(migration[new_sp]);
  if (!fixMigration)
    lgspread( new_migration, gdist );
  /* limit mutation rate to mut_max */
  migration <<=  new_migration;

  array<double> new_idiag(interaction.diag[new_sp]);
  lgspread( new_idiag, gdist );
  /* limit idiag to avoid it vanishing (causes system instability) - a
     reasonable is to chose it so that the equilibrium value of
     density is always less than half of INT_MAX */
  array<double> max_idiag( -abs(new_repro_rate)/(0.1*INT_MAX) );
  interaction.diag <<= merge( new_idiag < max_idiag, new_idiag, max_idiag);

  /* vary offdiagonal elements */
  range =  odiag_max-odiag_min;

  /* collect interaction data */
  for (size_t i=0; i<new_sp.size(); i++)
    {
      array<double> tmp1(species.size()+i), tmp2(species.size()+i);
      double s;
      tmp1 = 0; tmp2=0;
      array<int> pcd = pcoord(tmp1.size());
	      
      /* project out connections for row[new_sp[i]] */
      array<int> mask( interaction.row==unsigned(new_sp[i]) );
      int ntrue = sum(mask);
      tmp1[ pack(interaction.col,mask,ntrue) ] = 
	pack(interaction.val,mask,ntrue);
      tmp1[ new_sp[i] ] = interaction.diag[new_sp[i]];

      do_row_or_col(tmp1,range,odiag_min,gdist[i],gen_bias);
      
      /* project out connections for col[new_sp[i]] */
      mask = interaction.col==unsigned(new_sp[i]);
      ntrue = sum(mask);
      tmp2[ pack( interaction.row, mask, ntrue) ] = 
	pack( interaction.val, mask, ntrue);
      tmp2[ new_sp[i] ] = interaction.diag[new_sp[i]];

      do_row_or_col(tmp2,range,odiag_min,gdist[i],gen_bias);

      /* adjust offdiag vals so that n.\beta n<0 for all positive n */
      /* construct list of offdiag vals that sum positively */
      mask = tmp1+tmp2>0;
      s=sum(tmp1+tmp2,mask)+interaction.diag[species.size()+i];
      if (s>0)
	{
          interaction.diag[species.size()+i]-=s;
//	  int nadj;
//	  array<int> m1( mask && tmp1!=0.0 );
//	  array<int> m2( mask && tmp2!=0.0 );
//	  nadj = sum(m1 || m2);
//	  tmp1=merge(m1,tmp1-s/nadj,tmp1);
//	  tmp2=merge(m2,tmp2-s/nadj,tmp2);
	}

      /* pack up to add to interaction */
      mask=tmp1!=0.0;
      ntrue = sum(mask);
      interaction.val <<= pack(tmp1,mask,ntrue);
      interaction.col <<= pack( pcd, mask, ntrue);
      interaction.row <<= array<int>(ntrue, tmp1.size());

      mask=tmp2!=0.0;
      ntrue = sum(mask);
      interaction.val <<= pack( tmp2, mask, ntrue);
      interaction.row <<= pack( pcd, mask, ntrue);
      interaction.col <<= array<int>( ntrue, tmp2.size() );
    }

  /* record the speciation events (before species is extended, as the parent
     ids are read from the existing species) */
  lineageChild <<= pcoord(new_sp.size())*nprocs() + sp_cntr;
  lineageParent <<= species[new_sp];
  lineageTime <<= array<double>(new_sp.size(), double(tstep));
  lineageDist <<= gdist;

  create <<=  array<double>(new_sp.size(),0);
  species <<= pcoord(new_sp.size())*nprocs() + sp_cntr;
  sp_cntr+=new_sp.size()*nprocs();

  assert(sum(mutation<0)==0);
  assert(sum(interaction.diag>=0)==0);

  foodweb = interaction;
}



array<Float> PanmicticModel::lifetimes() 
{ 
  array<Float> lifetimes; 

  for (size_t i=0; i<species.size(); i++) 
    {
      if (create[i]==0 && density[i]>0) 
	create[i] = tstep;
      else if (create[i]>0 && density[i]==0) 
	/* extinction */
	{
	  lifetimes <<= tstep - create[i];
	  create[i]=0;
	}
    }
  return lifetimes;
}


Float PanmicticModel::mutantConnectivity(size_t beforeNsp) const
{
  //array<Float> v=merge(interaction.row>beforeNsp || interaction.col>beforeNsp, (interaction.val*interaction.val)/(interaction.diag[interaction.row]*interaction.diag[interaction.col]), 0);
  auto n=species.size()-beforeNsp;
  if (n>0)
    return sum(
               (interaction.val*interaction.val)/(interaction.diag[interaction.row]*interaction.diag[interaction.col]),
               interaction.row>beforeNsp || interaction.col>beforeNsp
               ) / (n*(species.size()-1));
  return 0;
}

  /// returns connectivity of all species that have gone extinct
Float PanmicticModel::extinctionConnectivity() const
{
  array<Float> v=merge(density[interaction.row]==0 || density[interaction.col]==0, (interaction.val*interaction.val)/(interaction.diag[interaction.row]*interaction.diag[interaction.col]), 0);
  auto n=sum(density==0);
  if (n>0)
    return sum(
               (interaction.val*interaction.val)/(interaction.diag[interaction.row]*interaction.diag[interaction.col]),
               density[interaction.row]==0 || density[interaction.col]==0
               ) / (n*(species.size()-1));
  return 0;
}


bool ConnectionPlot::redraw(int x0, int y0, int width, int height)
{
#ifdef CAIRO
  if (!surface) return false;
  const double scale=4;
  int low_colour, high_colour;
  auto& row=connections.row;
  auto& col=connections.col;
  ecolab::array<int> enum_clusters(connections.diag.size());
  enum_clusters=1; 
  enum_clusters=enumerate(enum_clusters);
  for (unsigned i=0; i<row.size(); i++)
    {
      high_colour = enum_clusters[col[i]];
      low_colour =  enum_clusters[row[i]];
      
      if (high_colour<low_colour) std::swap(high_colour,low_colour);
      enum_clusters = merge( enum_clusters==high_colour, 
			     low_colour, enum_clusters);
    }
      
  /* for grouping species into their ecologies */
  
  ecolab::array<int> map(density.size()), mask;
  map=-1;
  for (int i=0; i<=max(enum_clusters); i++)
    {
      mask = enum_clusters==i;
      map = merge(  mask, enumerate(mask)+max(map)+1, map);
    }

  auto cairo=surface->cairo();
  for (unsigned i=0; i<row.size(); i++)
    {
      cairo_rectangle(cairo, map[row[i]]*scale, map[col[i]]*scale, scale, scale);
      //cairo_stroke_preserve(cairo);
      if (density[row[i]]==0||density[col[i]]==0)
        cairo_set_source_rgb(cairo, 0xf5/256.0, 0xde/256.0, 0xb3/256.0); // wheat
      else
        {
          auto& colour=palette[enum_clusters[row[i]]%paletteSz];
          cairo_set_source_rgb(cairo,colour.r,colour.g,colour.b);
        }
      cairo_fill(cairo);
    }

  // diagonals
  for (size_t i=0; i<density.size(); i++)
    {
      cairo_rectangle(cairo, map[i]*scale, map[i]*scale, scale,scale);
      if (density[i]==0)
        cairo_set_source_rgb(cairo, 0xf5/256.0, 0xde/256.0, 0xb3/256.0); // wheat
      else
        {
          auto& colour=palette[enum_clusters[i]%paletteSz];
          cairo_set_source_rgb(cairo,colour.r,colour.g,colour.b);
        }
      cairo_fill(cairo);
    }
#endif
  return true;
}

#ifndef __SYCL_DEVICE_ONLY__
void SpatialModel::setGrid(size_t nx, size_t ny)
{
  numX=nx; numY=ny;
  objects.clear();
  for (size_t i=0; i<numX; ++i)
    for (size_t j=0; j<numY; ++j)
      {
        auto o=insertObject(makeId(i,j));
        auto& c=*o->as<EcolabCell>();
        c.id=o.id();
        c.rand.seed(o.id());
        o.proc(o.id() % nprocs()); // TODO can we get this to work without this.
        // wire up von Neumann neighborhood
        if (i>0)
          o->neighbours.push_back(makeId(i-1,j));
        if (i<numX-1)
          o->neighbours.push_back(makeId(i+1,j));
        if (j>0)
          o->neighbours.push_back(makeId(i,j-1));
        if (j<numY-1)
          o->neighbours.push_back(makeId(i,j+1)); 
      }
  rebuildPtrLists();
  for (auto& i: objects)
    maxNbrs=std::max(maxNbrs, i->neighbours.size());
}
#endif

void SpatialModel::generate(unsigned niter)
{
  if (tstep==0) makeConsistent();
  groupedForAll([=,this](EcolabCell& c,size_t) {
    c.generate(niter,*this);
  });
  tstep+=niter;
}

unsigned SpatialModel::migrate()
{
  /* each cell gets a distinct random salt value */
  hostForAll([=,this](EcolabCell& c,size_t)
  {c.salt=Float(c.rand()-c.rand.min())/(c.rand.max()-c.rand.min());});
  
  prepareNeighbours();

  vector<array<int>> delta(size());
  
  array<Float> mm=(tstep-last_mig_tstep) * migration;
  // migration is capped by actual population levels
  const Float cap=1.0/maxNbrs;
  array<Float> capped_migration = merge(mm>cap,cap,mm);
  
  hostForAll([&,this](const EcolabCell& c, size_t i) {
    assert(all(c.density>=0));
    array<int> d(species.size(),0); // ensure deltas are initially allocated on own thread
    /* loop over neighbours */
    for (auto& n: c) 
      {
        const auto& nbr=*n->as<EcolabCell>();
        Float salt=&c<&nbr? c.salt: nbr.salt;
        array<int> m=capped_migration * (nbr.density-c.density);
        d+=m;//*(1 + salt * (abs(m)<cap*array_ns::min(nbr.density,c.density)));
        assert(all(c.density>=-delta[i]));
      }
    delta[i]=d;
  });

  array<int> ssum(species.size(),0);
  size_t totalMigration=0;

  vector<size_t> negativeDensityIdx;
  size_t numCells=size();
#ifdef _OPENMP
#pragma omp parallel for reduction(+:totalMigration)
#endif
  for (size_t i=0; i<numCells; ++i)
    {
      auto& c=*(*this)[i]->as<EcolabCell>();
      c.density+=delta[i];
      assert(all(c.density>=0));
      totalMigration+=sum(abs(delta[i]));
#if !defined(NDEBUG)
#ifdef _OPENMP
#pragma omp critical
#endif
      ssum+=delta[i];
#endif
    }
  last_mig_tstep=tstep;

#ifdef MPI_SUPPORT
  if (myid()==0)
    MPI_Reduce(MPI_IN_PLACE, &totalMigration,1,MPI_UNSIGNED,MPI_SUM,0,MPI_COMM_WORLD);
  else
    MPI_Reduce(&totalMigration,nullptr,1,MPI_UNSIGNED,MPI_SUM,0,MPI_COMM_WORLD);
#endif
  
  /* assertion testing that population numbers are conserved */
#if !defined(NDEBUG) && !defined(SYCL_LANGUAGE_VERSION)
#ifdef MPI_SUPPORT
  array<int> s(species.size()); 
  MPI_Reduce(ssum.data(),s.data(),s.size(),MPI_INT,MPI_SUM,0,MPI_COMM_WORLD);
  ssum=s;
#endif
  if (myid()==0 && any(ssum)!=0)
    {
      for (size_t i=0; i<ssum.size(); ++i)
        if (ssum[i])
          {
            cout<<"species "<<i<<":"<<endl;
            for (size_t idx=0; idx<size(); ++idx)
              if (delta[idx][i])
                {
                  auto& c=*(*this)[idx]->as<EcolabCell>();
                  cout<<"  delta "<<c.id<<"="<<delta[idx][i]<<" n="<<c.density[i]<<endl;
                  for (auto& n: c)
                    {
                      auto& nbr=*n->as<EcolabCell>();
                      cout<<"    nbr:"<<nbr.id<<"="<<nbr.density[i]<<endl;
                    }
                }                    
          }
    }
  if (myid()==0) assert(all(ssum==0));
#endif
  return totalMigration/2;
}

void ModelData::makeConsistent(size_t nsp)
{
  if (!species.size())
    {
      species=pcoord(nsp);
    }
  
  if (!create.size()) create.resizeAndInit(species.size(),0);
  if (!mutation.size()) mutation.resizeAndInit(species.size(),0);
  if (!migration.size()) migration.resizeAndInit(species.size(),0);
  computeODiagIdx();
}

void ModelData::computeODiagIdx()
{
  vector<array<unsigned>> oDiagIdxTmp(species.size());
  for (unsigned i=0; i<interaction.row.size(); ++i)
    oDiagIdxTmp[interaction.row[i]]<<=i;
  oDiagIdx.reserve(species.size());
  oDiagIdx.assign(oDiagIdxTmp.begin(),oDiagIdxTmp.end());
}

void SpatialModel::makeConsistent()
{
  // all cells must have same number of species. Pack out with zero density if necessary
  size_t nsp=species.size();
  nsp=max(nsp, [](const EcolabCell& c) {return c.density.size();});
#ifdef MPI_SUPPORT
  MPI_Allreduce(MPI_IN_PLACE,&nsp,1,MPI_UNSIGNED_LONG,MPI_MAX,MPI_COMM_WORLD);
#endif
  ModelData::makeConsistent(nsp);
  syncThreads();
}
