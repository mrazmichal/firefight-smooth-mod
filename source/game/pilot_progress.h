#ifndef FF_PILOT_PROGRESS_H
#define FF_PILOT_PROGRESS_H
namespace FFProgress {
// Reset only the campaign fields; keep profile version, difficulty,
// chat text and settings. The existing writer recomputes the checksum.
template<class Record,class Ammo>
void reset(Record& data,const Ammo& starting_ammo,int first,int count)
{
  data.curr_level=0;
  for(auto& n:data.level_status) n=0;
  for(auto& n:data.secrets) n=0;
  for(auto& n:data.secrets_num) n=0;
  for(auto& n:data.kills) n=0;
  for(auto& n:data.kills_num) n=0;
  for(auto& n:data.time) n=0;
  for(auto& n:data.user_data) n=0;
  for(int i=0;i<count;++i) data.user_data[first+i]=static_cast<int>(starting_ammo[i]);
}
}
#endif
