// Ordered indexed tile compositor. Included by 1sp_gl.cpp.
// GL 3.3 / ES 3.0 only; no compute, image stores or framebuffer feedback.
namespace {
constexpr int tile_size=32, tile_data_width=1024, tile_batch_limit=4096;
constexpr size_t tile_ref_limit=1024*1024;
constexpr int tile_sampled_depth=16, tile_sampled_mode=9;
struct TileSprite {
  int q[4];      // exact 16.16 origin, signed extent
  int bounds[4]; // clipped half-open pixel bounds
  int atlas[4];  // artwork rect, or sampled source x,y,0,dependency depth
  int effect[4]; // mode, LUT base row, constant color, sampled parent ID
};
static_assert(sizeof(TileSprite)==16*sizeof(int),"packed RGBA32I data");
struct TileAsset { uint64_t revision; int x,y,w,h; };
std::unordered_map<uint64_t,TileAsset> tile_assets;
std::unordered_map<uint64_t,int> tile_luts; // immutable version token
std::vector<TileSprite> tile_queue;
GLuint tile_program=0,tile_atlas=0,tile_lut=0,tile_data=0,tile_headers=0,tile_ids=0;
int tile_atlas_size=0,tile_lut_rows=0,tile_x=0,tile_y=0,tile_shelf=0,tile_next_lut=0;
size_t tile_refs=0;
bool tile_enabled=true,tile_unavailable=false;
const char* tile_fragment =
  "uniform isampler2D spriteData;\n"
  "uniform usampler2D headers, ids, artwork, tables, previous;\n"
  "uniform vec2 view;\n"
  FF_TEXEL_FN
  "layout(location=0) out uint index_out;\n"
  "ivec2 addr(int i) { return ivec2(i%1024,i/1024); }\n"
  "ivec4 field(int id,int k) { return texelFetch(spriteData,addr(id*4+k),0); }\n"
  "int instanceAt(int i) { return int(texelFetch(ids,addr(i),0).r); }\n"
  "bool sampleSprite(int id,ivec2 p,ivec2 c,out int s) {\n"
  "  ivec4 b=field(id,1);\n"
  "  if(any(lessThan(p,b.xy))||any(greaterThanEqual(p,b.zw))) return false;\n"
  "  ivec4 q=field(id,0), a=field(id,2);\n"
  "  if(a.z==0) { s=0; return true; }\n"
  "  ivec2 d=c-min(q.xy,q.xy+q.zw), e=abs(q.zw);\n"
  "  if(any(lessThan(d,ivec2(0)))||any(greaterThanEqual(d,e))) return false;\n"
  "  ivec2 t=ivec2(texel_index(d.x,a.z,e.x),texel_index(d.y,a.w,e.y));\n"
  "  if(q.w<0) t.y=a.w-1-t.y;\n"
  "  uvec2 v=texelFetch(artwork,a.xy+t,0).rg; s=int(v.r); return v.g!=0u;\n"
  "}\n"
  "uint applyEffect(ivec4 f,int s,uint d) {\n"
  "  if(f.x==0) return uint(s); if(f.x==1) return uint(f.z);\n"
  "  if(f.x==2) return texelFetch(tables,ivec2(s,f.y),0).r;\n"
  "  if(f.x==3) return texelFetch(tables,ivec2(int(d),f.y),0).r;\n"
  "  if(f.x==5) return texelFetch(tables,ivec2(int(d),f.y+s),0).r;\n"
  "  return texelFetch(tables,ivec2(s,f.y+int(d)),0).r;\n"
  "}\n"
  "uint previousColor(ivec2 p) {\n"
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
  "    uvec2 h=texelFetch(headers,p>>5,0).rg;\n"
  "    int first=int(h.x), last=first+int(h.y), lower=f.w;\n"
  // Skip the prefix that the parent already replaced. Lists are sorted by ID.
  "    while(first<last) { int mid=first+(last-first)/2; if(instanceAt(mid)<=lower) first=mid+1; else last=mid; }\n"
  "    last=int(h.x)+int(h.y); bool hit=lower>=0;\n"
  "    for(int i=first;i<last;++i) {\n"
  "      int j=instanceAt(i),s; if(j>=current) break;\n"
  "      if(!sampleSprite(j,p,c,s)) continue;\n"
  "      ivec4 op=field(j,3);\n"
  "      if(!hit && op.x>=3) d=previousColor(p);\n"
  "      d=applyEffect(op,s,d); hit=true;\n"
  "    }\n"
  "    if(!hit) d=previousColor(p);\n"
  "    d=texelFetch(tables,ivec2(int(d),f.y),0).r;\n"
  "  }\n"
  "  return d;\n"
  "}\n"
  "void main() {\n"
  "  ivec2 c=center16(view), p=c>>16;\n"
  "  uvec2 h=texelFetch(headers,p>>5,0).rg;\n"
  "  int first=int(h.x), last=first+int(h.y);\n"
  "  uint d=0u; bool hit=false;\n"
  // Walk each tile exactly once, in original draw order. Only the first
  // covered dependent operation needs the pre-batch destination; opaque
  // operations initialize d themselves. Empty pixels keep the existing scene.
  "  for(int i=first;i<last;++i) {\n"
  "    int id=instanceAt(i),s; if(!sampleSprite(id,p,c,s)) continue;\n"
  "    ivec4 f=field(id,3);\n"
  "    if(f.x==9) {\n"
  "      if(all(equal(field(id,2).xy,p))) {\n"
  "        if(!hit) d=previousColor(p);\n"
  "        d=texelFetch(tables,ivec2(int(d),f.y),0).r;\n"
  "      } else d=sampledColor(id);\n"
  "    } else {\n"
  "      if(!hit && f.x>=3) d=previousColor(p);\n"
  "      d=applyEffect(f,s,d);\n"
  "    }\n"
  "    hit=true;\n"
  "  }\n"
  "  if(!hit) discard;\n"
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
void tile_reset() {
  if(context && gl.DeleteTextures) {
    GLuint names[]={tile_atlas,tile_lut,tile_data,tile_headers,tile_ids};
    gl.DeleteTextures(5,names);
    if(tile_program) gl.DeleteProgram(tile_program);
  }
  tile_atlas=tile_lut=tile_data=tile_headers=tile_ids=tile_program=0;
  tile_atlas_size=tile_lut_rows=tile_x=tile_y=tile_shelf=tile_next_lut=0;
  tile_refs=0; tile_queue.clear(); tile_assets.clear(); tile_luts.clear();
  tile_unavailable=false;
}
bool tile_init() {
  if(tile_unavailable) return false;
  if(tile_program) return true;
  GLint max_size=0; gl.GetIntegerv(GL_MAX_TEXTURE_SIZE,&max_size);
  if(max_size<2048 || scene_w>8192 || scene_h>8192) { tile_unavailable=true; return false; }
  // 8 MiB artwork at 2048; 1 MiB LUT at 4096 rows.
  tile_atlas_size=2048; tile_lut_rows=std::min(4096,int(max_size));
  // Desktop GLSL accepts precision qualifiers, but not every 3.3 compiler
  // accepts highp on a sampler. ES needs explicit integer sampler precision.
  tile_program=link_scene_program(vertex_src,tile_fragment,nullptr);
  if(!tile_program) { tile_unavailable=true; return false; }
  gl.UseProgram(tile_program);
  const char* names[]={"artwork","tables","previous","spriteData","headers","ids"};
  for(int i=0;i<6;++i) gl.Uniform1i(gl.GetUniformLocation(tile_program,names[i]),i);
  gl.UseProgram(program);
  gl.ActiveTexture(GL_TEXTURE0);
  tile_texture(tile_atlas,GL_RG8UI,tile_atlas_size,tile_atlas_size,GL_RG_INTEGER,GL_UNSIGNED_BYTE,nullptr);
  tile_texture(tile_lut,GL_R8UI,256,tile_lut_rows,GL_RED_INTEGER,GL_UNSIGNED_BYTE,nullptr);
  gl.BindTexture(GL_TEXTURE_2D,image);
  if(gl.GetError()!=GL_NO_ERROR) { tile_reset(); tile_unavailable=true; return false; }
  return true;
}
void tile_flush() {
  if(tile_queue.empty()) return;
  if(!context || !scene_active) { tile_queue.clear(); tile_refs=0; return; }
  const bool prof=profile_frame.active;
  double mark=prof?profile_clock():0;
  const int nx=(scene_w+31)/32, ny=(scene_h+31)/32;
  std::vector<uint32_t> headers(size_t(nx)*ny*2,0);
  int x0=scene_w,y0=scene_h,x1=0,y1=0;
  bool dependent=false;
  auto visit=[&](const TileSprite& s,auto fn) {
    for(int y=s.bounds[1]/32;y<=(s.bounds[3]-1)/32;++y)
      for(int x=s.bounds[0]/32;x<=(s.bounds[2]-1)/32;++x) fn(size_t(y)*nx+x);
  };
  for(const auto& s:tile_queue) {
    visit(s,[&](size_t t){++headers[2*t+1];});
    x0=std::min(x0,s.bounds[0]); y0=std::min(y0,s.bounds[1]);
    x1=std::max(x1,s.bounds[2]); y1=std::max(y1,s.bounds[3]);
    dependent|=s.effect[0]>=3;
  }
  uint32_t total=0;
  for(size_t t=0;t<headers.size();t+=2) {
    if(prof) profile_frame.maxTile=std::max(profile_frame.maxTile,unsigned(headers[t+1]));
    headers[t]=total; total+=headers[t+1];
  }
  if(prof) {
    profile_frame.candidatePixels+=uint64_t(total)*32*32;
    profile_frame.coveredPixels+=uint64_t(x1-x0)*(y1-y0);
  }
  const int id_rows=std::max(1,int((total+1023)/1024));
  std::vector<uint16_t> ids(size_t(id_rows)*1024,0);
  std::vector<uint32_t> cursors(headers.size()/2,0);
  for(size_t i=0;i<tile_queue.size();++i)
    visit(tile_queue[i],[&](size_t t){ids[headers[2*t]+cursors[t]++]=uint16_t(i);});
  const int data_rows=int((tile_queue.size()*4+1023)/1024);
  std::vector<TileSprite> data=tile_queue;
  data.resize(size_t(data_rows)*256);
  if(prof) { double now=profile_clock(); profile_frame.lists+=now-mark; mark=now; }
  gl.ActiveTexture(GL_TEXTURE3);
  tile_texture(tile_data,GL_RGBA32I,1024,data_rows,GL_RGBA_INTEGER,GL_INT,data.data());
  gl.ActiveTexture(GL_TEXTURE4);
  tile_texture(tile_headers,GL_RG32UI,nx,ny,GL_RG_INTEGER,GL_UNSIGNED_INT,headers.data());
  gl.ActiveTexture(GL_TEXTURE5);
  tile_texture(tile_ids,GL_R16UI,1024,id_rows,GL_RED_INTEGER,GL_UNSIGNED_SHORT,ids.data());
  if(prof) { double now=profile_clock(); profile_frame.upload+=now-mark; mark=now; }
  gl.ActiveTexture(GL_TEXTURE2);
  if(dependent) {
    // The source may be outside the batch's destination/scissor rectangle.
    int sx0=x0,sy0=y0,sx1=x1,sy1=y1;
    for(const auto& s:tile_queue) if(s.effect[0]==tile_sampled_mode) {
      sx0=std::min(sx0,s.atlas[0]); sy0=std::min(sy0,s.atlas[1]);
      sx1=std::max(sx1,s.atlas[0]+1); sy1=std::max(sy1,s.atlas[1]+1);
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
  gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D,tile_atlas);
  gl.UseProgram(tile_program);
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
  performance.tile_data_bytes+=data.size()*sizeof(TileSprite)+headers.size()*4+ids.size()*2;
  for(int i=5;i>=2;--i) { gl.ActiveTexture(GL_TEXTURE0+i); gl.BindTexture(GL_TEXTURE_2D,0); }
  gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D,palette);
  gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D,image);
  gl.UseProgram(program);
  tile_queue.clear(); tile_refs=0;
}
int tile_lut_row(const ff_render::LutHandle& lut,size_t required) {
  int row=0;
    ++performance.lut_requests;
    auto l=tile_luts.find(lut->revision);
    if(l==tile_luts.end()) {
      const int rows=int(required/256);
      if(tile_next_lut+rows>tile_lut_rows) {
        if(profile_frame.active) ++profile_frame.lutResets;
        tile_flush(); tile_luts.clear(); tile_next_lut=0;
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

void vd_gl_set_tiled(bool enabled) { tile_flush(); tile_enabled=enabled; }
bool vd_gl_tiled_enabled() { return tile_enabled; }
void vd_gl_scene_flush_tiles() { tile_flush(); }

int vd_gl_tile_sprite(uint64_t id,uint64_t revision,const unsigned char* bytes,size_t size,
                      int aw,int ah,double x,double y,double w,double h,int mode,unsigned color,
                      int cx,int cy,int cw,int ch,const ff_render::LutHandle& lut) {
  if(!tile_enabled || !scene_active || !id || aw<=0 || ah<=0 ||
     aw>2048 || ah>2048 || !(w>0) || !(h>0 || h<0) ||
     mode<0 || mode>6 || mode==4 || color>255 ||
     cx<0 || cy<0 || cw<0 || ch<0 || cx>scene_w || cy>scene_h ||
     cw>scene_w-cx || ch>scene_h-cy) return 0;
  const size_t required=mode<=1?0:mode<=3?256:65536;
  if(required && (!lut || lut->bytes.size()!=required)) return 0;
  TileSprite s{};
  if(!quad16(x,y,w,h,s.q) || !s.q[2] || !s.q[3]) return 0;
  auto edge=[](int f){return int(std::ceil((double(f)-32768.0)/65536.0));};
  s.bounds[0]=std::max(cx,edge(std::min(s.q[0],s.q[0]+s.q[2])));
  s.bounds[1]=std::max(cy,edge(std::min(s.q[1],s.q[1]+s.q[3])));
  s.bounds[2]=std::min(cx+cw,edge(std::max(s.q[0],s.q[0]+s.q[2])));
  s.bounds[3]=std::min(cy+ch,edge(std::max(s.q[1],s.q[1]+s.q[3])));
  if(s.bounds[0]>=s.bounds[2] || s.bounds[1]>=s.bounds[3]) return 1;
  if(!tile_init()) return 0;
  const size_t refs=size_t((s.bounds[2]-1)/32-s.bounds[0]/32+1)*
                        ((s.bounds[3]-1)/32-s.bounds[1]/32+1);
  if(refs>tile_ref_limit) return 0;
  if(tile_queue.size()>=tile_batch_limit || tile_refs+refs>tile_ref_limit) tile_flush();
  auto it=tile_assets.find(id);
  if(it==tile_assets.end() || it->second.revision!=revision ||
     it->second.w!=aw || it->second.h!=ah) {
    ff_gpu::IndexedSprite decoded;
    if(!ff_gpu::decode_sprite(bytes,size,aw,ah,size_t(2048)*2048,decoded)) return 0;
    if(tile_x+aw>tile_atlas_size) { tile_x=0; tile_y+=tile_shelf; tile_shelf=0; }
    if(tile_y+ah>tile_atlas_size) {
      if(profile_frame.active) ++profile_frame.atlasResets;
      tile_flush(); tile_assets.clear(); tile_x=tile_y=tile_shelf=0;
    }
    gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D,tile_atlas);
    gl.TexSubImage2D(GL_TEXTURE_2D,0,tile_x,tile_y,aw,ah,GL_RG_INTEGER,GL_UNSIGNED_BYTE,decoded.pixels.data());
    gl.BindTexture(GL_TEXTURE_2D,image);
    ++performance.sprite_uploads; performance.sprite_bytes+=decoded.pixels.size();
    it=tile_assets.insert_or_assign(id,TileAsset{revision,tile_x,tile_y,aw,ah}).first;
    tile_x+=aw; tile_shelf=std::max(tile_shelf,ah);
  }
  const auto a=it->second;
  s.atlas[0]=a.x; s.atlas[1]=a.y; s.atlas[2]=a.w; s.atlas[3]=a.h;
  const int row=required?tile_lut_row(lut,required):0;
  s.effect[0]=mode; s.effect[1]=row; s.effect[2]=int(color);
  tile_queue.push_back(s); tile_refs+=refs;
  if(profile_frame.active) ++profile_frame.modes[mode];
  return 1;
}

int vd_gl_tile_sampled_effect(int x,int y,int w,int h,int sx,int sy,
                              const ff_render::LutHandle& lut) {
  if(!tile_enabled || !scene_active || !lut || lut->bytes.size()!=256 ||
     x<0 || y<0 || w<=0 || h<=0 || w>scene_w || h>scene_h ||
     x>scene_w-w || y>scene_h-h || sx<0 || sy<0 || sx>=scene_w || sy>=scene_h)
    return 0;
  if(!tile_init()) return 0;
  const size_t refs=size_t((x+w-1)/32-x/32+1)*((y+h-1)/32-y/32+1);
  if(refs>tile_ref_limit) return 0;
  if(tile_queue.size()>=tile_batch_limit || tile_refs+refs>tile_ref_limit) tile_flush();
  const int row=tile_lut_row(lut,256); // can flush, so find parent afterwards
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
  TileSprite s{};
  s.bounds[0]=x; s.bounds[1]=y; s.bounds[2]=x+w; s.bounds[3]=y+h;
  s.atlas[0]=sx; s.atlas[1]=sy; s.atlas[2]=0; s.atlas[3]=depth;
  s.effect[0]=tile_sampled_mode; s.effect[1]=row; s.effect[3]=parent;
  tile_queue.push_back(s); tile_refs+=refs;
  if(profile_frame.active) ++profile_frame.sampled;
  return 1;
}
