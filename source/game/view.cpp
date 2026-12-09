#include "headers.h"
#include "1sp_gl.h"
#include <typeinfo>

//KLASA VIEW
int View::max_used=0;
int View::initialized=0;
View::Cell View::space[max_objects];
int View::begin[planes_numb][View::AFTERSHD+1];
int View::first_free;

void View::init(void)
{
  DBG_CHECK(!initialized);
  initialized=1;
  flush();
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

void View::run(Screen& screen,int plane)
{
  DBG_CHECK(initialized);
  int rx=-world->get_x(),ry=-world->get_y();
  screen.origin(rx,ry);
  const bool detail=vd_gl_profile_detail_active();
  // Keep the original three loops, including ordering and screen transforms.
  // Time each invocation only in the explicitly intrusive detail mode.
  auto draw=[&](Visible* v,int priority,bool shadow) {
    const char* type=detail?typeid(*v).name():nullptr;
    const double t0=detail?vd_gl_profile_cpu_begin():0;
    Smooth::view_object(screen,v,plane,rx,ry);
    if(shadow) Smooth::ground_origin(screen,v);
    const double t1=detail?vd_gl_profile_cpu_begin():0;
    if(shadow) ((Shadow*)v)->draw_shadow(screen,plane);
    else v->draw_object(screen,plane);
    if(detail) {
      const double t2=vd_gl_profile_cpu_begin();
      vd_gl_profile_object(type,priority,shadow,t1-t0,t2-t1);
    }
  };
  int i,j;
  j=begin[plane][View::BEFORESHD];
  while (j!=NIL)
  {
    draw(space[j].ptr,View::BEFORESHD,true);
    j=space[j].next;
  }
  for (i=1;i<View::AFTERSHD;i++)
  {
    j=begin[plane][i];
    while (j!=NIL)
    {
      draw(space[j].ptr,i,false);
      j=space[j].next;
    }
  }
  j=begin[plane][View::AFTERSHD];
  while (j!=NIL)
  {
    draw(space[j].ptr,View::AFTERSHD,true);
    j=space[j].next;
  }
  screen.clear_fine();  // mods: smooth scrolling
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
    for (int i=0;i<=View::AFTERSHD;i++)
    {
      begin[plane][i]=NIL;
    }
  }
  first_free=0;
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





