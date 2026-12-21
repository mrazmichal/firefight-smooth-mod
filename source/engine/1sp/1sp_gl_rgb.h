// RGB raster backend, included inside the compositor's anonymous namespace.
// Reuses only its atlas/cache and ordered command ingress. No tile lists,
// destination snapshots or effect LUT uploads are needed.
struct RgbInstance {
  TileCommand cmd;
  float p[4], extra[4];
};
static_assert(sizeof(RgbInstance)==24*sizeof(int) && sizeof(float)==sizeof(int),
              "packed RGB instance vertex layout");
std::vector<RgbInstance> rgb_instances;
GLuint rgb_program=0,rgb_present_program=0,rgb_gamma_program=0,rgb_vao=0,rgb_buffer=0,rgb_palette_texture=0;
GLuint rgb_gamma_fbo=0,rgb_gamma_image=0;
int rgb_gamma_w=0,rgb_gamma_h=0;
bool rgb_gamma_neutral=true;
std::array<unsigned char,256*10*4> rgb_palette_bytes{};
int rgb_active_palette=0;
GLint rgb_view_loc=-1,rgb_active_palette_loc=-1,rgb_gamma_loc=-1;
GLint rgb_present_sharp_loc=-1;
bool rgb_palette_dirty=true;
std::array<float,64> rgb_gamma_curve=[] {
  std::array<float,64> c{}; for(int i=0;i<64;++i) c[i]=i*4/255.0f; return c;
}();

const char* rgb_vertex=R"GLSL(
layout(location=0) in ivec4 q;
layout(location=1) in ivec4 bounds;
layout(location=2) in ivec4 atlas;
layout(location=3) in ivec4 effect;
layout(location=4) in vec4 params;
layout(location=5) in vec4 extra;
uniform vec2 view;
flat out ivec4 vq, va, ve;
flat out vec4 vp, vx;
flat out ivec2 texelStep;
out vec2 texelUV;
void main(){
  vec2 k=vec2(float(gl_VertexID&1),float(gl_VertexID>>1));
  vec2 xy=mix(vec2(bounds.xy),vec2(bounds.zw),k);
  gl_Position=vec4(xy.x/view.x*2.0-1.0,1.0-xy.y/view.y*2.0,0,1);
  vq=q; va=atlas; ve=effect; vp=params; vx=extra;
  texelStep=ivec2(0);
  texelUV=vec2(0);
  if(atlas.z>0 && atlas.w>0){
    ivec2 e=abs(q.zw), n=atlas.zw;
    // Keep exact division for an integral fixed-point texel extent; compute
    // this once per vertex, not once per covered fragment.
    if(e.x>0 && e.x%n.x==0) texelStep.x=e.x/n.x;
    if(e.y>0 && e.y%n.y==0) texelStep.y=e.y/n.y;
    // Interpolate local texel coordinates over the clipped quad. Subtract
    // in fixed point first to avoid losing subpixel precision at large origins.
    ivec2 d=ivec2(xy)*65536-min(q.xy,q.xy+q.zw);
    texelUV=vec2(d)/vec2(max(e,ivec2(1)))*vec2(n);
  }
}
)GLSL";
const char* rgb_fragment=
"uniform usampler2DArray artwork;\n"
"uniform sampler2D colors;\n"
"uniform int activePalette;\n"
"uniform vec2 view;\n"
"flat in ivec4 vq,va,ve;\n"
"flat in vec4 vp,vx;\n"
"flat in ivec2 texelStep;\n"
"in vec2 texelUV;\n"
"out vec4 color;\n"
R"GLSL(
ivec2 center16(vec2 view){
  return ivec2(int(gl_FragCoord.x)*65536+32768,
    (int(view.y)-1-int(gl_FragCoord.y))*65536+32768);
}

void main(){
  int idx=ve.z;
  if(va.z>0){
    ivec2 d=center16(view)-min(vq.xy,vq.xy+vq.zw), e=abs(vq.zw);
    if(any(lessThan(d,ivec2(0)))||any(greaterThanEqual(d,e))) discard;
    // Coverage is still exact and half-open. Nearest sampling for arbitrary
    // scale uses the GPU's interpolated texel coordinates, not long division.
    ivec2 t=ivec2(floor(texelUV));
    if(texelStep.x>0) t.x=d.x/texelStep.x;
    if(texelStep.y>0) t.y=d.y/texelStep.y;
    t=clamp(t,ivec2(0),va.zw-1);
    if(vq.w<0) t.y=va.w-1-t.y;
    uvec2 v=texelFetch(artwork,ivec3(va.xy+t,ve.w),0).rg;
    if(ve.x==10 ? int(v.r)==ve.z : v.g==0u) discard;
    if(ve.x!=1) idx=int(v.r);
  }
  int kind=ve.y;
  if(kind==1){ color=vec4(vp.rgb,0); return; } // hardware destination multiply-add
  if(kind==2){ color=vec4(vp.rgb*vp.a,vp.a); return; } // constant tint or shadow
  vec3 c=texelFetch(colors,ivec2(clamp(idx,0,255),activePalette),0).rgb;
  if(kind==3) c=clamp(c*(1.0+vp.a),0.0,252.0/255.0);
  if(kind==4) c=mix(c,vp.rgb,vp.a);
  if(kind==5) {
    float t=pow(clamp(dot(c,vec3(255.0/756.0)),0.0,1.0),0.61);
    c=mix(vp.rgb,vx.rgb,t);
  }
  float a=kind==6?vp.a:1.0;
  color=vec4(c*a,a);
}
)GLSL";
// Sharp bilinear is equivalent to nearest enlargement by an integer factor
// followed by bilinear resampling, but folds both into a single RGB sample.
// A zero factor selects nearest for an integral scale or a shrinking axis.
const char* rgb_present_fragment=R"GLSL(
uniform highp sampler2D scene;
uniform vec2 sharpScale;
in vec2 uv;
out vec4 color;
void main(){
  vec2 coord=vec2(uv.x,1.0-uv.y);
  if(any(greaterThan(sharpScale,vec2(0.0)))){
    vec2 size=vec2(textureSize(scene,0));
    vec2 p=coord*size;
    vec2 edge=floor(p+0.5);
    vec2 sharp=edge+clamp((p-edge)*sharpScale,vec2(-0.5),vec2(0.5));
    vec2 nearest=floor(p)+0.5;
    coord=mix(nearest,sharp,greaterThan(sharpScale,vec2(0.0)))/size;
  }
  color=vec4(min(texture(scene,coord).rgb,vec3(252.0/255.0)),1);
}
)GLSL";

// Non-neutral gamma is evaluated once per scene texel, before enlargement.
// Both scene and corrected image have the same GL framebuffer orientation.
const char* rgb_gamma_fragment=R"GLSL(
uniform sampler2D scene;
uniform vec4 gammaCurve[16];
out vec4 color;
float tone(float v){
  float t=clamp(v*255.0/4.0,0.0,63.0);
  int a=int(t), b=min(63,a+1);
  return mix(gammaCurve[a/4][a%4],gammaCurve[b/4][b%4],fract(t));
}
void main(){
  vec3 c=texelFetch(scene,ivec2(gl_FragCoord.xy),0).rgb;
  color=vec4(tone(c.r),tone(c.g),tone(c.b),1);
}
)GLSL";

void rgb_discard(){rgb_instances.clear();rgb_pinned_pages.fill(false);}
bool rgb_batch_full(){return rgb_instances.size()>=tile_batch_limit;}
void rgb_reset(){
  if(context){
    if(rgb_program) gl.DeleteProgram(rgb_program);
    if(rgb_present_program) gl.DeleteProgram(rgb_present_program);
    if(rgb_gamma_program) gl.DeleteProgram(rgb_gamma_program);
    if(rgb_gamma_fbo) gl.DeleteFramebuffers(1,&rgb_gamma_fbo);
    if(rgb_gamma_image) gl.DeleteTextures(1,&rgb_gamma_image);
    if(rgb_buffer) gl.DeleteBuffers(1,&rgb_buffer);
    if(rgb_vao) gl.DeleteVertexArrays(1,&rgb_vao);
    if(rgb_palette_texture) gl.DeleteTextures(1,&rgb_palette_texture);
  }
  rgb_program=rgb_present_program=rgb_gamma_program=rgb_vao=rgb_buffer=rgb_palette_texture=0;
  rgb_gamma_fbo=rgb_gamma_image=0; rgb_gamma_w=rgb_gamma_h=0;
  rgb_palette_dirty=true; rgb_discard();
}
bool rgb_init(){
  if(rgb_program&&rgb_present_program&&rgb_gamma_program&&rgb_vao&&rgb_buffer&&rgb_palette_texture) return true;
  rgb_program=link_scene_program(rgb_vertex,rgb_fragment,nullptr);
  rgb_present_program=link_scene_program(vertex_src,rgb_present_fragment,nullptr);
  rgb_gamma_program=link_scene_program(vertex_src,rgb_gamma_fragment,nullptr);
  if(!rgb_program||!rgb_present_program||!rgb_gamma_program){rgb_reset();return false;}
  gl.GenVertexArrays(1,&rgb_vao);
  gl.GenBuffers(1,&rgb_buffer);
  // Enable/divisor state belongs to this dedicated VAO. Only buffer offsets
  // need to change between instanced batches on GL 3.3 / WebGL2.
  gl.BindVertexArray(rgb_vao);
  for(GLuint i=0;i<6;++i) {
    gl.EnableVertexAttribArray(i);
    gl.VertexAttribDivisor(i,1);
  }
  gl.BindVertexArray(vao);
  gl.ActiveTexture(GL_TEXTURE1);
  tile_texture(rgb_palette_texture,GL_RGBA8,256,10,GL_RGBA,GL_UNSIGNED_BYTE,rgb_palette_bytes.data());
  rgb_palette_dirty=false;
  gl.ActiveTexture(GL_TEXTURE0);
  rgb_view_loc=gl.GetUniformLocation(rgb_program,"view");
  rgb_active_palette_loc=gl.GetUniformLocation(rgb_program,"activePalette");
  rgb_gamma_loc=gl.GetUniformLocation(rgb_gamma_program,"gammaCurve[0]");
  gl.UseProgram(rgb_program);
  gl.Uniform1i(gl.GetUniformLocation(rgb_program,"artwork"),0);
  gl.Uniform1i(gl.GetUniformLocation(rgb_program,"colors"),1);
  gl.UseProgram(rgb_present_program);
  gl.Uniform1i(gl.GetUniformLocation(rgb_present_program,"scene"),0);
  rgb_present_sharp_loc=gl.GetUniformLocation(rgb_present_program,"sharpScale");
  gl.UseProgram(rgb_gamma_program);
  gl.Uniform1i(gl.GetUniformLocation(rgb_gamma_program,"scene"),0);
  gl.UseProgram(program);
  return gl.GetError()==GL_NO_ERROR && rgb_vao && rgb_buffer && rgb_palette_texture;
}
void rgb_clear(unsigned color){
  auto p=rgb_palette_bytes.data()+4*(rgb_active_palette*256+color);
  gl.Disable(GL_BLEND);
  gl.ClearColor(p[0]/255.0f,p[1]/255.0f,p[2]/255.0f,1);
  gl.Clear(GL_COLOR_BUFFER_BIT);
}
bool rgb_enqueue(const TileCommand& c,const ff_render::RgbEffect& effect,
                 const ff_gpu::SparseRect* regions=nullptr,unsigned region_count=0){
  RgbInstance r{}; r.cmd=c; r.cmd.effect[1]=0;
  // Emit each disjoint region for each original blend pass. No region may
  // change the original q/atlas, and no new atlas allocation occurs here.
  auto emit=[&]() {
    const unsigned count=regions?region_count:1;
    for(unsigned i=0;i<count;++i) {
      if(rgb_instances.size()>=tile_batch_limit) tile_flush();
      if(regions) std::copy_n(regions[i].data(),4,r.cmd.bounds);
      rgb_instances.push_back(r);
      if(c.atlas[2]>0) rgb_pinned_pages[c.effect[3]]=true;
    }
  };
  const int mode=c.effect[0];
  using K=ff_render::RgbEffectKind;
  if(mode==5||mode==6){
    if(effect.kind!=K::transparency) return false;
    r.cmd.effect[1]=6; r.p[3]=std::clamp(effect.power,0.0f,1.0f);
  } else if(mode==2||mode==3){
    if(effect.kind==K::brightness){
      if(mode==2){r.cmd.effect[1]=3;r.p[3]=effect.power;}
      else if(effect.power<=0){r.cmd.effect[1]=2;r.p[3]=std::clamp(-effect.power,0.0f,1.0f);}
      else {
        r.cmd.effect[1]=1;
        float multiplier=1+effect.power;
        while(multiplier>2.0f){
          r.p[0]=r.p[1]=r.p[2]=1; emit(); multiplier*=0.5f;
        }
        r.p[0]=r.p[1]=r.p[2]=multiplier-1;
      }
    } else if(effect.kind==K::tint){
      r.cmd.effect[1]=mode==2?4:2;
      r.p[0]=effect.r;r.p[1]=effect.g;r.p[2]=effect.b;
      r.p[3]=std::clamp(effect.power,0.0f,1.0f);
    } else if(effect.kind==K::gradient&&mode==2){
      r.cmd.effect[1]=5;r.p[0]=effect.r;r.p[1]=effect.g;r.p[2]=effect.b;
      r.extra[0]=effect.r2;r.extra[1]=effect.g2;r.extra[2]=effect.b2;
    } else {
      snprintf(error_text,sizeof(error_text),"unsupported RGB effect mode %d kind %d",mode,int(effect.kind));
      return false;
    }
  } else if(mode!=0&&mode!=1&&mode!=10) return false;
  emit();
  return true;
}
// All commands have clipped, half-open destination pixel bounds. RGB
// effects read only the pixel they cover (including approximated sampled
// effects), so disjoint rectangles imply independent framebuffer writes.
bool rgb_bounds_overlap(const RgbInstance& a,const RgbInstance& b){
  const int* x=a.cmd.bounds;
  const int* y=b.cmd.bounds;
  return x[0]<y[2] && y[0]<x[2] && x[1]<y[3] && y[1]<x[3];
}
bool rgb_is_bright(const RgbInstance& i){return i.cmd.effect[1]==1;}

// Try to join a preceding brightness run by moving a light left across
// ordinary commands, but only across disjoint bounds. Never cross another
// light, even if it is disjoint: retain the order within each blend mode
// (including multi-instance brightness and RGBA8 rounding).
// The bounded search keeps CPU work linear with a small constant and avoids
// touching the common all-alpha or already-batched path. Only rotate if an
// earlier brightness run is actually reached, so no extra batches are made.
// This operates within a single flush; palette changes, clears, captures,
// atlas eviction and all other flush boundaries remain ordering barriers.
void rgb_group_disjoint_lights(){
  constexpr size_t lookback=32;
  for(size_t i=1;i<rgb_instances.size();++i){
    if(!rgb_is_bright(rgb_instances[i]) || rgb_is_bright(rgb_instances[i-1])) continue;
    const auto& light=rgb_instances[i];
    size_t pos=i;
    size_t checked=0;
    while(pos>0 && checked<lookback){
      const auto& previous=rgb_instances[pos-1];
      if(rgb_is_bright(previous)){
        // Rotate [ordinary commands..., light] to [light, ordinary commands...].
        // All crossed commands have been checked, not just the nearest one.
        std::rotate(rgb_instances.begin()+pos,rgb_instances.begin()+i,
                    rgb_instances.begin()+i+1);
        break;
      }
      if(rgb_bounds_overlap(light,previous)) break;
      --pos;
      ++checked;
    }
  }
}

// Split GPU queries are enabled only by profile=split, never nested in
// the whole-frame query. The guard closes on early returns as well.
struct RgbProfileQuery {
  explicit RgbProfileQuery(int kind){profile_tile_begin(kind);}
  ~RgbProfileQuery(){profile_tile_end();}
};
void rgb_flush(){
  if(!context||!scene_active){
    rgb_discard();tile_queue.clear();tile_initial_index=-1;tile_refs=0;return;
  }
  if(tile_initial_index<0 && rgb_instances.empty()) return;
  VdGlCpuScope profile(VdGlCpuPhase::rgbFlush);
  RgbProfileQuery query(2);
  if(tile_initial_index>=0) rgb_clear(unsigned(tile_initial_index));
  tile_initial_index=-1;
  if(rgb_instances.empty()){rgb_discard();tile_queue.clear();tile_refs=0;return;}
  rgb_group_disjoint_lights();
  if(profile_frame.active) {
    profile_frame.rgbInstances+=rgb_instances.size();
    profile_frame.rgbInstanceBytes+=rgb_instances.size()*sizeof(RgbInstance);
    for(const auto& instance:rgb_instances) {
      const auto* b=instance.cmd.bounds;
      profile_frame.rgbCoveredPixels+=uint64_t(b[2]-b[0])*(b[3]-b[1]);
    }
  }
  gl.Disable(GL_SCISSOR_TEST);
  gl.Enable(GL_BLEND);gl.BlendEquation(GL_FUNC_ADD);
  gl.UseProgram(rgb_program);
  gl.Uniform2f(rgb_view_loc,float(scene_w),float(scene_h));
  gl.Uniform1i(rgb_active_palette_loc,rgb_active_palette);
  gl.ActiveTexture(GL_TEXTURE1);gl.BindTexture(GL_TEXTURE_2D,rgb_palette_texture);
  if(rgb_palette_dirty){
    gl.TexSubImage2D(GL_TEXTURE_2D,0,0,0,256,10,GL_RGBA,GL_UNSIGNED_BYTE,rgb_palette_bytes.data());
    rgb_palette_dirty=false;
  }
  gl.ActiveTexture(GL_TEXTURE0);gl.BindTexture(GL_TEXTURE_2D_ARRAY,tile_atlas);
  gl.BindVertexArray(rgb_vao);gl.BindBuffer(GL_ARRAY_BUFFER,rgb_buffer);
  gl.BufferData(GL_ARRAY_BUFFER,GLsizeiptr(rgb_instances.size()*sizeof(RgbInstance)),rgb_instances.data(),GL_STREAM_DRAW);
  size_t first=0;
  while(first<rgb_instances.size()){
    bool bright=rgb_is_bright(rgb_instances[first]);
    size_t end=first+1;
    while(end<rgb_instances.size()&&rgb_is_bright(rgb_instances[end])==bright)++end;
    gl.BlendFuncSeparate(bright?GL_DST_COLOR:GL_ONE,bright?GL_ONE:GL_ONE_MINUS_SRC_ALPHA,
                         GL_ZERO,GL_ONE);
    size_t offset=first*sizeof(RgbInstance);
    for(GLuint i=0;i<6;++i){
      const void* ptr=reinterpret_cast<const void*>(offset+i*4*sizeof(int));
      if(i<4)gl.VertexAttribIPointer(i,4,GL_INT,sizeof(RgbInstance),ptr);
      else gl.VertexAttribPointer(i,4,GL_FLOAT,GL_FALSE,sizeof(RgbInstance),ptr);
    }
    gl.DrawArraysInstanced(GL_TRIANGLE_STRIP,0,4,GLsizei(end-first));
    ++performance.scene_draws;
    first=end;
  }
  gl.BindBuffer(GL_ARRAY_BUFFER,0);gl.BindVertexArray(vao);
  gl.Disable(GL_BLEND);
  gl.BindTexture(GL_TEXTURE_2D_ARRAY,0);
  gl.ActiveTexture(GL_TEXTURE1);gl.BindTexture(GL_TEXTURE_2D,palette);
  gl.ActiveTexture(GL_TEXTURE0);gl.BindTexture(GL_TEXTURE_2D,image);
  gl.UseProgram(program);
  rgb_discard();tile_queue.clear();tile_refs=0;
}
// Allocate only when a non-neutral gamma curve is actually used.
// Resizing or context recovery rebuilds the scene-sized correction target.
bool rgb_gamma_target(){
  if(rgb_gamma_fbo && rgb_gamma_image && rgb_gamma_w==scene_w && rgb_gamma_h==scene_h) return true;
  if(!rgb_gamma_fbo) gl.GenFramebuffers(1,&rgb_gamma_fbo);
  gl.ActiveTexture(GL_TEXTURE0);
  tile_texture(rgb_gamma_image,GL_RGBA8,scene_w,scene_h,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
  gl.BindFramebuffer(GL_FRAMEBUFFER,rgb_gamma_fbo);
  gl.FramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,rgb_gamma_image,0);
  const bool ok=rgb_gamma_fbo && rgb_gamma_image &&
    gl.CheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
  gl.BindFramebuffer(GL_FRAMEBUFFER,0);
  if(!ok || gl.GetError()!=GL_NO_ERROR) return false;
  rgb_gamma_w=scene_w; rgb_gamma_h=scene_h;
  return true;
}
int rgb_present(int out_w,int out_h,int x,int y,int w,int h){
  if(!context||!scene_fbo||scene_active||out_w<=0||out_h<=0||w<=0||h<=0) return 0;
  if(!rgb_init()) return 0;
  VdGlCpuScope profile(VdGlCpuPhase::rgbPresent);
  RgbProfileQuery query(3);
  gl.Disable(GL_BLEND);
  gl.Disable(GL_SCISSOR_TEST);
  gl.BindVertexArray(vao);
  gl.ActiveTexture(GL_TEXTURE0);
  GLuint source=scene_image;
  if(!rgb_gamma_neutral){
    if(!rgb_gamma_target()) return 0;
    gl.BindFramebuffer(GL_FRAMEBUFFER,rgb_gamma_fbo);
    gl.Viewport(0,0,scene_w,scene_h);
    gl.UseProgram(rgb_gamma_program);
    gl.BindTexture(GL_TEXTURE_2D,scene_image);
    gl.Uniform4fv(rgb_gamma_loc,16,rgb_gamma_curve.data());
    gl.DrawArrays(GL_TRIANGLE_STRIP,0,4);++performance.present_draws;
    source=rgb_gamma_image;
  }
  gl.BindFramebuffer(GL_FRAMEBUFFER,0);
  // Only clear when there are letterbox bars; the opaque quad covers the
  // whole output otherwise.
  if(x!=0||y!=0||w!=out_w||h!=out_h){
    gl.Viewport(0,0,out_w,out_h);
    gl.ClearColor(0,0,0,1);gl.Clear(GL_COLOR_BUFFER_BIT);
  }
  gl.Viewport(x,out_h-y-h,w,h);gl.UseProgram(rgb_present_program);
  gl.BindTexture(GL_TEXTURE_2D,source);
  // Only fractional enlargement needs filtering. Restore the source's nearest
  // state after this draw; neither the artwork atlas nor gamma pass is changed.
  const auto sharp_factor=[](int dst,int src){
    return dst>src && dst%src!=0 ? float(1+(dst-1)/src) : 0.0f;
  };
  const float sharp_x=sharp_factor(w,scene_w),sharp_y=sharp_factor(h,scene_h);
  const bool linear=sharp_x>0.0f || sharp_y>0.0f;
  gl.Uniform2f(rgb_present_sharp_loc,sharp_x,sharp_y);
  if(linear){
    gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
  }
  gl.DrawArrays(GL_TRIANGLE_STRIP,0,4);++performance.present_draws;
  if(linear){
    gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  }
  gl.BindTexture(GL_TEXTURE_2D,image);gl.UseProgram(program);
  return scene_gl_commands_queued();
}
bool rgb_read(std::vector<unsigned char>& bytes,int w,int h){
  if(!context||!scene_fbo||w!=scene_w||h!=scene_h)return false;
  if(scene_active)tile_flush();
  bytes.resize(size_t(w)*h*4);
  gl.BindFramebuffer(GL_FRAMEBUFFER,scene_fbo);
  gl.PixelStorei(GL_PACK_ALIGNMENT,1);
  gl.ReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,bytes.data());
  gl.PixelStorei(GL_PACK_ALIGNMENT,4);
  gl.BindFramebuffer(GL_FRAMEBUFFER,scene_active?scene_fbo:0);
  ++frame_transfers.scene_readbacks;frame_transfers.readback_pixels+=std::uint64_t(w)*h;
  return gl.GetError()==GL_NO_ERROR;
}
int rgb_read_indices(unsigned char* out,int w,int h){
  // Legacy diagnostics only: RGB blending is not invertible to indices.
  std::vector<unsigned char> bytes;
  if(!rgb_read(bytes,w,h))return 0;
  const auto* pal=rgb_palette_bytes.data()+rgb_active_palette*256*4;
  for(int y=0;y<h;++y)for(int x=0;x<w;++x){
    auto p=bytes.data()+4*(size_t(h-1-y)*w+x);int best=0,dist=1000000;
    for(int i=0;i<256;++i){
      int r=int(p[0])-pal[4*i],g=int(p[1])-pal[4*i+1],b=int(p[2])-pal[4*i+2];
      int d=r*r+g*g+b*b;if(d<dist){best=i;dist=d;}
    }
    out[size_t(y)*w+x]=static_cast<unsigned char>(best);
  }
  return 1;
}
