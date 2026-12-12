#include "1ee_hdrs.h"
#include <SDL.h>

Bitflag Vkey::status(0);
Array<Vkey::Item> *Vkey::array;
int Vkey::quantity(0);
#ifdef FF_BROWSER
void (*Vkey::browser_touch_complete)(unsigned char*,unsigned char*,unsigned char*,unsigned char*,int*)=nullptr;
#endif

//----------------------------------------------------------------------------
// Status flags
//----------------------------------------------------------------------------
const int vkey_Initialized  = 0x00000010; // Klasa Vkey zainicjalizowana

//-----------------------------------------------------------------------------
void Vkey::init ()
{
  array = NEW(Array<Item>(),"Vkey::array");
  array->alloc(VKEY_REF_SIZE ,"Vkey::array");
  array->fillbyte(0);
  quantity = 1;
  status.set(vkey_Initialized);
}
//-----------------------------------------------------------------------------
void Vkey::reset_content(void)
{
  array->fillbyte(0);
  quantity = 1;
}
//-----------------------------------------------------------------------------
void Vkey::quit (void)
{
  if (array)
  {
    array->free();
    delete array;
  }
  status.reset(vkey_Initialized);
}
//-----------------------------------------------------------------------------
int  Vkey::set(int device, unsigned char scan, char *name, unsigned char parallel_scan)
{
  (*array)[quantity].device = device;
  (*array)[quantity].scan   = scan;
  (*array)[quantity].name   = name;
  (*array)[quantity].parallel_scan = parallel_scan;  // port
  quantity++;
  return (quantity-1);
}
//-----------------------------------------------------------------------------
int  Vkey::is (int code)
{
  DBG_CHECK(Eem::last_return_code!=0);
  DBG_CHECK(Eem::selected()!=NULL);
  Eem::St_vkey *st = &(Eem::selected()->vkey);
  if (code==anykey)
  {
    for (int i=0; i<VKEY_ARRAY_SIZE; i++)
      if (st->arr_struck[i]||st->arr_release[i]||st->arr_state[i])
        return(1);
    return(0);
  }
  else
    return ((Bit::is(st->arr_state, code))||(Bit::is(st->arr_release, code))||
            (Bit::is(st->arr_state, code))||(Bit::is(st->arr_release, code)));
}
//-----------------------------------------------------------------------------
int  Vkey::struck (int code)
{
  DBG_CHECK(Eem::last_return_code!=0);
  DBG_CHECK(Eem::selected()!=NULL);
  Eem::St_vkey *st = &(Eem::selected()->vkey);
  if (code==anykey)
  {
    for (int i=0; i<VKEY_ARRAY_SIZE; i++)
      if (st->arr_struck[i])
        return(1);
    return(0);
  }
  else
    return ((Bit::is(st->arr_struck, code))||(Bit::is(st->arr_struck, code)));
}
//-----------------------------------------------------------------------------
int  Vkey::press  (int code)
{
  DBG_CHECK(Eem::last_return_code!=0);
  DBG_CHECK(Eem::selected()!=NULL);
  Eem::St_vkey *st = &(Eem::selected()->vkey);
  if (code==anykey)
  {
    for (int i=0; i<VKEY_ARRAY_SIZE; i++)
      if (st->arr_state[i]&(~(st->arr_struck[i]|st->arr_release[i])))
        return(1);
    return(0);
  }
  else
    return ( (Bit::is(st->arr_state, code)&&(!Bit::is(st->arr_struck, code))&&(!Bit::is(st->arr_release, code)))||
             (Bit::is(st->arr_state, code)&&(!Bit::is(st->arr_struck, code))&&(!Bit::is(st->arr_release, code)))   );
}
//-----------------------------------------------------------------------------
int  Vkey::release (int code)
{
  DBG_CHECK(Eem::last_return_code!=0);
  DBG_CHECK(Eem::selected()!=NULL);
  Eem::St_vkey *st = &(Eem::selected()->vkey);
  if (code==anykey)
  {
    for (int i=0; i<VKEY_ARRAY_SIZE; i++)
      if (st->arr_release[i])
        return(1);
    return(0);
  }
  else
    return (Bit::is(st->arr_release, code)||Bit::is(st->arr_release, code));
}
//-----------------------------------------------------------------------------
int  Vkey::is_initialized(void)
{
  return(status.is(vkey_Initialized));
}
//-----------------------------------------------------------------------------
void Vkey::clear(void)                                                                                
{                                                                                                    
}                                                                                                    
//---------------------------------------------------------------------------                        
void Vkey::next_read (void)                                                                           
{                                                                                                    
}                                                                                                    
//---------------------------------------------------------------------------                        
void Vkey::complete (void)
{       
  Eem::St_kbd   *stk = &(Eem::get_new()->kbd);
  Eem::St_mouse *stm = &(Eem::get_new()->mouse);
  Eem::St_joy   *stj = &(Eem::get_new()->joy);
  Eem::St_vkey  *stv = &(Eem::get_new()->vkey);
  for (int i=0; i<VKEY_REF_SIZE; i++)
    switch ((*array)[i].device)
    {
      case dev_Kbd:   
      {
        if (Bit::is(stk->arr_state, (*array)[i].scan))
          Bit::set(stv->arr_state, i);
        if (Bit::is(stk->arr_struck, (*array)[i].scan))
          Bit::set(stv->arr_struck, i);
        if (Bit::is(stk->arr_release, (*array)[i].scan))
          Bit::set(stv->arr_release, i);
        if ((*array)[i].scan>=128)       
        {
          if (Bit::is(stk->arr_state, (*array)[i].scan-128))
            Bit::set(stv->arr_state, i);
          if (Bit::is(stk->arr_struck, (*array)[i].scan-128))
            Bit::set(stv->arr_struck, i);
          if (Bit::is(stk->arr_release, (*array)[i].scan-128))
            Bit::set(stv->arr_release, i);
        }
        else
        {
          if (Bit::is(stk->arr_state, (*array)[i].scan+128))
            Bit::set(stv->arr_state, i);
          if (Bit::is(stk->arr_struck, (*array)[i].scan+128))
            Bit::set(stv->arr_struck, i);
          if (Bit::is(stk->arr_release, (*array)[i].scan+128))
            Bit::set(stv->arr_release, i);
        }
        if ((*array)[i].parallel_scan)  // port: the second key (RegData: WASD for the cursor keys)
        {
          if (Bit::is(stk->arr_state, (*array)[i].parallel_scan))
            Bit::set(stv->arr_state, i);
          if (Bit::is(stk->arr_struck, (*array)[i].parallel_scan))
            Bit::set(stv->arr_struck, i);
          if (Bit::is(stk->arr_release, (*array)[i].parallel_scan))
            Bit::set(stv->arr_release, i);
        }
        break;
      }
      case dev_Mouse: 
      {
        if (Bit::is(&stm->arr_state, (*array)[i].scan))
          Bit::set(stv->arr_state, i);
        if (Bit::is(&stm->arr_struck, (*array)[i].scan))
          Bit::set(stv->arr_struck, i);
        if (Bit::is(&stm->arr_release, (*array)[i].scan))
          Bit::set(stv->arr_release, i);
        break;
      }
      case dev_Joy: 
      {
        if (Bit::is(stj->arr_state, (*array)[i].scan))
        {
          Bit::set(stv->arr_state, i);
          if (!Bit::is(stj->prev_arr_state, (*array)[i].scan))
            Bit::set(stv->arr_struck, i);
        }
        else
        {
          if (Bit::is(stj->prev_arr_state, (*array)[i].scan))
            Bit::set(stv->arr_release, i);
        }
        break;
      }
      default:
      {
        break;
      }
    }
#ifdef FF_BROWSER
  if (browser_touch_complete) {
    int directions[2]={0,0};
    browser_touch_complete(stv->arr_state,stv->arr_struck,stv->arr_release,
                           &Eem::get_new()->user_flags,directions);
    // In steering mode 3, the existing signed mouse fields carry two
    // independent heading codes. 0 = idle; 1..256 = legacy heading + 1.
    // Move codes 257..512 select analog motor mixing; 513..768 select mouse travel.
    // Aim codes 257..512 select independent weapon aim; 513 is mouse aim idle.
    if ((Eem::get_new()->user_flags & 3)==3) {
      stm->x=(short)directions[0];
      stm->y=(short)directions[1];
    }
  }
#endif
}                                                                                                    
//---------------------------------------------------------------------------                                                                              
char *Vkey::get_key_name(int code)
{
  return((*array)[code].name);
}
//---------------------------------------------------------------------------                                                                              
char *Vkey::get_scan_name(int scan)
{
  switch ((*array)[scan].device)
  {
    case dev_Kbd:   return (Kbd::get_scan_name((*array)[scan].scan));
    case dev_Mouse: return (Mouse::get_scan_name((*array)[scan].scan));
    case dev_Joy:   return (Joy::get_scan_name((*array)[scan].scan));
    default: return(NULL);
  }
}
//---------------------------------------------------------------------------                                                                              


int Vkey::live_is(int code)
{
  if (!is_initialized()||!array||code<=0||code>=quantity||!SDL_GetKeyboardFocus()) return 0;
  const Item &item=(*array)[code];
  if (item.device==dev_Kbd) return Kbd::live_scan(item.scan)||(item.parallel_scan&&Kbd::live_scan(item.parallel_scan,false));
  if (item.device==dev_Mouse&&item.scan>=1&&item.scan<=3)
    return (SDL_GetMouseState(NULL,NULL)&SDL_BUTTON(item.scan==2?SDL_BUTTON_MIDDLE:item.scan==3?SDL_BUTTON_RIGHT:SDL_BUTTON_LEFT))!=0;
  return 0;
}
