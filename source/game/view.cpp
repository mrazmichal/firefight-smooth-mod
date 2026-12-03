#include "headers.h"

//KLASA VIEW
int View::max_used=0;
int View::initialized=0;
View::Cell View::space[max_objects];
int View::begin[planes_numb][View::AFTERSHD+1];
int View::first_free;
View::ZoomBuilding View::zoom_buildings[max_objects];
int View::zoom_begin[planes_numb];
int View::zoom_count;
bool View::zoom_static_visibility;

void View::init(void)
{
  DBG_CHECK(!initialized);
  initialized=1;
  flush();
  zoom_static_visibility=Cmd_line::get_int("zoom_static_visibility",0)==1;
}

void View::quit(void)
{
  initialized=0;
}

void View::add(Visible* ptr,int plane,View::Vprty prty)
{
  DBG_CHECK(initialized);
  DBG_CHECK(!(first_free>=max_objects));
  if (first_free>=max_objects)
  {
    return;
  }
  space[first_free].ptr=ptr;
  space[first_free].next=begin[plane][(int)prty];
  begin[plane][(int)prty]=first_free;
  first_free++;
#if HI_DEBUG
  if (first_free>max_used)
  {
    max_used=first_free;
  }
#endif
}

void View::add_zoom_building(Destroy* ptr,int plane)
{
  if (!zoom_static_visibility || NoNet::is_network_mode() || plane<1 || plane>=9 ||
      zoom_count>=max_objects || !ptr->zoom_building_visible()) return;
  zoom_buildings[zoom_count]={ptr,zoom_begin[plane],first_free};
  zoom_begin[plane]=zoom_count++;
}

void View::run(Screen& screen,int plane,bool expanded)
{
  DBG_CHECK(initialized);
  int rx=-world->get_x(),ry=-world->get_y();
  screen.origin(rx,ry);
  int i,j;
  j=begin[plane][View::BEFORESHD];
  while (j!=NIL)
  {
    Smooth::view_object(screen,space[j].ptr,plane,rx,ry);  // mods: smooth scrolling
    ((Shadow*)space[j].ptr)->draw_shadow(screen,plane);
    j=space[j].next;
  }
  for (i=1;i<View::AFTERSHD;i++)
  {
    j=begin[plane][i];
    int zoom=expanded&&i==View::BUILD?zoom_begin[plane]:NIL;
    while (j!=NIL || zoom!=NIL)
    {
      // Merge in reverse registration order, the same order used by BUILD.
      if (zoom!=NIL && zoom_buildings[zoom].before>j) {
        auto* building=zoom_buildings[zoom].ptr;
        zoom=zoom_buildings[zoom].next;
        if (building->zoom_building_visible()) {
          Smooth::view_object(screen,building,plane,rx,ry);
          building->draw_object(screen,plane);
        }
      } else {
        Smooth::view_object(screen,space[j].ptr,plane,rx,ry);
        space[j].ptr->draw_object(screen,plane);
        j=space[j].next;
      }
    }
  }
  j=begin[plane][View::AFTERSHD];
  while (j!=NIL)
  {
    Smooth::view_object(screen,space[j].ptr,plane,rx,ry);  // mods: smooth scrolling
    ((Shadow*)space[j].ptr)->draw_shadow(screen,plane);
    j=space[j].next;
  }
  screen.clear_fine();  // mods: smooth scrolling
}

// Only the ship panel is deferred; preserve plane-nine world marker order.
void View::run_hud(Screen& screen,bool upper)
{
  DBG_CHECK(initialized);
  // Deferred HUD is screen-relative, never inherits the world camera.
  screen.clear_fine();
  screen.origin(0,0);
  for(int i=1;i<View::AFTERSHD;i++)
    for(int j=begin[9][i];j!=NIL;j=space[j].next)
      if(Myship *ship=dynamic_cast<Myship*>(space[j].ptr))
        ship->draw_hud(screen,upper);
  screen.clear_fine();
}

// Mods: smooth scrolling. Every object in the view (Smooth notes their positions after a step).
void View::for_each(void (*f)(Visible*))
{
  DBG_CHECK(initialized);
  for (int plane=0;plane<planes_numb;plane++)
    for (int i=0;i<=View::AFTERSHD;i++)
      for (int j=begin[plane][i];j!=NIL;j=space[j].next)
        f(space[j].ptr);
}

void View::flush(void)
{
  DBG_CHECK(initialized);
  for (int plane=0;plane<planes_numb;plane++)
  {
    zoom_begin[plane]=NIL;
    for (int i=0;i<=View::AFTERSHD;i++)
    {
      begin[plane][i]=NIL;
    }
  }
  first_free=0;
  zoom_count=0;
}

#if HI_DEBUG
void View::statistics(void)
{
  if (max_used>0)
  {
    if (max_used>max_objects/2)
    {
      DBG_WARNING("[viw] occupancy exceeded 50%");
    }
//    MESSAGE("maximum occupancy: %d%%",(max_used*100)/max_objects);
//    MESSAGE("max number sprites displayed: %d",max_used);
  }
}
#endif
//KLASA DISPLAY
Screen& Display::screen(void)
{
  return *Video::get_screen();
}

void Display::copy2vga(void)
{
  Video::release_screen();
  Video::show_screen();
}

void Display::clear_vga(int palette)
{
  Video::clear_screen();
  Video::select_vpalette(palette);
  Video::clear_screen();
}

void Display::release_screen(void)
{
  Video::release_screen();
}





