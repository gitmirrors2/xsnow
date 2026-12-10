/* 
   -copyright-
# xsnow: let it snow on your desktop
# Copyright (C) 1984,1988,1990,1993-1995,2000-2001 Rick Jansen
#              2019,2020,2021,2022,2023,2024,2025,2026 Willem Vermin
# 
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
# 
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
# 
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.
# 
#-endcopyright-
*/

#include <pthread.h>
#include <gtk/gtk.h>
#include <math.h>
#include <stdlib.h>

#include "xsnow-constants.h"

#include "debug.h"
#include "flags.h"
#include "moon.h"
#include "pixmaps.h"
#include "utils.h"
#include "windows.h"
#include "xpm2cairo-gdk.h"
#include "ui.h"


#define LEAVE_IF_INACTIVE\
   if (!Flags.Moon || !WorkspaceActive()) return TRUE

static int  do_umoon(void *);
static void init_halo_surface(void);
static void halo_draw(cairo_t *cr);
static void halo_erase(void);
static void handle_moon_speed(void);
static void handle_moonx(void);
static void handle_moony(void);
static void init_moon_phase(void);

static cairo_surface_t *moon_surface = NULL;
static cairo_surface_t *halo_surface = NULL;
static double haloR;  // radius of halo in pixels

static double OldmoonX;
static double OldmoonY;

static float moonScale;
static int   scaleok = 0;

void moon_init(void)
{
   moonScale = (float)Flags.Scale*0.01*global.WindowScale;
   init_moon_surface();
   add_to_mainloop(PRIORITY_DEFAULT, time_umoon, do_umoon);
   global.moonX = (global.SnowWinWidth-2*global.moonR)*drand48();
   global.moonY = global.moonR + drand48()*global.moonR;
   handle_moon_speed();
   P("moonX moonY: %f %f\n",global.moonX,global.moonY);
}

int moon_draw(cairo_t *cr)
{
   if(scaleok == 0) // wait until moon_ui got the correct scale
      return TRUE;
   LEAVE_IF_INACTIVE;
   P("moon_draw %d %d %d\n",global.counter++,(int)global.moonX,(int)global.moonY);
   if (0 && Flags.EarthNS)
   {
      cairo_save(cr);
      cairo_translate(cr,global.moonX+global.moonR,global.moonY+global.moonR);
      cairo_rotate(cr,M_PI);
      cairo_set_source_surface (cr, moon_surface, -global.moonR, -global.moonR);
      my_cairo_paint_with_alpha(cr,ALPHA);
      cairo_restore(cr);
   }
   else
   {
      cairo_set_source_surface (cr, moon_surface, global.moonX, global.moonY);
      my_cairo_paint_with_alpha(cr,ALPHA);
   }
   OldmoonX = global.moonX;
   OldmoonY = global.moonY;
   halo_draw(cr);
   return TRUE;
}

void init_moon_phase()
{
   P("init_moon_phase %d\n",Flags.MoonPhase);
   static double d1[] = {0.01, 0.04, 0.1, 0.15, 0.2, 0.25, 0.3, 0.35, 0.4, 0.45, 0.5, 0.6, 0.7, 0.8, 0.9, 1.1, 1.2, 1.5, 2.0, 2.7, 3.0, 4.0, 5.0, 6.0};
   const int m = sizeof(d1)/sizeof(d1[0]);
   static int n;
   static double *d = NULL;
   static int *p;
   if (d == NULL)
   {
      d = malloc(sizeof(double)*(m*4+4));
      p = malloc(sizeof(int   )*(m*4+4));
      n = m*4+4;
      P("m,n: %d %d\n",m,n);
      const double half = 100;
      for (int i=0; i<m; i++)
      {
	 d[i] = d1[i];
	 p[i] = 1;
      }
      d[m] = half;
      p[m] = 1;
      d[m+1] = half;
      p[m+1] = 1;
      for (int i=0; i<m; i++)
      {
	 d[i+2+m] = -d1[m-i-1];
	 p[i+2+m] = 1;
      }
      for (int i = 0; i<m; i++)
      {
	 d[i+2+2*m] = d1[i];
	 p[i+2+2*m] = 0;
      }
      d[3*m+2] = half;
      p[3*m+2] = 0;
      d[3*m+3] = half;
      p[3*m+3] = 0;
      for (int i = 0; i<m; i++)
      {
	 d[i+3*m+4] = -d1[m-i-1];
	 p[i+3*m+4] = 0;
      }
   }
   if (Flags.MoonPhase < 0)
      Flags.MoonPhase = 0;
   if (Flags.MoonPhase >= n)
      Flags.MoonPhase = n-1;
   // if n is not equal to 100, have a look at other places too

   global.moonD = d[Flags.MoonPhase]*global.moonR;
   global.moonP = p[Flags.MoonPhase];
}

int moon_erase(int force)
{
   if(global.IsDouble)
      return 0;
   if(!force)
      LEAVE_IF_INACTIVE;
   if (Flags.Halo)
   {
      halo_erase();
   }
   else
   {
      myXClearArea(global.display, global.SnowWin,
	    OldmoonX, OldmoonY,     
	    2*global.moonR+1,2*global.moonR+1,
	    global.xxposures);
   }
   return 0;
}

void handle_moon_speed()
{
   if (Flags.MoonSpeed == 0)
   {
      ui_gray_moonpos(0);
      handle_moonx();
      handle_moony();
   }
   else
      ui_gray_moonpos(1);
}

void handle_moonx()
{
   global.moonX = 0.01*Flags.MoonX*global.SnowWinWidth - global.moonR;
}

void handle_moony()
{
   global.moonY = 0.01*Flags.MoonY*global.SnowWinHeight - global.moonR;
}

void moon_ui()
{
   UIDO(MoonSpeed   ,handle_moon_speed();  );
   UIDO(MoonX       ,handle_moonx();       );
   UIDO(MoonY       ,handle_moony();       );
   UIDO(Halo        ,halo_erase();         );
   UIDO(Moon        ,moon_erase(1);        );
   UIDO(MoonSize    ,init_moon_surface();  );
   UIDO(MoonColor   ,init_moon_surface();  );
   UIDO(EarthNS     ,init_moon_surface();  );
   UIDO(MoonPhase   ,init_moon_surface();  );
   UIDO(SunPosition ,init_moon_surface();  );
   UIDO(HaloBright  ,init_halo_surface();  );

   static int prevw = 0;
   static int prevh = 0;

   static int prev   = 0;
   if (scaleok == 0)
      ScaleChanged(&prev);
   scaleok = 1;
   P("moon_ui calling ScaleChanged %d\n",prev);
   if(ScaleChanged(&prev))
   {
      P("%d moonscale\n",global.counter);
      moonScale       = 0.01*global.WindowScale*Flags.Scale;
      init_moon_surface();
      if(prevw>0 && prevh>0)
      {
	 global.moonX = (float)global.moonX/prevw*global.SnowWinWidth;
	 global.moonY = (float)global.moonY/prevh*global.SnowWinHeight;
      }
      prevw = global.SnowWinWidth;
      prevh = global.SnowWinHeight;
   }
}

void init_moon_surface()
{
   P("init_moon_surface %d\n",Flags.EarthNS);
   const GdkInterpType interpolation = GDK_INTERP_HYPER; 

   if (Flags.MoonColor < 0)
      Flags.MoonColor = 0;
   if (Flags.MoonColor > 1)
      Flags.MoonColor = 1;

   if (Flags.EarthNS < 0)
      Flags.EarthNS = 0;
   if (Flags.EarthNS > 1)
      Flags.EarthNS = 1;

   int whichmoon = Flags.MoonColor;
   static GdkPixbuf *pixbuf, *pixbufscaled, *pixbufscaledrot;
   pixbuf = xpm2gdk(global.display, (char **)moons_xpm[whichmoon], NULL);
   // standard moon is some percentage of window width
   const float p = 30.0;
   global.moonR = p*Flags.MoonSize*0.01*moonScale;
   int w = global.moonR*2;
   int h = w;
   if(moon_surface)
      cairo_surface_destroy(moon_surface);
   if (w < 1) { w = 1; h = 1;}
   if (w == 1 && h == 1) h = 2;
   pixbufscaled = gdk_pixbuf_scale_simple(pixbuf,w,h,interpolation);

   static int rotation[] = {GDK_PIXBUF_ROTATE_NONE,GDK_PIXBUF_ROTATE_UPSIDEDOWN};

   pixbufscaledrot = gdk_pixbuf_rotate_simple(pixbufscaled,rotation[Flags.EarthNS]);
   moon_surface = gdk_cairo_surface_create_from_pixbuf (pixbufscaledrot, 0, NULL);
   init_moon_phase();
   if (Flags.SunPosition < 0)
      Flags.SunPosition = 0;
   if (Flags.SunPosition > 180)
      Flags.SunPosition = 180;
   {
      double r = global.moonR;
      double beta = Flags.SunPosition/180.0*M_PI; // angle of phase of moon
      double d = global.moonD; // the smaller, the tinier the moon will be

      // we draw a circle, midpoint at d, radius rr
      double rr = sqrt(d*d + r*r);

      cairo_t *crmoon = cairo_create(moon_surface);
      cairo_translate(crmoon,r,r);
      cairo_rotate(crmoon,beta);
      cairo_set_source_rgba(crmoon, 1, 1, 1, 1);
      if (d > 0)
      {
	 if(global.moonP)
	    cairo_set_operator(crmoon,CAIRO_OPERATOR_CLEAR);
	 else
	    cairo_set_operator(crmoon,CAIRO_OPERATOR_DEST_IN);
	 cairo_arc(crmoon,d,0,rr,-M_PI,M_PI);
	 cairo_fill(crmoon);
      }
      else
      {
	 if(global.moonP)
	    cairo_set_operator(crmoon,CAIRO_OPERATOR_DEST_IN);
	 else
	    cairo_set_operator(crmoon,CAIRO_OPERATOR_CLEAR);
	 cairo_arc(crmoon,d,0,rr,-M_PI,M_PI);
	 cairo_fill(crmoon);
      }
      cairo_surface_flush(moon_surface);
      cairo_destroy(crmoon);
   }
   g_clear_object(&pixbuf);
   g_clear_object(&pixbufscaled);
   g_clear_object(&pixbufscaledrot);
   init_halo_surface();
   if (!global.IsDouble)
      ClearScreen();
}

int do_umoon(void *d)
{
   (void)d;
   static int xdirection = 1;
   static int ydirection = 1;
   if (global.Done)
      return FALSE;
   LEAVE_IF_INACTIVE;
   if(!Flags.Moon)
      return TRUE;

   if (Flags.MoonSpeed == 0)
      return TRUE;

   global.moonX += xdirection*time_umoon*Flags.MoonSpeed/60.0;
   global.moonY += 0.2*ydirection*time_umoon*Flags.MoonSpeed/60.0;

   if (global.moonX > global.SnowWinWidth - 2*global.moonR)
   {
      global.moonX = global.SnowWinWidth - 2*global.moonR;
      xdirection = -1;
   }
   else if (global.moonX < 2*global.moonR)
   {
      global.moonX = 2*global.moonR;
      xdirection = 1;
   }

   if (global.moonY > 2*global.moonR)
   {
      global.moonY = 2*global.moonR;
      ydirection = -1;
   }
   else if (global.moonY < 2*global.moonR)
   {
      global.moonY = 2*global.moonR;
      ydirection = 1;
   }

   P("Moon pos: %d %d\n",(int)global.moonX,(int)global.moonY);
   return TRUE;
}

void init_halo_surface()
{
   if (halo_surface)
      cairo_surface_destroy(halo_surface);
   cairo_pattern_t *pattern;
   haloR = 1.8*global.moonR;
   P("halo_draw %f %f \n",global.moonR,haloR);
   pattern = cairo_pattern_create_radial(haloR, haloR, global.moonR, haloR, haloR, haloR);  
   double bright = Flags.HaloBright * 0.01;
   P("init_halo_surface: bright: %lf\n",bright);
   //cairo_pattern_add_color_stop_rgba(pattern, 0.0, 1.0, 1.0, 1.0, 0.4*ALPHA);
   //cairo_pattern_add_color_stop_rgba(pattern, 1.0, 1.0, 1.0, 1.0, 0.0);
   //cairo_pattern_add_color_stop_rgba(pattern, 0.0, 0.9725, 0.9725, 1.0, 0.4*ALPHA);
   //cairo_pattern_add_color_stop_rgba(pattern, 1.0, 0.9725, 0.9725, 1.0, 0.0);
   //cairo_pattern_add_color_stop_rgba(pattern, 0.0, 0.96078, 0.96078, 0.96078, 0.4*ALPHA);
   //cairo_pattern_add_color_stop_rgba(pattern, 1.0, 0.96078, 0.96078, 0.96078, 0.0);
   //cairo_pattern_add_color_stop_rgba(pattern, 0.0, 0.94, 0.94, 0.9, 0.4*ALPHA);
   //cairo_pattern_add_color_stop_rgba(pattern, 1.0, 0.94, 0.94, 0.9, 0.0);
   //cairo_pattern_add_color_stop_rgba(pattern, 0.0, 244.0/255, 241.0/255, 201.0/255, 0.4*ALPHA);
   //cairo_pattern_add_color_stop_rgba(pattern, 1.0, 244.0/255, 241.0/255, 201.0/255, 0.0);
   //cairo_pattern_add_color_stop_rgba(pattern, 0.0, 245.0/255, 243.0/255, 206.0/255, 0.4*ALPHA);
   //cairo_pattern_add_color_stop_rgba(pattern, 1.0, 245.0/255, 243.0/255, 206.0/255, 0.0);
   cairo_pattern_add_color_stop_rgba(pattern, 0.0, 234.0/255, 244.0/255, 252.0/255, bright);
   cairo_pattern_add_color_stop_rgba(pattern, 1.0, 234.0/255, 244.0/255, 252.0/255, 0.0);

   //GdkPixbuf *pixbuf = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 2*haloR, 2*haloR);
   halo_surface      = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 2*haloR, 2*haloR);
   cairo_t *halocr   = cairo_create(halo_surface);
   //gdk_cairo_set_source_pixbuf(halocr, pixbuf, 0, 0);

   cairo_set_source_rgba(halocr, 0, 0, 0, 0);
   cairo_paint          (halocr);
   cairo_set_source     (halocr, pattern);
   cairo_arc            (halocr, haloR, haloR, haloR, 0, M_PI * 2);
   cairo_fill           (halocr);     

   cairo_destroy          (halocr);
   cairo_pattern_destroy  (pattern);
   //g_clear_object         (&pixbuf);
}

void halo_draw(cairo_t *cr)
{
   if (!Flags.Halo)
      return;
   P("halo_draw %f %f %f\n", global.moonR, haloR, ALPHA);
   double xc = global.moonX + global.moonR;
   double yc = global.moonY + global.moonR;

   cairo_set_source_surface(cr, halo_surface, xc-haloR, yc-haloR);
   double x = Flags.MoonPhase;
   if (Flags.MoonPhase <= 50)
      x = Flags.MoonPhase;
   else
      x = 99-Flags.MoonPhase;
   x = x*0.02;
   x = 0.8*x + 0.2;
   my_cairo_paint_with_alpha(cr, x*ALPHA);
}

void halo_erase()
{
   int x = OldmoonX + global.moonR - haloR;
   int y = OldmoonY + global.moonR - haloR;
   int w = 2*haloR;
   int h = w;
   myXClearArea(global.display,global.SnowWin,x,y,w+1,h+1,global.xxposures);
}
