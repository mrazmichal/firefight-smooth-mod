#include "pilot_progress.h"
#include <algorithm>
#include <cstdlib>
#include <iostream>
struct Record {
  int csum=42,version=6,curr_level=12,skill=1;
  int level_status[30],secrets[30],secrets_num[30],kills[30],kills_num[30],time[30],user_data[11];
  int sysset_data[4]={1,2,3,4};
  char chat_text[8]="hello";
};
static void check(bool b) {if(!b) std::exit(1);}
template<int N> void fill(int (&a)[N]) {std::fill(a,a+N,123);}
template<int N> void zero(const int (&a)[N]) {for(int v:a) check(v==0);}
int main() {
  Record r;
  fill(r.level_status);fill(r.secrets);fill(r.secrets_num);fill(r.kills);
  fill(r.kills_num);fill(r.time);fill(r.user_data);
  const int ammo[6]={60,3,4,0,0,0};
  FFProgress::reset(r,ammo,1,6);
  check(r.curr_level==0&&r.skill==1&&r.version==6);
  zero(r.level_status);zero(r.secrets);zero(r.secrets_num);
  zero(r.kills);zero(r.kills_num);zero(r.time);
  for(int i=0;i<11;++i) check(r.user_data[i]==(i>=1&&i<=6?ammo[i-1]:0));
  for(int i=0;i<4;++i) check(r.sysset_data[i]==i+1);
  check(r.chat_text[0]=='h'&&r.csum==42);
  FFProgress::reset(r,ammo,1,6);
  check(r.user_data[1]==60&&r.user_data[10]==0);
  std::cout<<"pilot progress reset: OK\n";
}
