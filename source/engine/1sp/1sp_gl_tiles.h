// Ordered indexed tile compositor. Included by 1sp_gl.cpp.
// GL 3.3 / ES 3.0 only; no compute, image stores or framebuffer feedback.
namespace {
constexpr int tile_size=16, tile_data_width=1024, tile_batch_limit=65536;
constexpr size_t tile_ref_limit=1024*1024;
constexpr int tile_sampled_depth=16, tile_sampled_mode=9;
struct TileCommand {
  int q[4];      // exact 16.16 origin, signed extent
  int bounds[4]; // clipped half-open pixel bounds
  int atlas[4];  // artwork rect, or sampled source x,y,0,dependency depth
  int effect[4]; // mode, LUT base row, color, atlas page or dependency ID
};
static_assert(sizeof(TileCommand)==16*sizeof(int),"packed RGBA32I data");
struct TileAsset {
  uint64_t revision; int x,y,w,h,page; uint32_t covered=0;
  ff_gpu::SparsePlan sparse{};
};
uint32_t profile_count_coverage(const unsigned char* pixels,int w,int h) {
  uint32_t n=0;
  for(size_t i=0;i<size_t(w)*h;++i) n+=pixels[2*i+1]!=0;
  return n;
}
std::unordered_map<uint64_t,TileAsset> tile_assets;
// Exact raw index/coverage key (dimensions included), sharing the existing atlas.
std::unordered_map<std::string,TileAsset> tile_raw_assets;
std::unordered_map<uint64_t,int> tile_luts; // immutable version token
std::unordered_map<std::string,ff_render::LutHandle> tile_anonymous_luts;
std::vector<TileCommand> tile_queue;
GLuint tile_program=0,tile_atlas=0,tile_lut=0,tile_data=0,tile_headers=0,tile_ids=0;
constexpr int tile_atlas_size=2048,tile_atlas_pages=10;
std::array<bool,tile_atlas_pages> rgb_pinned_pages{};
int tile_lut_rows=0,tile_next_lut=0;
std::array<ff_gpu::Skyline,tile_atlas_pages> tile_packers;
std::array<uint64_t,tile_atlas_pages> tile_last_use{};
uint64_t tile_use_clock=0;
void tile_clear_atlas() {
  tile_assets.clear(); tile_raw_assets.clear();
  for(auto& p:tile_packers) p.reset();
  tile_last_use.fill(0); tile_use_clock=0;
}
size_t tile_refs=0;
bool tile_enabled=true,tile_unavailable=false;
bool tile_has_copies=false;
// Conservative stack bound per tile, updated in original command order.
// An overestimate may force a batch split, never a wrong pixel.
std::vector<unsigned char> tile_depths;
int tile_max_depth=0;
void tile_reset_dependencies() {
  tile_has_copies=false; tile_max_depth=0; tile_depths.clear();
}
int tile_source_depth(int x0,int y0,int x1,int y1) {
  if(tile_depths.empty()) return 0;
  const int nx=(scene_w+tile_size-1)/tile_size;
  int depth=0;
  for(int y=y0/tile_size;y<=(y1-1)/tile_size;++y)
    for(int x=x0/tile_size;x<=(x1-1)/tile_size;++x)
      depth=std::max(depth,int(tile_depths[size_t(y)*nx+x]));
  return depth;
}
void tile_record_depth(const TileCommand& c,int depth) {
  const int nx=(scene_w+tile_size-1)/tile_size, ny=(scene_h+tile_size-1)/tile_size;
  if(tile_depths.empty()) tile_depths.resize(size_t(nx)*ny,0);
  depth=std::min(depth,tile_sampled_depth+1);
  tile_max_depth=std::max(tile_max_depth,depth);
  for(int y=c.bounds[1]/tile_size;y<=(c.bounds[3]-1)/tile_size;++y)
    for(int x=c.bounds[0]/tile_size;x<=(c.bounds[2]-1)/tile_size;++x) {
      auto& v=tile_depths[size_t(y)*nx+x];
      v=std::max(v,static_cast<unsigned char>(depth));
    }
}
const char* tile_fragment =
  "uniform isampler2D spriteData;\n"
  "uniform usampler2D headers, ids, tables, previous;\n"
  "uniform usampler2DArray artwork;\n"
  "uniform vec2 view;\n"
  "uniform int initialIndex, hasCopies;\n"
  FF_TEXEL_FN
  "layout(location=0) out uint index_out;\n"
  "ivec2 addr(int i) { return ivec2(i%1024,i/1024); }\n"
  "ivec4 field(int id,int k) { return texelFetch(spriteData,addr(id*4+k),0); }\n"
  "int instanceAt(int i) { return int(texelFetch(ids,addr(i),0).r); }\n"
  "bool sampleSprite(int id,ivec2 p,ivec2 c,out int s) {\n"
  "  ivec4 b=field(id,1);\n"
  "  if(any(lessThan(p,b.xy))||any(greaterThanEqual(p,b.zw))) return false;\n"
  "  ivec4 q=field(id,0), a=field(id,2);\n"
  "  if(a.z==0 || field(id,3).x==4) { s=0; return true; }\n"
  "  ivec2 d=c-min(q.xy,q.xy+q.zw), e=abs(q.zw);\n"
  "  if(any(lessThan(d,ivec2(0)))||any(greaterThanEqual(d,e))) return false;\n"
  "  ivec2 t=ivec2(texel_index(d.x,a.z,e.x),texel_index(d.y,a.w,e.y));\n"
  "  if(q.w<0) t.y=a.w-1-t.y;\n"
  "  uvec2 v=texelFetch(artwork,ivec3(a.xy+t,field(id,3).w),0).rg; s=int(v.r);\n"
  "  ivec4 f=field(id,3);\n"
  "  return f.x==10 ? s!=f.z : v.g!=0u;\n"
  "}\n"
  "uint applyEffect(ivec4 f,int s,uint d) {\n"
  "  if(f.x==0 || f.x==10) return uint(s); if(f.x==1) return uint(f.z);\n"
  "  if(f.x==2) return texelFetch(tables,ivec2(s,f.y),0).r;\n"
  "  if(f.x==3) return texelFetch(tables,ivec2(int(d),f.y),0).r;\n"
  "  if(f.x==5) return texelFetch(tables,ivec2(int(d),f.y+s),0).r;\n"
  "  return texelFetch(tables,ivec2(s,f.y+int(d)),0).r;\n"
  "}\n"
  "uint previousColor(ivec2 p) {\n"
  "  if(initialIndex>=0) return uint(initialIndex);\n"
  "  return texelFetch(previous,ivec2(p.x,int(view.y)-1-p.y),0).r;\n"
  "}\n"
  // Sampled operations overwrite their destination with LUT[source]. The
  // CPU links each one to the last earlier sampled command covering its
  // source. Replay the intervening ordinary commands at that source, in
  // order, using the parent's scalar result (or the pre-batch image).
  // No GLSL recursion, framebuffer feedback, or inter-fragment dependency.
  "uint sampledColor(int id) {\n"
  "  int chain[16]; int count=0;\n"
  "  for(int k=0;k<16 && id>=0;++k) { chain[count++]=id; id=field(id,3).w; }\n"
  "  uint d=0u;\n"
  "  for(int k=count-1;k>=0;--k) {\n"
  "    int current=chain[k]; ivec4 f=field(current,3);\n"
  "    ivec2 p=field(current,2).xy, c=p*65536+ivec2(32768);\n"
  "    uvec2 h=texelFetch(headers,p>>4,0).rg;\n"
  "    int first=int(h.x), last=first+int(h.y), lower=f.w;\n"
  // Skip the prefix that the parent already replaced. Lists are sorted by ID.
  "    while(first<last) { int mid=first+(last-first)/2; if(instanceAt(mid)<=lower) first=mid+1; else last=mid; }\n"
  "    last=int(h.x)+int(h.y); bool hit=lower>=0;\n"
  "    for(int i=first;i<last;++i) {\n"
  "      int j=instanceAt(i),s; if(j>=current) break;\n"
  "      if(!sampleSprite(j,p,c,s)) continue;\n"
  "      ivec4 op=field(j,3);\n"
  "      if(!hit && (op.x==3 || op.x==5 || op.x==6)) d=previousColor(p);\n"
  "      d=applyEffect(op,s,d); hit=true;\n"
  "    }\n"
  "    if(!hit) d=previousColor(p);\n"
  "    d=texelFetch(tables,ivec2(int(d),f.y),0).r;\n"
  "  }\n"
  "  return d;\n"
  "}\n"
  // Ordered prefix evaluation for batches with spatial copies. CPU bounds
  // the depth to 16. The normal sprite/sampled-only loop stays unchanged.
  "uint colorBefore(ivec2 p,int limit) {\n"
  "  ivec4 saved[16]; ivec4 state[16];\n"
  "  int depth=0;\n"
  "  uvec2 h=texelFetch(headers,p>>4,0).rg;\n"
  "  int cursor=int(h.x), last=cursor+int(h.y);\n"
  "  uint d=previousColor(p);\n"
  "  for(;;) {\n"
  "    if(cursor<last) {\n"
  "      int id=instanceAt(cursor++);\n"
  "      if(id<limit) {\n"
  "        int s;\n"
  "        if(!sampleSprite(id,p,p*65536+ivec2(32768),s)) continue;\n"
  "        ivec4 f=field(id,3);\n"
  "        if(f.x!=4 && f.x!=9) { d=applyEffect(f,s,d); continue; }\n"
  "        ivec4 a=field(id,2), b=field(id,1);\n"
  "        ivec2 source=f.x==9?a.xy:a.xy+ivec2((p.x-b.x)*a.z,p.y-b.y);\n"
  "        if(f.x==9 && all(equal(p,source))) {\n"
  "          d=texelFetch(tables,ivec2(int(d),f.y),0).r; continue;\n"
  "        }\n"
  "        saved[depth]=ivec4(p,cursor,last);\n"
  "        state[depth]=ivec4(limit,int(d),f.x,f.x==9?f.y:f.z);\n"
  "        ++depth;\n"
  "        p=source; limit=f.x==9?id:f.w;\n"
  "        h=texelFetch(headers,p>>4,0).rg;\n"
  "        cursor=int(h.x); last=cursor+int(h.y); d=previousColor(p);\n"
  "        continue;\n"
  "      }\n"
  "    }\n"
  "    if(depth==0) return d;\n"
  "    --depth;\n"
  "    uint source=d;\n"
  "    ivec4 r=saved[depth], f=state[depth];\n"
  "    p=r.xy; cursor=r.z; last=r.w; limit=f.x; d=uint(f.y);\n"
  "    if(f.z==9) d=texelFetch(tables,ivec2(int(source),f.w),0).r;\n"
  "    else if(int(source)!=f.w) d=source;\n"
  "  }\n"
  "}\n"
  "void main() {\n"
  "  ivec2 c=center16(view), p=c>>16;\n"
  "  uvec2 h=texelFetch(headers,p>>4,0).rg;\n"
  "  int first=int(h.x), last=first+int(h.y);\n"
  "  uint d=0u; bool hit=false;\n"
  // Walk each tile exactly once, in original draw order. Only the first
  // covered dependent operation needs the pre-batch destination; opaque
  // operations initialize d themselves. Empty pixels keep the existing scene.
  "  for(int i=first;i<last;++i) {\n"
  "    int id=instanceAt(i),s; if(!sampleSprite(id,p,c,s)) continue;\n"
  "    ivec4 f=field(id,3);\n"
  "    if(f.x==4) {\n"
  "      ivec4 a=field(id,2), b=field(id,1);\n"
  "      uint source=colorBefore(a.xy+ivec2((p.x-b.x)*a.z,p.y-b.y),f.w);\n"
  "      if(int(source)==f.z) continue;\n"
  "      d=source;\n"
  "    } else if(f.x==9) {\n"
  "      if(all(equal(field(id,2).xy,p))) {\n"
  "        if(!hit) d=previousColor(p);\n"
  "        d=texelFetch(tables,ivec2(int(d),f.y),0).r;\n"
  "      } else if(hasCopies!=0) {\n"
  "        uint source=colorBefore(field(id,2).xy,id);\n"
  "        d=texelFetch(tables,ivec2(int(source),f.y),0).r;\n"
  "      } else d=sampledColor(id);\n"
  "    } else {\n"
  "      if(!hit && (f.x==3 || f.x==5 || f.x==6)) d=previousColor(p);\n"
  "      d=applyEffect(f,s,d);\n"
  "    }\n"
  "    hit=true;\n"
  "  }\n"
  "  if(!hit) { if(initialIndex<0) discard; d=uint(initialIndex); }\n"
  "  index_out=d;\n"
  "}\n";

void tile_texture(GLuint& t,GLenum internal,int w,int h,GLenum format,GLenum type,const void* bytes) {
  if(!t) gl.GenTextures(1,&t);
  gl.BindTexture(GL_TEXTURE_2D,t);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
  gl.TexImage2D(GL_TEXTURE_2D,0,internal,w,h,0,format,type,bytes);
}
void rgb_reset();
bool rgb_init();
void rgb_discard();
void tile_reset() {
  rgb_reset();
  if(context && gl.DeleteTextures) {
    GLuint names[]={tile_atlas,tile_lut,tile_data,tile_headers,tile_ids};
    gl.DeleteTextures(5,names);
    if(tile_program) gl.DeleteProgram(tile_program);
  }
  tile_atlas=tile_lut=tile_data=tile_headers=tile_ids=tile_program=0;
  tile_lut_rows=tile_next_lut=0;
  tile_refs=0; tile_queue.clear(); tile_clear_atlas(); tile_luts.clear(); tile_anonymous_luts.clear(); tile_reset_dependencies(); tile_initial_index=-1;
  tile_unavailable=false;
}
bool tile_init() {
  if(tile_unavailable || !context || scene_w>8192 || scene_h>8192) return false;
  if(rgb_enabled ? tile_atlas!=0 : tile_program!=0) return true;
  GLint max_size=0,layers=0;
  gl.GetIntegerv(GL_MAX_TEXTURE_SIZE,&max_size);
  gl.GetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS,&layers);
  if(max_size<tile_atlas_size || layers<tile_atlas_pages) { tile_unavailable=true; return false; }
  tile_lut_rows=std::min(4096,int(max_size));
  // Desktop GLSL accepts precision qualifiers, but not every 3.3 compiler
  // accepts highp on a sampler. ES needs explicit integer sampler precision.
  if(!rgb_enabled) {
  tile_program=link_scene_program(vertex_src,tile_fragment,nullptr);
  if(!tile_program) { tile_unavailable=true; return false; }
  gl.UseProgram(tile_program);
  const char* names[]={"artwork","tables","previous","spriteData","headers","ids"};
  for(int i=0;i<6;++i) gl.Uniform1i(gl.GetUniformLocation(tile_program,names[i]),i);
  gl.UseProgram(program);
  } else if(!rgb_init()) { tile_unavailable=true; return false; }
  gl.ActiveTexture(GL_TEXTURE0);
  gl.GenTextures(1,&tile_atlas);
  gl.BindTexture(GL_TEXTURE_2D_ARRAY,tile_atlas);
  gl.TexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
  gl.TexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
  gl.TexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
  gl.TexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RG8UI,tile_atlas_size,tile_atlas_size,
                tile_atlas_pages,0,GL_RG_INTEGER,GL_UNSIGNED_BYTE,nullptr);
  gl.BindTexture(GL_TEXTURE_2D_ARRAY,0);
  if(gl.GetError()!=GL_NO_ERROR || !tile_atlas) {
    const int seed=tile_initial_index;
    tile_reset(); tile_initial_index=seed; tile_unavailable=true; return false;
  }
  if(rgb_enabled) return true;
  tile_texture(tile_lut,GL_R8UI,256,tile_lut_rows,GL_RED_INTEGER,GL_UNSIGNED_BYTE,nullptr);
  gl.BindTexture(GL_TEXTURE_2D,image);
  if(gl.GetError()!=GL_NO_ERROR) {
    const int seed=tile_initial_index;
    tile_reset(); tile_initial_index=seed; tile_unavailable=true; return false;
  }
  return true;
}
// Reuse staging vectors and texture storage. Only grow a texture when needed.
struct TileUploadSize { int w=0,h=0; };
TileUploadSize tile_data_capacity,tile_headers_capacity,tile_ids_capacity;
void tile_upload(GLuint& texture,TileUploadSize& capacity,GLenum internal,
                 int w,int h,GLenum format,GLenum type,const void* bytes) {
  if(!texture || capacity.w<w || capacity.h<h) {
    const int cw=texture?std::max(w,capacity.w):w;
    int ch=1; while(ch<h) ch*=2;
    if(texture) ch=std::max(ch,capacity.h);
    tile_texture(texture,internal,cw,ch,format,type,nullptr);
    capacity={cw,ch};
  } else gl.BindTexture(GL_TEXTURE_2D,texture);
  gl.TexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,format,type,bytes);
}
#include "1sp_gl_rgb.h"

void tile_flush() {
  if(rgb_enabled) { rgb_flush(); return; }
  if(tile_queue.empty()) {
    if(context && scene_active && tile_initial_index>=0) {
      const GLuint value[4]={GLuint(tile_initial_index),0,0,0};
      gl.ClearBufferuiv(GL_COLOR,0,value);
    }
    tile_initial_index=-1;
    tile_reset_dependencies();
    return;
  }
  if(!context || !scene_active) { tile_queue.clear(); tile_refs=0; tile_initial_index=-1; tile_reset_dependencies(); return; }
  const bool prof=profile_frame.active;
  double mark=prof?profile_clock():0;
  const int nx=(scene_w+tile_size-1)/tile_size, ny=(scene_h+tile_size-1)/tile_size;
  static std::vector<uint32_t> headers,cursors;
  static std::vector<uint16_t> ids;
  static std::vector<TileCommand> data;
  headers.assign(size_t(nx)*ny*2,0);
  int x0=scene_w,y0=scene_h,x1=0,y1=0;
  bool dependent=false;
  auto visit=[&](const TileCommand& s,auto fn) {
    for(int y=s.bounds[1]/tile_size;y<=(s.bounds[3]-1)/tile_size;++y)
      for(int x=s.bounds[0]/tile_size;x<=(s.bounds[2]-1)/tile_size;++x) fn(size_t(y)*nx+x);
  };
  for(const auto& s:tile_queue) {
    visit(s,[&](size_t t){++headers[2*t+1];});
    x0=std::min(x0,s.bounds[0]); y0=std::min(y0,s.bounds[1]);
    x1=std::max(x1,s.bounds[2]); y1=std::max(y1,s.bounds[3]);
    dependent|=s.effect[0]==4 || s.effect[0]==3 || s.effect[0]==5 || s.effect[0]==6 || s.effect[0]==tile_sampled_mode;
  }
  if(tile_initial_index>=0) { x0=y0=0; x1=scene_w; y1=scene_h; }
  uint32_t total=0;
  for(size_t t=0;t<headers.size();t+=2) {
    if(prof) profile_frame.maxTile=std::max(profile_frame.maxTile,unsigned(headers[t+1]));
    headers[t]=total; total+=headers[t+1];
  }
  if(prof) {
    profile_frame.candidatePixels+=uint64_t(total)*tile_size*tile_size;
    profile_frame.coveredPixels+=uint64_t(x1-x0)*(y1-y0);
  }
  const int id_rows=std::max(1,int((total+1023)/1024));
  ids.assign(size_t(id_rows)*1024,0);
  cursors.assign(headers.size()/2,0);
  for(size_t i=0;i<tile_queue.size();++i)
    visit(tile_queue[i],[&](size_t t){ids[headers[2*t]+cursors[t]++]=uint16_t(i);});
  const int data_rows=int((tile_queue.size()*4+1023)/1024);
  data.assign(tile_queue.begin(),tile_queue.end());
  data.resize(size_t(data_rows)*256);
  if(prof) { double now=profile_clock(); profile_frame.lists+=now-mark; mark=now; }
  gl.ActiveTexture(GL_TEXTURE3);
  tile_upload(tile_data,tile_data_capacity,GL_RGBA32I,1024,data_rows,GL_RGBA_INTEGER,GL_INT,data.data());
  gl.ActiveTexture(GL_TEXTURE4);
  tile_upload(tile_headers,tile_headers_capacity,GL_RG32UI,nx,ny,GL_RG_INTEGER,GL_UNSIGNED_INT,headers.data());
  gl.ActiveTexture(GL_TEXTURE5);
  tile_upload(tile_ids,tile_ids_capacity,GL_R16UI,1024,id_rows,GL_RED_INTEGER,GL_UNSIGNED_SHORT,ids.data());
  if(prof) { double now=profile_clock(); profile_frame.upload+=now-mark; mark=now; }
  gl.ActiveTexture(GL_TEXTURE2);
  if(dependent && tile_initial_index<0) {
    // The source may be outside the batch's destination/scissor rectangle.
    int sx0=x0,sy0=y0,sx1=x1,sy1=y1;
    for(const auto& s:tile_queue) if(s.effect[0]==tile_sampled_mode) {
      sx0=std::min(sx0,s.atlas[0]); sy0=std::min(sy0,s.atlas[1]);
      sx1=std::max(sx1,s.atlas[0]+1); sy1=std::max(sy1,s.atlas[1]+1);
    }
    for(const auto& s:tile_queue) if(s.effect[0]==4) {
      sx0=std::min(sx0,s.atlas[0]); sy0=std::min(sy0,s.atlas[1]);
      sx1=std::max(sx1,s.atlas[0]+(s.bounds[2]-s.bounds[0]-1)*s.atlas[2]+1);
      sy1=std::max(sy1,s.atlas[1]+s.bounds[3]-s.bounds[1]);
    }
    if(!scene_scratch) effect_texture(scene_scratch,scene_w,scene_h,nullptr);
    else gl.BindTexture(GL_TEXTURE_2D,scene_scratch);
    if(prof) profile_tile_begin(0);
    gl.CopyTexSubImage2D(GL_TEXTURE_2D,0,sx0,scene_h-sy1,sx0,scene_h-sy1,sx1-sx0,sy1-sy0);
    if(prof) profile_tile_end();
    ++performance.scratch_copies;
    performance.scratch_bytes+=uint64_t(sx1-sx0)*(sy1-sy0);
  } else gl.BindTexture(GL_TEXTURE_2D,tile_lut); // complete integer sampler; never read
  if(prof) { double now=profile_clock(); profile_frame.snapshot+=now-mark; mark=now; }
  gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D,tile_lut);
  gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D_ARRAY,tile_atlas);
  gl.UseProgram(tile_program);
  gl.Uniform1i(gl.GetUniformLocation(tile_program,"initialIndex"),tile_initial_index);
  gl.Uniform1i(gl.GetUniformLocation(tile_program,"hasCopies"),tile_has_copies?1:0);
  gl.Uniform2f(gl.GetUniformLocation(tile_program,"view"),float(scene_w),float(scene_h));
  gl.BindVertexArray(vao);
  gl.Scissor(x0,scene_h-y1,x1-x0,y1-y0); gl.Enable(GL_SCISSOR_TEST);
  if(prof) profile_tile_begin(1);
  gl.DrawArrays(GL_TRIANGLE_STRIP,0,4);
  if(prof) profile_tile_end();
  gl.Disable(GL_SCISSOR_TEST);
  if(prof) profile_frame.submit+=profile_clock()-mark;
  ++performance.scene_draws; ++performance.tile_batches;
  performance.tile_sprites+=tile_queue.size(); performance.tile_references+=total;
  performance.tile_data_bytes+=data.size()*sizeof(TileCommand)+headers.size()*4+ids.size()*2;
  for(int i=5;i>=2;--i) { gl.ActiveTexture(GL_TEXTURE0+i); gl.BindTexture(GL_TEXTURE_2D,0); }
  gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D,palette);
  gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D_ARRAY,0); gl.BindTexture(GL_TEXTURE_2D,image);
  gl.UseProgram(program);
  tile_queue.clear(); tile_refs=0; tile_initial_index=-1; tile_reset_dependencies();
}
// Try unused space first. Only runtime misses may evict whole pages.
// Prefer pages not referenced by the pending batch; flush only if all are pinned.
bool tile_place(int w,int h,bool evict,TileAsset& a) {
  ff_gpu::Skyline::Position pos;
  if(w<=0 || h<=0 || w>tile_atlas_size || h>tile_atlas_size) return false;
  for(int p=0;p<tile_atlas_pages;++p)
    if(tile_packers[p].insert(w,h,pos)) {
      a.x=pos.x; a.y=pos.y; a.w=w; a.h=h; a.page=p; return true;
    }
  if(!evict) return false;
  std::array<bool,tile_atlas_pages> pinned=rgb_enabled?rgb_pinned_pages:std::array<bool,tile_atlas_pages>{};
  if(!rgb_enabled)
    for(const auto& s:tile_queue)
      if(s.effect[0]!=tile_sampled_mode && s.effect[0]!=4 && s.atlas[2]>0)
        pinned[s.effect[3]]=true;
  int victim=-1;
  for(int p=0;p<tile_atlas_pages;++p)
    if(!pinned[p] && (victim<0 || tile_last_use[p]<tile_last_use[victim])) victim=p;
  if(victim<0) {
    tile_flush();
    ++performance.atlas_eviction_flushes;
    victim=int(std::min_element(tile_last_use.begin(),tile_last_use.end())-tile_last_use.begin());
  }
  for(auto it=tile_assets.begin();it!=tile_assets.end();)
    if(it->second.page==victim) it=tile_assets.erase(it); else ++it;
  for(auto it=tile_raw_assets.begin();it!=tile_raw_assets.end();)
    if(it->second.page==victim) it=tile_raw_assets.erase(it); else ++it;
  tile_packers[victim].reset();
  ++performance.atlas_page_evictions;
  if(!tile_packers[victim].insert(w,h,pos)) return false;
  a.x=pos.x; a.y=pos.y; a.w=w; a.h=h; a.page=victim;
  return true;
}
void tile_upload(const TileAsset& a,const unsigned char* pixels) {
  gl.ActiveTexture(GL_TEXTURE0);
  gl.BindTexture(GL_TEXTURE_2D_ARRAY,tile_atlas);
  gl.TexSubImage3D(GL_TEXTURE_2D_ARRAY,0,a.x,a.y,a.page,a.w,a.h,1,
                   GL_RG_INTEGER,GL_UNSIGNED_BYTE,pixels);
  gl.BindTexture(GL_TEXTURE_2D_ARRAY,0);
  ++performance.sprite_uploads;
  performance.sprite_bytes+=uint64_t(a.w)*a.h*2;
}
int tile_lut_row(const ff_render::LutHandle& lut,size_t required) {
  int row=0;
    ++performance.lut_requests;
    auto l=tile_luts.find(lut->revision);
    if(l==tile_luts.end()) {
      const int rows=int(required/256);
      if(tile_next_lut+rows>tile_lut_rows) {
        if(profile_frame.active) ++profile_frame.lutResets;
        tile_flush(); tile_luts.clear(); tile_anonymous_luts.clear(); tile_next_lut=0;
      }
      row=tile_next_lut; tile_next_lut+=rows;
      gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D,tile_lut);
      gl.TexSubImage2D(GL_TEXTURE_2D,0,0,row,256,rows,GL_RED_INTEGER,GL_UNSIGNED_BYTE,lut->bytes.data());
      gl.BindTexture(GL_TEXTURE_2D,image);
      tile_luts.emplace(lut->revision,row);
      ++performance.lut_uploads; performance.lut_uploaded_bytes+=required;
    } else { row=l->second; ++performance.lut_cache_hits; }
  return row;
}
void tile_invalidate(uint64_t first,uint64_t count) {
  for(auto it=tile_assets.begin();it!=tile_assets.end();) {
    if(it->first>=first && it->first-first<count) it=tile_assets.erase(it);
    else ++it;
  }
}
} // namespace

bool vd_gl_rgb_enabled(){return rgb_enabled;}
void vd_gl_set_rgb_sparse(bool enabled){rgb_sparse_enabled=enabled;}
void vd_gl_rgb_palette(const unsigned* variants,int active){
  if(!rgb_enabled||!variants||active<0||active>=10)return;
  std::array<unsigned char,256*10*4> now{};
  for(size_t i=0;i<256*10;++i){
    now[i*4]=static_cast<unsigned char>(variants[i]>>16);
    now[i*4+1]=static_cast<unsigned char>(variants[i]>>8);
    now[i*4+2]=static_cast<unsigned char>(variants[i]);
    now[i*4+3]=255;
  }
  if(now!=rgb_palette_bytes||active!=rgb_active_palette){
    tile_flush();rgb_palette_bytes=now;rgb_active_palette=active;rgb_palette_dirty=true;
  }
}
void vd_gl_rgb_gamma(const char* curve){
  if(!curve)return;
  rgb_gamma_neutral=true;
  for(int i=0;i<64;++i){
    const unsigned char value=static_cast<unsigned char>(curve[i]);
    rgb_gamma_curve[i]=value*4/255.0f;
    if(value!=i) rgb_gamma_neutral=false;
  }
}
int vd_gl_rgb_capture(unsigned* argb,int w,int h){
  if(!rgb_enabled||!argb)return 0;
  std::vector<unsigned char> bytes;
  if(!rgb_read(bytes,w,h))return 0;
  auto tone=[](unsigned char v){
    float t=std::min(63.0f,v/4.0f);int a=int(t),b=std::min(63,a+1);
    return unsigned(std::clamp((rgb_gamma_curve[a]+(rgb_gamma_curve[b]-rgb_gamma_curve[a])*(t-a))*255.0f+0.5f,0.0f,255.0f));
  };
  for(int y=0;y<h;++y)for(int x=0;x<w;++x){
    auto p=bytes.data()+4*(size_t(h-1-y)*w+x);
    argb[size_t(y)*w+x]=0xff000000u|(tone(p[0])<<16)|(tone(p[1])<<8)|tone(p[2]);
  }
  return 1;
}
void vd_gl_set_tiled(bool enabled) { tile_flush(); tile_enabled=rgb_enabled||enabled; }
bool vd_gl_tiled_enabled() { return tile_enabled; }
void vd_gl_scene_flush_tiles() { tile_flush(); }

// Gameplay redraws the world from scratch. Retire the previous frame's
// contents logically, without clearing the framebuffer or copying it.
// Screen acquisition may already have queued black widescreen side strips;
// they are also covered by the new zero seed. Immediate/reference rendering
// and partial presentations deliberately retain their previous behavior.
void vd_gl_scene_begin_full_frame() {
  if(!tile_enabled || !scene_active || !context) return;
  tile_queue.clear(); rgb_discard(); tile_refs=0; tile_reset_dependencies();
  tile_initial_index=0;
}

ff_render::LutHandle vd_gl_tile_anonymous_lut(const unsigned char* bytes,size_t size) {
  if(!tile_enabled || !scene_active || !bytes || (size!=256 && size!=65536)) return {};
  std::string key(reinterpret_cast<const char*>(bytes),size);
  const auto it=tile_anonymous_luts.find(key);
  if(it!=tile_anonymous_luts.end()) return it->second;
  ff_render::LutState state;
  auto resource=state.view(bytes,size);
  tile_anonymous_luts.emplace(std::move(key),resource);
  return resource;
}

bool vd_gl_atlas_available() {
  return context && scene_fbo && tile_enabled && !vd_gl_context_lost() && tile_init();
}

void vd_gl_prepare_atlas(const VdGlAtlasSource* sources,size_t count) {
  if(!vd_gl_atlas_available()) return;
  tile_flush();
  tile_clear_atlas();
  std::vector<size_t> order;
  order.reserve(count);
  for(size_t i=0;i<count;++i) order.push_back(i);
  std::sort(order.begin(),order.end(),[&](size_t a,size_t b) {
    const auto& x=sources[a]; const auto& y=sources[b];
    if(x.h!=y.h) return x.h>y.h;
    if(x.w!=y.w) return x.w>y.w;
    return x.id<y.id;
  });
  // Pack first, then decode and upload one layer at a time; no full CPU atlas.
  struct Pending { size_t source; TileAsset asset; };
  std::array<std::vector<Pending>,tile_atlas_pages> pending;
  size_t overflow=0,loaded=0;
  for(auto i:order) {
    const auto& s=sources[i];
    TileAsset a{}; a.revision=s.revision;
    if(!tile_place(s.w,s.h,false,a)) { ++overflow; continue; }
    pending[a.page].push_back({i,a});
  }
  int pages=0;
  std::vector<unsigned char> buffer;
  for(int p=0;p<tile_atlas_pages;++p) {
    if(pending[p].empty()) continue;
    buffer.assign(size_t(tile_atlas_size)*tile_atlas_size*2,0);
    for(const auto& item:pending[p]) {
      const auto& s=sources[item.source]; auto a=item.asset;
      ff_gpu::IndexedSprite decoded;
      if(!ff_gpu::decode_sprite(s.bytes,s.size,s.w,s.h,size_t(tile_atlas_size)*tile_atlas_size,decoded)) {
        ++overflow; continue;
      }
      for(int y=0;y<a.h;++y)
        std::copy_n(decoded.pixels.data()+size_t(y)*a.w*2,size_t(a.w)*2,
                    buffer.data()+(size_t(a.y+y)*tile_atlas_size+a.x)*2);
      if(rgb_enabled) {
        a.sparse=ff_gpu::sparse_plan(decoded.pixels.data(),a.w,a.h);
        a.covered=a.sparse.covered;
      }
      tile_assets.insert_or_assign(s.id,a);
      ++loaded;
    }
    tile_upload(TileAsset{0,0,0,tile_atlas_size,tile_atlas_size,p},buffer.data());
    ++pages;
  }
  if(gl.GetError()!=GL_NO_ERROR) {
    tile_reset(); tile_unavailable=true;
    fprintf(stderr,"sprite atlas preload failed; using immediate renderer\n");
    return;
  }
  fprintf(stderr,"sprite atlas: %d/10 pages, %zu sprites, %zu overflow\n",pages,loaded,overflow);
}

static int tile_sprite_impl(uint64_t id,uint64_t revision,const unsigned char* bytes,size_t size,
                      int aw,int ah,double x,double y,double w,double h,int mode,unsigned color,
                      int cx,int cy,int cw,int ch,const ff_render::LutHandle& lut,bool raw=false,int transparent=-1,
                      const ff_render::RgbEffect& rgb={}) {
  if(!tile_enabled || !scene_active || (!raw && !id) || aw<=0 || ah<=0 ||
     aw>2048 || ah>2048 || !(w>0) || !(h>0 || h<0) ||
     mode<0 || (mode>6 && !(raw && mode==10)) || mode==4 || color>255 ||
     (raw && (!bytes || size!=size_t(aw)*ah*2 || transparent < -1 || transparent>255)) ||
     cx<0 || cy<0 || cw<0 || ch<0 || cx>scene_w || cy>scene_h ||
     cw>scene_w-cx || ch>scene_h-cy) return 0;
  const size_t required=(mode<=1 || mode==10)?0:mode<=3?256:65536;
  if(required && (rgb_enabled ? rgb.kind==ff_render::RgbEffectKind::unknown :
                 (!lut || lut->bytes.size()!=required))) return 0;
  TileCommand s{};
  if(!quad16(x,y,w,h,s.q) || !s.q[2] || !s.q[3]) return 0;
  auto edge=[](int f){return int(std::ceil((double(f)-32768.0)/65536.0));};
  s.bounds[0]=std::max(cx,edge(std::min(s.q[0],s.q[0]+s.q[2])));
  s.bounds[1]=std::max(cy,edge(std::min(s.q[1],s.q[1]+s.q[3])));
  s.bounds[2]=std::min(cx+cw,edge(std::max(s.q[0],s.q[0]+s.q[2])));
  s.bounds[3]=std::min(cy+ch,edge(std::max(s.q[1],s.q[1]+s.q[3])));
  if(s.bounds[0]>=s.bounds[2] || s.bounds[1]>=s.bounds[3]) return 1;
  if(!tile_init()) return 0;
  size_t refs=0;
  if(!rgb_enabled) {
    refs=size_t((s.bounds[2]-1)/tile_size-s.bounds[0]/tile_size+1)*
         ((s.bounds[3]-1)/tile_size-s.bounds[1]/tile_size+1);
    if(refs>tile_ref_limit) return 0;
    if(tile_queue.size()>=tile_batch_limit || tile_refs+refs>tile_ref_limit) {
      if(profile_frame.active) ++profile_frame.tileCapacityFlushes;
      tile_flush();
    }
  } else if(rgb_batch_full()) {
    if(profile_frame.active) ++profile_frame.tileCapacityFlushes;
    tile_flush();
  }
  std::string raw_key;
  TileAsset a{};
  bool cached=false;
  if(raw) {
    raw_key.append(reinterpret_cast<const char*>(&aw),sizeof(aw));
    raw_key.append(reinterpret_cast<const char*>(&ah),sizeof(ah));
    raw_key.append(reinterpret_cast<const char*>(bytes),size);
    const auto it=tile_raw_assets.find(raw_key);
    if(it!=tile_raw_assets.end()) { a=it->second; cached=true; }
  } else {
    const auto it=tile_assets.find(id);
    if(it!=tile_assets.end() && it->second.revision==revision &&
       it->second.w==aw && it->second.h==ah) { a=it->second; cached=true; }
  }
  if(!cached) {
    ff_gpu::IndexedSprite decoded;
    if(!raw && !ff_gpu::decode_sprite(bytes,size,aw,ah,size_t(2048)*2048,decoded)) return 0;
    const unsigned char* pixels=raw?bytes:decoded.pixels.data();
    a.revision=revision;
    if(!tile_place(aw,ah,true,a)) return 0;
    if(rgb_enabled && !raw) {
      a.sparse=ff_gpu::sparse_plan(pixels,aw,ah);
      a.covered=a.sparse.covered;
    } else if(profile_detail_enabled && rgb_enabled)
      a.covered=profile_count_coverage(pixels,aw,ah);
    tile_upload(a,pixels);
    ++performance.atlas_late_uploads;
    if(raw) tile_raw_assets.emplace(std::move(raw_key),a);
    else tile_assets.insert_or_assign(id,a);
  }
  s.atlas[0]=a.x; s.atlas[1]=a.y; s.atlas[2]=a.w; s.atlas[3]=a.h;
  const int row=required&&!rgb_enabled?tile_lut_row(lut,required):0;
  s.effect[0]=mode; s.effect[1]=row; s.effect[2]=mode==10?transparent:int(color); s.effect[3]=a.page;
  tile_last_use[a.page]=++tile_use_clock;
  if(rgb_enabled) {
    // Raw glyph/copy coverage has separate semantics and remains untouched.
    // Atlas metadata is revision-owned and evicted along with the texture.
    bool ok;
    if(rgb_sparse_enabled && !raw && a.sparse.useful &&
       ff_gpu::sparse_exact(s.q,aw,ah)) {
      std::array<ff_gpu::SparseRect,ff_gpu::sparse_max_parts> regions{};
      const unsigned n=ff_gpu::sparse_regions(a.sparse,s.q,s.bounds,aw,ah,regions);
      ok=rgb_enqueue(s,rgb,regions.data(),n);
      if(ok && profile_frame.active) {
        const uint64_t original=uint64_t(s.bounds[2]-s.bounds[0])*(s.bounds[3]-s.bounds[1]);
        uint64_t area=0; for(unsigned i=0;i<n;++i) area+=ff_gpu::sparse_area(regions[i]);
        profile_frame.rgbSparseSavedPixels+=original-area;
        if(!n) ++profile_frame.rgbSparseEmpty;
        else if(n>1) ++profile_frame.rgbSparseSplit;
        else if(area<original) ++profile_frame.rgbSparseCropped;
      }
    } else {
      if(profile_frame.active && rgb_sparse_enabled && !raw && a.sparse.useful)
        ++profile_frame.rgbSparseFractional;
      ok=rgb_enqueue(s,rgb);
    }
    if(ok && vd_gl_profile_detail_active()) {
      auto& stats=raw?profile_primitives[mode==10?1:0]:profile_assets[id];
      profile_asset_draw(stats,uint64_t(s.bounds[2]-s.bounds[0])*(s.bounds[3]-s.bounds[1]),
                         uint64_t(aw)*ah,a.covered);
    }
    return ok;
  }
  tile_queue.push_back(s); tile_refs+=refs;
  if(profile_frame.active) {
    if(mode<=6) ++profile_frame.modes[mode];
    else if(mode==10) ++profile_frame.tileExternalCopies;
  }
  return 1;
}

int vd_gl_tile_sprite(uint64_t id,uint64_t revision,const unsigned char* bytes,size_t size,
                      int aw,int ah,double x,double y,double w,double h,int mode,unsigned color,
                      int cx,int cy,int cw,int ch,const ff_render::LutHandle& lut,const ff_render::RgbEffect& rgb) {
  return tile_sprite_impl(id,revision,bytes,size,aw,ah,x,y,w,h,mode,color,cx,cy,cw,ch,lut,false,-1,rgb);
}
int vd_gl_tile_pixels(const unsigned char* bytes,size_t size,int aw,int ah,
                      double x,double y,double w,double h,int mode,int value,
                      int cx,int cy,int cw,int ch) {
  if(mode!=1 && mode!=10) return 0;
  if(mode==1 && (value<0 || value>255)) return 0;
  return tile_sprite_impl(0,0,bytes,size,aw,ah,x,y,w,h,mode,mode==1?unsigned(value):0,
                          cx,cy,cw,ch,{},true,mode==10?value:-1);
}
int vd_gl_tile_rectangle(int x,int y,int w,int h,unsigned color,const ff_render::LutHandle& lut,
                         const ff_render::RgbEffect& rgb) {
  const bool effect=rgb_enabled?rgb.kind!=ff_render::RgbEffectKind::unknown:bool(lut);
  if(rgb_enabled && lut && !effect) return 0;
  if(!tile_enabled || !scene_active || color>255 || x<0 || y<0 ||
     w<=0 || h<=0 || w>scene_w || h>scene_h || x>scene_w-w || y>scene_h-h ||
     (!rgb_enabled && lut && lut->bytes.size()!=256)) return 0;
  if(!tile_init()) return 0;
  // A full opaque clear makes all preceding commands irrelevant. This also
  // reseeds passes resumed after present without copying the previous frame.
  if(!effect && x==0 && y==0 && w==scene_w && h==scene_h) {
    tile_queue.clear(); rgb_discard(); tile_refs=0; tile_reset_dependencies();
    tile_initial_index=int(color);
    if(profile_frame.active) ++profile_frame.modes[1];
    return 1;
  }
  if(rgb_enabled) {
    TileCommand s{};
    s.bounds[0]=x; s.bounds[1]=y; s.bounds[2]=x+w; s.bounds[3]=y+h;
    s.effect[0]=effect?3:1; s.effect[2]=int(color);
    const bool ok=rgb_enqueue(s,rgb);
    if(ok && vd_gl_profile_detail_active()) profile_asset_draw(profile_primitives[2],uint64_t(w)*h,0,0);
    return ok;
  }
  const size_t refs=size_t((x+w-1)/tile_size-x/tile_size+1)*
                         ((y+h-1)/tile_size-y/tile_size+1);
  if(refs>tile_ref_limit) return 0;
  if(tile_queue.size()>=tile_batch_limit || tile_refs+refs>tile_ref_limit) {
    if(profile_frame.active) ++profile_frame.tileCapacityFlushes;
    tile_flush();
  }
  const int row=lut?tile_lut_row(lut,256):0;
  TileCommand s{};
  s.bounds[0]=x; s.bounds[1]=y; s.bounds[2]=x+w; s.bounds[3]=y+h;
  s.effect[0]=lut?3:1; s.effect[1]=row; s.effect[2]=int(color);
  tile_queue.push_back(s); tile_refs+=refs;
  if(profile_frame.active) ++profile_frame.modes[s.effect[0]];
  return 1;
}

int vd_gl_tile_sampled_effect(int x,int y,int w,int h,int sx,int sy,
                              const ff_render::LutHandle& lut,const ff_render::RgbEffect& rgb) {
  if(!tile_enabled || !scene_active ||
     (rgb_enabled?rgb.kind==ff_render::RgbEffectKind::unknown:(!lut||lut->bytes.size()!=256)) ||
     x<0 || y<0 || w<=0 || h<=0 || w>scene_w || h>scene_h ||
     x>scene_w-w || y>scene_h-h || sx<0 || sy<0 || sx>=scene_w || sy>=scene_h)
    return 0;
  if(!tile_init()) return 0;
  if(rgb_enabled) {
    TileCommand s{};
    s.bounds[0]=x; s.bounds[1]=y; s.bounds[2]=x+w; s.bounds[3]=y+h;
    s.effect[0]=3; // approximate sampled effect by local destination blending
    const bool ok=rgb_enqueue(s,rgb);
    if(ok && vd_gl_profile_detail_active()) profile_asset_draw(profile_primitives[3],uint64_t(w)*h,0,0);
    return ok;
  }
  const size_t refs=size_t((x+w-1)/tile_size-x/tile_size+1)*((y+h-1)/tile_size-y/tile_size+1);
  if(refs>tile_ref_limit) return 0;
  if(tile_queue.size()>=tile_batch_limit || tile_refs+refs>tile_ref_limit) {
    if(profile_frame.active) ++profile_frame.tileCapacityFlushes;
    tile_flush();
  }
  const int row=tile_lut_row(lut,256); // can flush, so find parent afterwards
  if(tile_has_copies && tile_source_depth(sx,sy,sx+1,sy+1)>=tile_sampled_depth) {
    if(profile_frame.active) ++profile_frame.sampledDepthFlushes;
    tile_flush();
  }
  int parent=-1,depth=1;
  for(int i=int(tile_queue.size())-1;i>=0;--i) {
    const auto& p=tile_queue[size_t(i)];
    if(p.effect[0]==tile_sampled_mode && sx>=p.bounds[0] && sy>=p.bounds[1] &&
       sx<p.bounds[2] && sy<p.bounds[3]) {
      parent=i; depth=p.atlas[3]+1; break;
    }
  }
  if(depth>tile_sampled_depth) {
    // Exact fallback: materialize the prefix, not an approximate LUT.
    if(profile_frame.active) ++profile_frame.sampledDepthFlushes;
    tile_flush(); parent=-1; depth=1;
  }
  TileCommand s{};
  s.bounds[0]=x; s.bounds[1]=y; s.bounds[2]=x+w; s.bounds[3]=y+h;
  s.atlas[0]=sx; s.atlas[1]=sy; s.atlas[2]=0; s.atlas[3]=depth;
  s.effect[0]=tile_sampled_mode; s.effect[1]=row; s.effect[3]=parent;
  tile_queue.push_back(s); tile_refs+=refs;
  tile_record_depth(s,tile_source_depth(sx,sy,sx+1,sy+1)+1);
  if(profile_frame.active) ++profile_frame.sampled;
  return 1;
}

namespace {
// Copy commands carry the source origin, horizontal step (0 or 1), color
// key and the shared prefix ID. No command in a collapsed group reads
// another command of that group: the CPU resolves only source coordinates.
TileCommand tile_copy_command(int x,int y,int w,int h,int sx,int sy,int step,int key) {
  TileCommand c{};
  c.bounds[0]=x; c.bounds[1]=y; c.bounds[2]=x+w; c.bounds[3]=y+h;
  c.atlas[0]=sx; c.atlas[1]=sy; c.atlas[2]=step;
  c.effect[0]=4; c.effect[2]=key;
  return c;
}
int tile_copy_depth(const TileCommand& c) {
  return 1+tile_source_depth(c.atlas[0],c.atlas[1],
      c.atlas[0]+(c.bounds[2]-c.bounds[0]-1)*c.atlas[2]+1,
      c.atlas[1]+c.bounds[3]-c.bounds[1]);
}
bool tile_copy_group(std::vector<TileCommand>& commands) {
  if(rgb_enabled) return false; // deliberately unsupported in first RGB version
  if(commands.empty()) return true;
  if(!tile_enabled || !scene_active || commands.size()>size_t(tile_batch_limit) || !tile_init()) return false;
  size_t refs=0;
  int depth=tile_max_depth;
  for(const auto& c:commands) {
    refs+=size_t((c.bounds[2]-1)/tile_size-c.bounds[0]/tile_size+1)*
                 ((c.bounds[3]-1)/tile_size-c.bounds[1]/tile_size+1);
    if(refs>tile_ref_limit) return false;
    depth=std::max(depth,tile_copy_depth(c));
  }
  if(tile_queue.size()+commands.size()>size_t(tile_batch_limit) ||
     tile_refs+refs>tile_ref_limit || depth>tile_sampled_depth) {
    if(profile_frame.active) {
      if(depth>tile_sampled_depth) ++profile_frame.copyDepthFlushes;
      else ++profile_frame.tileCapacityFlushes;
    }
    tile_flush();
  }
  // Compute every group's bound against the *same* prefix.
  std::vector<int> depths; depths.reserve(commands.size());
  for(const auto& c:commands) depths.push_back(tile_copy_depth(c));
  const int prefix=int(tile_queue.size());
  for(size_t i=0;i<commands.size();++i) {
    auto& c=commands[i]; c.effect[3]=prefix;
    tile_record_depth(c,depths[i]);
    tile_queue.push_back(c);
  }
  tile_has_copies=true; tile_refs+=refs;
  if(profile_frame.active) profile_frame.modes[4]+=unsigned(commands.size());
  return true;
}

// The input spans are already validated and in exact legacy write order.
// Map each written pixel to the original source before the entire operation;
// combine adjacent outputs with the same or consecutive source coordinate.
bool tile_ordered_spans(const std::vector<ff_gpu::CopySpan>& spans,int64_t offset) {
  if(!tile_enabled || !scene_active || scene_w>8192 || scene_h>8192) return false;
  // Keep the CPU coordinate work bounded for unusual large copies.
  size_t pixels=0;
  for(const auto& span:spans) {
    pixels+=size_t(span.count);
    if(pixels>1024u*1024u) return false;
  }
  std::unordered_map<int,int> origin;
  origin.reserve(pixels);
  std::vector<TileCommand> commands;
  for(const auto& span:spans) {
    int start=span.x, previous=-1, first=-1, step=1;
    auto emit=[&](int end) {
      if(end>start) commands.push_back(tile_copy_command(start,span.y,end-start,1,
                                     first%scene_w,first/scene_w,step,-1));
    };
    for(int x=span.x;x<span.x+span.count;++x) {
      const int dest=span.y*scene_w+x;
      const int source=int(int64_t(dest)+offset);
      const auto it=origin.find(source);
      const int src=it==origin.end()?source:it->second;
      origin.insert_or_assign(dest,src);
      if(previous<0) { first=src; step=1; }
      else {
        const int delta=src-previous;
        const bool compatible=(delta==0 || delta==1) &&
             src/scene_w==first/scene_w && (x==start+1 || delta==step);
        if(!compatible) {
          emit(x); start=x; first=src; step=1;
          if(commands.size()>size_t(tile_batch_limit)) return false;
        } else if(x==start+1) step=delta;
      }
      previous=src;
    }
    emit(span.x+span.count);
    if(commands.size()>size_t(tile_batch_limit)) return false;
  }
  return tile_copy_group(commands);
}
} // namespace

int vd_gl_tile_copy(int sx,int sy,int x,int y,int w,int h,int transparent,bool snapshot) {
  if(!tile_enabled || !scene_active || transparent < -1 || transparent>255 ||
     w<=0 || h<=0 || x<0 || y<0 || sx<0 || sy<0 || w>scene_w || h>scene_h ||
     x>scene_w-w || sx>scene_w-w || y>scene_h-h || sy>scene_h-h) return 0;
  if(x==sx && y==sy) return 1;
  const bool overlap=x<sx+w && sx<x+w && y<sy+h && sy<y+h;
  if(snapshot || !overlap || (transparent<0 && sy==y)) {
    std::vector<TileCommand> commands{tile_copy_command(x,y,w,h,sx,sy,1,transparent)};
    return tile_copy_group(commands)?1:0;
  }
  // Keyed legacy overlap depends on colors within the operation; keep the
  // existing sequential reference path until a compact exact solution exists.
  if(transparent>=0) {
    if(profile_frame.active) ++profile_frame.copyFallbacks;
    return 0;
  }
  std::vector<ff_gpu::CopySpan> spans;
  spans.reserve(size_t(h));
  for(int j=0;j<h;++j) spans.push_back({x,y+j,w});
  return tile_ordered_spans(spans,int64_t(sy-y)*scene_w+sx-x)?1:0;
}
