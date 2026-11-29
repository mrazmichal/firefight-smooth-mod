#include "1sp_flic_decode.h"
#include <array>
#include <algorithm>
#include <cstdlib>
#include <iostream>
using namespace ff_flic;
static void require(bool ok) { if(!ok) std::abort(); }
template<class F> static void rejects(F f) {
  try { f(); } catch(const std::runtime_error&) { return; }
  std::abort();
}
int main() {
  std::array<byte,768> pal{};
  const byte palette[]={1,0,2,1,252,128,4};
  decode_palette(palette,sizeof palette,pal.data(),true);
  require(pal[6]==63 && pal[7]==32 && pal[8]==1);
  decode_palette(palette,sizeof palette,pal.data(),false);
  require(pal[6]==252 && pal[7]==128 && pal[8]==4);
  const byte invalidPal[]={1,0,255,2,1,2,3,4,5,6};
  rejects([&]{decode_palette(invalidPal,sizeof invalidPal,pal.data(),false);});
  rejects([&]{decode_palette(palette,sizeof palette-1,pal.data(),false);});
  std::array<byte,8> pixels{};
  const byte brun[]={2,2,9,254,4,5};
  decode_brun(brun,sizeof brun,pixels.data(),4,1);
  require((pixels==std::array<byte,8>{9,9,4,5,0,0,0,0}));
  const byte wide[]={1,5,9};
  rejects([&]{decode_brun(wide,sizeof wide,pixels.data(),4,1);});
  rejects([&]{decode_brun(brun,sizeof brun-1,pixels.data(),4,1);});
  pixels.fill(0);
  const byte fli[]={1,0,1,0,2,1,254,7,0,1,8};
  decode_delta_fli(fli,sizeof fli,pixels.data(),4,2);
  require((pixels==std::array<byte,8>{0,0,0,0,0,7,7,8}));
  rejects([&]{decode_delta_fli(fli,sizeof fli,pixels.data(),4,1);});
  rejects([&]{decode_delta_fli(fli,sizeof fli-1,pixels.data(),4,2);});
  pixels.fill(0);
  const byte ss2[]={1,0,255,255,1,0,0,254,3,5};
  decode_delta_flc(ss2,sizeof ss2,pixels.data(),4,2);
  require((pixels==std::array<byte,8>{0,0,0,0,3,5,3,5}));
  const byte last[]={1,0,9,128,0,0};
  decode_delta_flc(last,sizeof last,pixels.data(),4,2);
  require(pixels[3]==9);
  const byte badSkip[]={1,0,253,255,0,0};
  rejects([&]{decode_delta_flc(badSkip,sizeof badSkip,pixels.data(),4,2);});
  const byte badRun[]={1,0,1,0,1,254,1,2};
  rejects([&]{decode_delta_flc(badRun,sizeof badRun,pixels.data(),4,2);});
  rejects([&]{decode_delta_flc(ss2,sizeof ss2-1,pixels.data(),4,2);});
  std::cout<<"FLC packet fixtures passed\n";
}
