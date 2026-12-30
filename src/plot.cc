/*
  @copyright Russell Standish 2000-2013
  @author Russell Standish
  This file is part of EcoLab

  Open source licensed under the MIT license. See LICENSE for details.
*/

// Cairo surface specific parts of the Plot class. The generic plotting
// code lives in the mansoura submodule.

#if defined(CAIRO)
#include "plot.h"
#include "cairo_base.h"
#include "mansouraPlot.cd"
#include "ecolab_epilogue.h"
using namespace std;

extern "C" void ecolab_plot_link() {}

namespace
{
  // stroke the current path using the default linewidth
  void stroke(cairo_t* cairo)
  {
    cairo_save(cairo);
    cairo_identity_matrix(cairo);
    cairo_stroke(cairo);
    cairo_restore(cairo);
  }
}

namespace ecolab
{
  int PlotSurface::width() const {return surface? surface->width():0;}
  int PlotSurface::height() const {return surface? surface->height():0;}

  void PlotSurface::draw(cairo::Surface& surface)
  {
    cairo_identity_matrix(surface.cairo());
    //cairo_translate(surface.cairo(),-0.5*surface.height(),-0.5*surface.width());
    if (autoscale) setMinMax();
    // if there is no size, set size to 1, so at least a bounding box is drawn
    if (maxx<=minx) maxx=minx+1;
    if (maxy<=miny) 
      {
        if (miny1<maxy1)
          {
            miny=miny1;
            maxy=maxy1;
          }
        else
          maxy=miny+1;
      }
    {
      mansoura::MansouraCairo mans(surface.cairo());
      Plot::draw(mans, surface.width(), surface.height());
    }
    cairo_surface_flush(surface.surface());
  }

  bool PlotSurface::redraw()
  {
    if (surface)
      {
        surface->clear();
        draw(*surface);
        surface->blit();
        return true;
      }
    return false;
  }
        
  void PlotSurface::addNew(cairo::Surface& surf, bool doRedraw, 
                    const unsigned *startPen, const unsigned *finishPen, 
                    int numPt)
  {
    if (doRedraw) 
      {
        surf.clear(); 
        draw(surf);
      }
    else
      {
        cairo_save(surf.cairo());
        cairo_t* cairo=surf.cairo();   

        double dx=maxx-minx, dy=maxy-miny, dy1=maxy1-miny1;
    
        // axis label font size (in pixels)
        double lh=0.05*fontScale*(surf.height()-2*offy)/(1+0.03*fontScale);
        double loffx=lh*!ylabel.empty(), 
          loffx1=lh*!y1label.empty(), 
          loffy=lh*!xlabel.empty();
        
        double sx=(surf.width()-offx-loffx-loffx1)/dx, 
          sy=(surf.height()-2*offy-loffy)/dy;
        double rhsScale = dy/dy1;

        cairo_identity_matrix(cairo);
        cairo_reset_clip(cairo);
        cairo_translate(cairo, offx+loffx-minx*sx, maxy*sy);
        cairo_scale(cairo, sx, -sy);
        for (const unsigned* pen=startPen; pen<finishPen; ++pen)
          {
            LineStyle& ls=palette[*pen%palette.size()];
            cairo_set_source_rgba(cairo, ls.colour.r, ls.colour.g, ls.colour.b, ls.colour.a);
            cairo_set_line_width(cairo, ls.width);
            vector<double> dashPattern=ls.dashPattern();
            cairo_set_dash(cairo, dashPattern.data(), dashPattern.size(), 0);

            // transform y coordinates (handles RHS being a different scale)
            XFY xfy;
            if (*pen<penSide.size() && penSide[*pen]==right)
              xfy=XFY(logy, rhsScale, miny1, miny);
            else
              xfy=XFY(logy, 1, 0, 0);

            unsigned endPt=x[*pen].size(), startPt=endPt-numPt;
            cairo_new_path(cairo);
            if (startPt>1)
              cairo_move_to(cairo, iflogx(x[*pen][startPt-1]), 
                            xfy(y[*pen][startPt-1]));
            else
              cairo_move_to(cairo, iflogx(x[*pen][0]), xfy(y[*pen][0]));
            
            for (unsigned p=startPt; p<endPt; ++p)
              cairo_line_to(cairo, iflogx(x[*pen][p]), xfy(y[*pen][p]));
            stroke(cairo);
          }
        cairo_restore(surf.cairo());
      }
    surf.blit();
  }

  void PlotSurface::add(cairo::Surface& surf, unsigned pen, 
                 double x1, double y1)
  {
    addPt(pen,x1,y1);

    addNew(surf, x1<minx || x1>maxx || y1<miny || y1>maxy, &pen, &pen+1, 1);
  }

  void PlotSurface::add(cairo::Surface& surf, const array<unsigned>& pens, 
                 double x1, const array<double>& y1)
  {
    bool doRedraw=x1<minx||x1>maxx;
    unsigned maxPen=max(pens);
    checkAddPen(maxPen);
    for (size_t p=0; p<y1.size(); ++p)
      {
        unsigned pen=pens[p];
        double yy=y1[p];
        doRedraw|=yy<miny || yy>maxy;
        x[pen].push_back(x1);
        y[pen].push_back(yy);
      }
    addNew(surf, doRedraw, pens.begin(), pens.end(), 1);
  }      

}
#endif
