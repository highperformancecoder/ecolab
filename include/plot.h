/*
  @copyright Russell Standish 2000-2013
  @author Russell Standish
  This file is part of EcoLab

  Open source licensed under the MIT license. See LICENSE for details.
*/

#ifndef PLOT_H
#define PLOT_H

/*
  The Plot class itself lives in the mansoura submodule, and is
  independent of any particular drawing library. This header adds the
  Cairo surface specific parts (PlotSurface) used by EcoLab.
*/

#include "classdesc.h"
#include "classdesc_access.h"
#include "arrays.h"
#include "mansouraPlot.h"
#include "mansouraCairo.h"
#include "cairoSurfaceImage.h"

#include <assert.h>

namespace ecolab
{
  namespace cairo
  {
    using mansoura::Colour;
  }
  using mansoura::Plot;
  using mansoura::palette;
  using mansoura::paletteSz;
}

namespace classdesc
{
  // Plot's drawing methods take a drawing context argument
  template <> struct tn<mansoura::IMansoura>
  {
    static string name() {return "mansoura::IMansoura";}
  };
}

#include "mansouraPlot.cd"

namespace ecolab
{
  class PlotSurface: public Plot, public CairoSurface, public classdesc::Object<PlotSurface>
  {
    CLASSDESC_ACCESS(PlotSurface);
    /// draw the plot to \a surface, autoscaling if required
    void draw(cairo::Surface& surface);
    /// incrementally draw newly added points, or redraw if the axes changed
    void addNew(cairo::Surface& surf, bool doRedraw, 
                const unsigned *startPen, const unsigned *finishPen, int numPt);
    void add(cairo::Surface&, unsigned pen, double x, double y);
    void add(cairo::Surface& surf, const array_ns::array<unsigned>& pens, 
             double x1, const array_ns::array<double>& y1);
    template <class C>
    void add(cairo::Surface& surf, unsigned pen, const C& x1, const C& y1)
    {
      assert(x1.size()==y1.size());
      bool doRedraw=false;
      checkAddPen(pen);
      for (size_t i=0; i<x1.size(); ++i)
        {
          doRedraw|=x1[i]<minx||x1[i]>maxx || y1[i]<miny||y1[i]>maxy;
          x[pen].push_back(x1[i]);
          y[pen].push_back(y1[i]);
        }
      addNew(surf,doRedraw,&pen,&pen+1,x1.size());
    }
  public:
    int width() const;
    int height() const;
    /// height (or width) of an axis label in pixels
    double labelheight() const {return lh(width(), height());}
    bool redraw() override;
    bool redraw(int x0, int y0, int width, int height) override {return redraw();}
    void requestRedraw() const {if (surface) surface->requestRedraw();}
    /// add a datapoint
    void add(unsigned pen, double x, double y) 
    {if (surface) this->add(*surface,pen,x,y);}
    /// add multiple points (C=container - eg vector/array)
    template <class C> 
    void add(unsigned pen, const C& x, const C& y) 
    {if (surface) this->add(*surface,pen,x,y);}
    /// add multiple pens worth of data in one hit
    void add(const array_ns::array<unsigned>& pens, double x, 
             const array_ns::array<double>& y) 
    {if (surface) this->add(*surface,pens,x,y);}
  };
}

#include "plot.cd"
#endif
