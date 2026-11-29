#ifndef FF_1SP_SUBPIXEL_SHADER_H
#define FF_1SP_SUBPIXEL_SHADER_H

// GL 3.3 / ES 3.0 fragment body; the presenter supplies the version header.
// The CPU bins ordered draw commands in 16x16 source-pixel tiles. Each sample
// retains its integer palette index until all operations have been applied.
static const char* ff_subpixel_fragment=R"GLSL(
#ifdef GL_ES
precision highp isampler2D;
precision highp usampler2D;
#endif
uniform sampler2D base_image;
uniform sampler2D palette;
uniform isampler2D commands;
uniform usampler2D pixels;
uniform usampler2D tables;
uniform usampler2D bins;
uniform usampler2D refs;
uniform vec2 size;
uniform int grid;
in vec2 uv;
out vec4 color;

ivec2 packed_coord(int i,int width) { return ivec2(i%width,i/width); }
ivec4 command(int i) {
  return texelFetch(commands,packed_coord(i,textureSize(commands,0).x),0);
}
uint pixel(int i) {
  return texelFetch(pixels,packed_coord(i,textureSize(pixels,0).x),0).r;
}
uint lut(int i) {
  return texelFetch(tables,packed_coord(i,textureSize(tables,0).x),0).r;
}
uint reference_id(int i) {
  return texelFetch(refs,packed_coord(i,textureSize(refs,0).x),0).r;
}

vec4 composed(vec2 point) {
  float half_step=0.5/float(grid);
  point=clamp(point,vec2(half_step),size-vec2(half_step));
  ivec2 ip=ivec2(floor(point));
  uint dest=uint(texelFetch(base_image,ip,0).r*255.0+0.5);
  uvec2 bin=texelFetch(bins,ip/16,0).rg;
  for (uint n=0u;n<bin.y;++n) {
    int id=int(reference_id(int(bin.x+n)))*4;
    ivec4 rect=command(id);
    ivec4 clip=command(id+1);
    ivec4 params=command(id+2);
    ivec4 effect=command(id+3);
    ivec2 p=ivec2(floor(point-vec2(params.xy)/65536.0));
    if (any(lessThan(p,clip.xy))||any(greaterThanEqual(p,clip.zw))||
        any(lessThan(p,rect.xy))||any(greaterThanEqual(p,rect.xy+rect.zw)))
      continue;
    uint src=uint(effect.z);
    if (params.z>=0) {
      ivec2 local=(p-rect.xy)/params.w;
      uint v=pixel(params.z+local.y*(rect.z/params.w)+local.x);
      if ((v&256u)==0u) continue;
      src=v&255u;
    }
    // Operation values match ff_subpixel::Operation.
    if (effect.x==1) dest=src;
    else if (effect.x==2) dest=lut(effect.y+int(src));
    else if (effect.x==3) dest=lut(effect.y+int(dest));
    else if (effect.x==4) dest=lut(effect.y+int(src*256u+dest));
    else if (effect.x==5) dest=lut(effect.y+int(dest*256u+src));
  }
  return texelFetch(palette,ivec2(int(dest),0),0);
}

void main() {
  float g=float(grid);
  vec2 q=uv*size*g-0.5;
  vec2 j=floor(q), f=q-j;
  vec2 p=(j+0.5)/g;
  vec2 step=vec2(1.0/g,0.0);
  // The four samples are separately composed, including destination-dependent
  // effects. Only their resulting RGB colors are interpolated.
  vec4 a=composed(p), b=composed(p+step.xy);
  vec4 c=composed(p+step.yx), d=composed(p+step.xx);
  color=mix(mix(a,b,f.x),mix(c,d,f.x),f.y);
}
)GLSL";
#endif
