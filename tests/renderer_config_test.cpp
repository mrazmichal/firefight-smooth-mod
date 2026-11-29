#include "1sp_renderer_config.h"
using namespace RendererConfig;
int main() {
  if(resolve(nullptr,nullptr,false,false)!=Backend::cpu) return 1;
  if(resolve("gpu","CPU",false,false)!=Backend::cpu) return 2;
  if(resolve("auto",nullptr,false,false)!=Backend::cpu) return 3;
  if(resolve(nullptr,"GPU",false,false)!=Backend::native) return 4;
  if(resolve(nullptr,nullptr,true,false)!=Backend::parity) return 5;
  if(resolve(nullptr,nullptr,true,true)!=Backend::native) return 6;
  if(resolve(nullptr,"cpu",true,false)!=Backend::invalid) return 7;
  if(resolve("bad",nullptr,false,false)!=Backend::invalid) return 8;
  if(resolve("bad","cpu",false,false)!=Backend::cpu) return 9;
  if(resolve("gpu",nullptr,true,false)!=Backend::parity) return 10;
  if(resolve(nullptr,"",false,false)!=Backend::invalid) return 11;
  return 0;
}
