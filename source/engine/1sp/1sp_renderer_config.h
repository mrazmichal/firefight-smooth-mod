#pragma once
namespace RendererConfig {
enum class Mode { cpu, gpu, automatic, invalid };
inline bool equal(const char* a,const char* b) {
  if(!a||!b) return false;
  while(*a&&*b) {
    char x=*a++,y=*b++;
    if(x>='A'&&x<='Z') x+='a'-'A';
    if(y>='A'&&y<='Z') y+='a'-'A';
    if(x!=y) return false;
  }
  return *a==*b;
}
inline Mode parse(const char* value) {
  if(equal(value,"cpu")) return Mode::cpu;
  if(equal(value,"gpu")) return Mode::gpu;
  if(equal(value,"auto")) return Mode::automatic;
  return Mode::invalid;
}
// Presentation is independent of renderer selection. The existing smooth
// setting remains authoritative; prediction requires explicit opt-in.
enum class Prediction { interpolation, linear, pending_validation, enabled, incompatible };
inline Prediction prediction(int presentation,int smooth,bool validated,bool headless=false) {
  if(presentation!=1 && presentation!=2) return Prediction::interpolation;
  if(smooth!=2 || headless) return Prediction::incompatible;
  if(presentation==1) return Prediction::linear;
  return validated?Prediction::enabled:Prediction::pending_validation;
}
enum class Backend { cpu, parity, native, invalid };
enum class NativeCpu { disabled, enabled, invalid };
inline NativeCpu native_cpu(int requested,Backend backend,bool headless) {
  if(requested==0) return NativeCpu::disabled;
  if(requested!=1 || backend!=Backend::cpu || headless) return NativeCpu::invalid;
  return NativeCpu::enabled;
}
// Reject malformed explicit values rather than silently treating them as zero.
inline NativeCpu native_cpu_option(const char* requested,Backend backend,bool headless) {
  if(!requested || equal(requested,"0")) return NativeCpu::disabled;
  if(!equal(requested,"1")) return NativeCpu::invalid;
  return native_cpu(1,backend,headless);
}
// Explicit CLI selection takes precedence over preferences. Legacy GPU flags
// remain independent diagnostics; conflicting explicit CPU requests fail.
// Auto deliberately remains CPU until native acceptance is established.
inline Backend resolve(const char* saved,const char* cli,bool parity,bool native,bool headless=false) {
  const auto mode=parse(cli?cli:saved?saved:"cpu");
  if(mode==Mode::invalid || (cli&&mode==Mode::cpu&&(parity||native)))
    return Backend::invalid;
  // A saved graphical preference must not prevent reference/headless runs.
  // Explicit GPU requests, however, cannot be satisfied without a drawable.
  if(headless) return (parity||native||(cli&&mode==Mode::gpu))?Backend::invalid:Backend::cpu;
  if(native) return Backend::native;
  if(parity) return Backend::parity;
  return mode==Mode::gpu?Backend::native:Backend::cpu;
}
}
