#include "1sp_renderer_config.h"
#include <initializer_list>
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
  if(resolve("gpu",nullptr,false,false,true)!=Backend::cpu) return 12;
  if(resolve(nullptr,"gpu",false,false,true)!=Backend::invalid) return 13;
  if(resolve(nullptr,nullptr,true,false,true)!=Backend::invalid) return 14;
  if(resolve(nullptr,nullptr,false,true,true)!=Backend::invalid) return 15;
  if(resolve("gpu","auto",false,false,true)!=Backend::cpu) return 16;
  if(resolve("gpu","cpu",false,false,true)!=Backend::cpu) return 17;
  for(int mode=-1;mode<=3;++mode) for(int smooth=0;smooth<=2;++smooth)
    for(bool validated : {false,true}) for(bool headless : {false,true}) {
      const auto actual=prediction(mode,smooth,validated,headless);
      const auto expected=(mode!=1&&mode!=2)?Prediction::interpolation:
        (smooth!=2||headless)?Prediction::incompatible:
        mode==1?Prediction::linear:
        validated?Prediction::enabled:Prediction::pending_validation;
      if(actual!=expected) return 18;
    }
  for(int request=-1;request<=2;++request)
    for(auto backend:{Backend::cpu,Backend::parity,Backend::native,Backend::invalid})
      for(bool headless:{false,true}) {
        const auto expected=request==0?NativeCpu::disabled:
          request==1 && backend==Backend::cpu && !headless?NativeCpu::enabled:NativeCpu::invalid;
        if(native_cpu(request,backend,headless)!=expected) return 19;
      }
  for(auto backend:{Backend::cpu,Backend::parity,Backend::native,Backend::invalid})
    for(bool headless:{false,true}) {
      if(native_cpu_option(nullptr,backend,headless)!=NativeCpu::disabled ||
         native_cpu_option("0",backend,headless)!=NativeCpu::disabled ||
         native_cpu_option("1",backend,headless)!=native_cpu(1,backend,headless)) return 20;
      for(const char* bad:{"","yes","false","2","-1","1junk","01"," 1","1 "})
        if(native_cpu_option(bad,backend,headless)!=NativeCpu::invalid) return 21;
    }
  return 0;
}
