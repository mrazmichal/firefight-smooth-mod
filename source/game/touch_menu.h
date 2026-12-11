#ifndef FF_TOUCH_MENU_H
#define FF_TOUCH_MENU_H
#ifdef FF_BROWSER
struct TouchMenuEvent {int kind,x,y,dy;};
bool touch_menu_read(TouchMenuEvent &e);
void touch_mission_list(bool open);
int touch_reset_progress_state();
void touch_reset_progress_result(int ok);
void touch_network_list(int x,int y,int w,int rowH,int count,int current,bool ready);
struct TouchMissionScope {
  TouchMissionScope(){touch_mission_list(true);}
  ~TouchMissionScope(){touch_mission_list(false);}
};
struct TouchNetworkScope {
  ~TouchNetworkScope(){touch_network_list(0,0,0,0,-1,0,false);}
};
#endif
#endif
