"""Exercise actual fog/cloud presentation methods with a recording Screen."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def body(signature):
    source = (ROOT / "source/game/neutral.cpp").read_text()
    start = source.index(signature)
    return source[start:source.index("\n}", start) + 2]


from check_weather_trace import validate


class WeatherTraceValidatorTest(unittest.TestCase):
    @staticmethod
    def row(layer="fog", native=1, viewport="480,300", offset="80,50",
            exact="0,0", period=None):
        if period is None:
            period = "0,0" if layer == "background-scope" else "320,200"
        return (f"WEATHERTRACE layer={layer} native={native} viewport={viewport} "
                f"offset={offset} item=0 phase=0 anchor=-1,2 fine=0,0 "
                f"exact16={exact} period={period}\n")

    def test_native_expanded_all_layers(self):
        rows = [self.row(layer) for layer in ("fog", "cloud", "background-scope")]
        report = validate(["unrelated log\n", *rows], expanded=True)
        self.assertEqual(report["rows"], 3)
        self.assertEqual(report["matching_layers"],
                         {"fog": 1, "cloud": 1, "background-scope": 1})

    def test_missing_layers_and_wrong_scope(self):
        for rows in ([], [self.row()], [self.row("fog", native=0)],
                     [self.row("fog", offset="0,0")]):
            with self.subTest(rows=rows), self.assertRaisesRegex(ValueError, "missing required"):
                validate(rows, expanded=True)
        for row in (self.row(native=0), self.row(offset="0,0")):
            with self.assertRaisesRegex(ValueError, "missing required"):
                validate([row], required=("fog",), expanded=True)

    def test_legacy_and_subset(self):
        report = validate([self.row(native=0)], required=("fog",), native=False)
        self.assertEqual(report["matching_layers"], {"fog": 1})

    def test_reject_invalid_geometry_and_metadata(self):
        for row, error in (
            (self.row(viewport="0,300"), "invalid viewport"),
            (self.row(period="-1,200"), "invalid weather period"),
            (self.row(native=0, exact="1,0"), "legacy scope"),
            (self.row("background-scope", period="1,1"), "invalid background"),
            (self.row().replace("phase=0", "phase=-1"), "malformed"),
            (self.row().replace("layer=fog", "layer=unknown"), "malformed"),
            (self.row().replace("period=320,200", "period=320"), "malformed"),
        ):
            with self.subTest(row=row), self.assertRaisesRegex(ValueError, error):
                validate([row], required=("fog",))


class WeatherScopeTest(unittest.TestCase):
    def test_weather_scope(self):
        source = r'''
#include "1sp_visual_phase.h"
#include <cassert>
#include <set>
#include <tuple>
#include <vector>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <cstring>
struct Cmd_line {
    inline static int trace=0;
    static int get_int(const char* key,int fallback) { return std::string(key)=="weather_trace"?trace:fallback; }
};
static std::vector<std::string> messages;
template<class... Args> void MESSAGE(const char* fmt,Args... args) {
    char buf[512];
    int n=std::snprintf(buf,sizeof(buf),fmt,args...);
    assert(n>=0 && n<int(sizeof(buf)));
    messages.emplace_back(buf);
}
struct Mp { static constexpr int SX=320,SY=200; };
struct Video { inline static int wide_extra=0; inline static bool upside_down=false; };
struct Screen;
struct Background {
    static constexpr int smooth_margin=16;
    int wx=0,wy=0,visual_fx=0,visual_fy=0;
    double mx=1,my=1;
    int smooth_fine(double,int,int);
    void prepare_visual();
    void set_visual_origin(Screen&,int,int);
};
struct SysSet {
    enum { DETAIL_LEVEL };
    inline static bool detail=true;
    static bool get(int) { return detail; }
};
struct Smooth {
    inline static bool enabled=true;
    inline static int scale=2;
    inline static double dx=0,dy=0;
    inline static double alpha=1;
    static double weather_fraction() { return alpha; }
    static bool active() { return enabled; }
    static int pixels_per_unit() { return scale; }
    static double parallax_delta(double,int,int axis) { return axis?dy:dx; }
    static int ifloor(double x) { return int(std::floor(x)); }
    static int parallax_fine(double m,int w,int a) {
        return -ifloor(scale*parallax_delta(m,w,a)+0.5);
    }
};
namespace ff_render {
enum class Operation { rectangle, effect };
enum class Coordinates { fractional16 };
struct Command {
    Operation op; int view;
    struct Area { int x,y,w,h; } area{};
    ff_render::Coordinates coordinates=ff_render::Coordinates::fractional16;
    bool cpuFractionalGeometry=false;
    int64_t cpuX16=0,cpuY16=0,w16=0,h16=0;
    bool logicalRectangleOrigin=false;
    int64_t logicalX16=0,logicalY16=0;
    unsigned char color=0;
    std::vector<char> lut;
    Command(Operation o,int v):op(o),view(v) {}
};
static std::vector<Command> dots;
static void executeScreenCommand(const Command& c) { dots.push_back(c); }
struct ScopedRenderTarget {
    inline static bool native=true;
    inline static bool cpu_expanded=false;
    inline static int masks=0;
    static bool nativeOwns(int) { return native; }
    static bool expandedWorld(int) { return cpu_expanded; }
    static void worldMargins(int,int& x,int& y) { x=160; y=100; }
    static bool nativeCpuOwns(int) { return cpu_expanded; }
    static void reflectedNightMask(int,int,int,const char*,bool) { ++masks; }
    // This fixture records the CPU mask and striped fallback paths.
    static bool nightSetsAvailable(int) { return false; }
    static void reflectedNightSets(int,const unsigned char*,int,int,int,const unsigned char*) {
        assert(false);
    }
};
}
struct Phase { int l=-4,r=4,u=-3,d=3; };
struct Sprite { Phase p[2]; Phase& operator[](int i) { return p[i]; } };
struct Spr { enum { with_tool,with_tsphard }; };
struct Tool { char conv[256]{}; };
static std::vector<std::tuple<int,int,int,int,int,void*>> night_draws;
struct Screen {
    Screen()=default;
    Screen(unsigned char*,int,int,int,int) {}
    int type=0;
    void cls(int) {}
    Screen(Screen&,int,int,int,int) {}
    int clip_x=0,clip_y=0,clip_w=0,clip_h=0;
    void init_visual_pixels(Screen&,int x,int y,int w,int h) {
        clip_x=x; clip_y=y; clip_w=w; clip_h=h;
    }
    void rectangle(Tool&,int,int,int,int) { assert(false); }
    int ox=17,oy=-23,sx=320,sy=200,visual_offset_x=0,visual_offset_y=0;
    int fx=0,fy=0;
    int real_ox=0,real_oy=0,real_sy=400,real_sx=640;
    std::vector<std::tuple<int,int,int>> plots;
    int convert(int v) const { return v*Smooth::scale; }
    void plot(int color,int x,int y) { plots.emplace_back(x,y,color); }
    long long dx=0,dy=0;
    struct Draw { int x,y,phase,fx,fy; long long dx,dy; };
    std::vector<Draw> draws;
    int render_view() const { return 1; }
    void origin(int x,int y) { ox=x; oy=y; }
    void set_fine(int,int,int x,int y) { fx=x; fy=y; dx=dy=0; }
    void set_fine_exact(int,int,int x,int y,long long a,long long b) {
        fx=x; fy=y; dx=a; dy=b;
    }
    void clear_fine() { fx=fy=0; dx=dy=0; }
    void shape(int x,int y,Sprite&,int phase,int,void* tool) {
        if(clip_w) night_draws.emplace_back(clip_x,clip_y,clip_w,clip_h,phase,tool);
        assert(!ox && !oy);
        draws.push_back({x,y,phase,fx,fy,dx,dy});
    }
    void put(int x,int y,Sprite& s,int p,int mode,void* tool) {
        shape(x,y,s,p,mode,tool);
    }
};
struct Rain {
    struct Particle { int x,y,visual_dx,visual_dy; };
    Particle dott[1]{};
    int weather_level=2,dottsize=1,ltime=100,counter=1,color=42;
    Tool flash[2]; Tool* tool[2]={&flash[0],&flash[1]};
    void draw_object(Screen&,int);
};
struct Night {
    int status=0;
    Tool layers[2]; Tool* tools[2]={&layers[0],&layers[1]};
    Sprite sprite;
    std::vector<unsigned char> set_map,set_table;
    int set_key[5]={-1,-1,-1,-1,-1};
    bool set_ok=false;
    int get_phases_num() { return 2; }
    Sprite& get_sprite() { return sprite; }
    void draw_object(Screen&,int);
};
struct Fog {
    int x=0,y=0,visual_x=0,visual_y=0,visual_fx=0,visual_fy=0;
    int xsize=320,ysize=200,wx=0,wy=0;
    double mx=1,my=1;
    void* tools[2]={};
    Sprite sprite;
    int get_phases_num() { return 2; }
    Sprite& get_sprite() { return sprite; }
    void prepare_visual();
    void draw_object(Screen&,int);
};
struct Cloud {
    struct Elm { int x,y; float vx,vy; int spr; };
    struct VisualOffset { int fx,fy; };
    Elm cloud[2]={{0,0,1.2f,1.7f,0},{10,20,1.7f,1.2f,1}};
    VisualOffset visual_offsets[2]{};
    int max=2,overscan=10,wx=0,wy=0,tsp=0;
    double mx=1,my=1;
    Sprite sprite;
    Sprite& get_sprite() { return sprite; }
    void prepare_visual();
    void draw_object(Screen&,int);
};
'''
        for signature in ("static void weather_margins(", "static bool weather_trace_enabled(",
                          "static void weather_trace_copy(", "void Fog::prepare_visual(",
                          "void Fog::draw_object(", "void Cloud::prepare_visual(",
                          "void Cloud::draw_object(", "void Background::prepare_visual(",
                          "void Background::set_visual_origin(", "int Background::smooth_fine(",
                          "template<class Particle>\nstatic void draw_weather_wide(",
                          "void Rain::draw_object(", "void Night::draw_object("):
            source += "\n" + body(signature) + "\n"
        source += r'''
using Key=std::tuple<int,int,int>;
static void restored(const Screen& s) {
    assert(s.ox==17 && s.oy==-23 && !s.fx && !s.fy && !s.dx && !s.dy);
}
static std::set<Key> expected_copies(int x,int y,int px,int py,int ex,int ey,int phase) {
    std::set<Key> out;
    // Independent brute-force periodic enumeration, not weather_repeats.
    for(int i=-12;i<=12;++i) for(int j=-12;j<=12;++j) {
        int a=x+i*px,b=y+j*py;
        if(a>=-ex-20 && a<320+ex+20 && b>=-ey-19 && b<200+ey+19)
            out.emplace(a,b,phase);
    }
    return out;
}
int main() {
    {
        Screen s; Night night;
        ff_render::ScopedRenderTarget::cpu_expanded=true;
        night.draw_object(s,0);
        assert(ff_render::ScopedRenderTarget::masks==2);
        assert(s.draws.empty());
        restored(s);
        ff_render::ScopedRenderTarget::cpu_expanded=false;
    }
    for(int scale:{2,4,6,8}) for(double delta:{-640.125,-320.0,-0.125,0.0,0.125,320.0,640.125}) {
        Smooth::scale=scale; Smooth::dx=delta; Smooth::dy=-delta;
        for(int anchor:{0,1,319}) {
            Fog f; f.x=anchor; f.y=anchor%200;
            f.prepare_visual();
            for(bool expanded:{false,true}) {
                Screen s;
                Video::wide_extra=0;
                if(expanded) { s.sx=480; s.sy=300; s.visual_offset_x=80; s.visual_offset_y=50; }
                f.draw_object(s,0);
                restored(s);
                const long long unit=scale*65536LL;
                const long long dx=static_cast<long long>(-unit*delta),dy=-dx;
                // Brute-force equivalent periodic anchor in [0, period).
                int x=f.x,y=f.y;
                while(x*unit+dx<0) x+=320;
                while(x*unit+dx>=320*unit) x-=320;
                while(y*unit+dy<0) y+=200;
                while(y*unit+dy>=200*unit) y-=200;
                std::set<Key> want,got;
                for(int phase=0;phase<2;++phase) {
                    if(expanded) {
                        auto copies=expected_copies(x,y,320,200,80,50,phase);
                        want.insert(copies.begin(),copies.end());
                    } else for(int i:{0,-1}) for(int j:{0,-1})
                        want.emplace(x+i*320,y+j*200,phase);
                }
                for(auto d:s.draws) {
                    assert(d.dx==dx && d.dy==dy);
                    assert(got.emplace(d.x,d.y,d.phase).second);
                }
                assert(got==want);
                assert(f.x==anchor && f.y==anchor%200);
            }
        }
    }
    for(int scale:{2,4,6,8}) for(double delta:{-1.125,-0.125,0.0,0.125,1.125}) {
        Smooth::scale=scale; Smooth::dx=delta; Smooth::dy=-delta;
        Cloud c;
        c.prepare_visual();
        for(bool native:{false,true}) for(bool expanded:{false,true}) {
            ff_render::ScopedRenderTarget::native=native;
            Screen s;
            if(expanded) { s.sx=480; s.sy=300; s.visual_offset_x=80; s.visual_offset_y=50; }
            c.draw_object(s,0);
            restored(s);
            std::set<Key> want,got;
            for(int i=0;i<2;++i) {
                const auto& t=c.cloud[i];
                if(expanded) {
                    auto copies=expected_copies(t.x,t.y,340,220,80,50,i);
                    want.insert(copies.begin(),copies.end());
                } else want.emplace(t.x,t.y,i);
            }
            for(auto d:s.draws) {
                auto& t=c.cloud[d.phase];
                assert(d.fx==-int(std::floor(scale*t.vx*delta+0.5)));
                assert(d.fy==-int(std::floor(scale*t.vy*(-delta)+0.5)));
                assert(d.dx==(native?static_cast<long long>(-scale*65536.0*t.vx*delta):0));
                assert(d.dy==(native?static_cast<long long>(scale*65536.0*t.vy*delta):0));
                assert(got.emplace(d.x,d.y,d.phase).second);
            }
            assert(got==want);
            assert(c.cloud[0].x==0 && c.cloud[0].y==0 && c.cloud[1].x==10 && c.cloud[1].y==20);
        }
    }
    // Clamp independently on each axis, including either side of the limit.
    for(int scale:{2,4,6,8}) for(double delta:{-32.,-16.125,-16.,-15.875,0.,15.875,16.,16.125,32.}) {
        Smooth::scale=scale; Smooth::dx=delta; Smooth::dy=-delta;
        Background bg;
        bg.prepare_visual();
        for(bool native:{false,true}) {
            ff_render::ScopedRenderTarget::native=native;
            Screen s;
            bg.set_visual_origin(s,-16,-16);
            const int limit=16*scale;
            assert(s.fx==std::clamp(-int(std::floor(scale*delta+0.5)),-limit,limit));
            assert(s.fy==std::clamp(-int(std::floor(-scale*delta+0.5)),-limit,limit));
            const long long exact=static_cast<long long>(std::clamp(-delta,-16.,16.)*scale*65536);
            assert(s.dx==(native?exact:0) && s.dy==(native?-exact:0));
        }
    }
    // Expanded background tiles must cover the entire requested extent exactly
    // once, including odd viewport sizes and offsets spanning multiple periods.
    for(int period:{1,7,32,319,640}) for(int extent:{1,200,321,480,641})
        for(int offset:{-1281,-640,-1,0,1,319,640,1281}) {
            std::vector<int> coverage(extent);
            ff_render::background_repeats(offset,period,extent,[&](int source) {
                for(int pixel=0;pixel<extent;++pixel)
                    if(pixel+source>=0 && pixel+source<period) ++coverage[pixel];
            });
            for(int count:coverage) assert(count==1);
        }
    // Exercise the real particle emitter shared by Rain and Snow.
    struct Particle { int x,y,visual_dx,visual_dy; };
    for(int scale:{2,4,6,8}) for(double alpha:{0.,0.25,0.5,0.75,1.})
      for(int margin:{0,1,80,400}) for(bool flipped:{false,true})
      for(bool native:{false,true}) {
        Smooth::scale=scale; Smooth::alpha=alpha;
        Video::upside_down=flipped; Video::wide_extra=0;
        ff_render::ScopedRenderTarget::native=native;
        Screen s; s.sx=320+2*margin; s.sy=200+2*margin;
        s.visual_offset_x=margin; s.visual_offset_y=margin;
        s.real_ox=margin*scale; s.real_oy=margin*scale; s.real_sy=s.sy*scale;
        const Particle particles[]={{0,0,1,1},{319,199,-1,-1},{17,29,0,0}};
        ff_render::dots.clear();
        draw_weather_wide(s,42,particles,3);
        const int64_t unit=int64_t(scale)*65536;
        using Pos=std::tuple<int64_t,int64_t>;
        std::multiset<Pos> want,got;
        const bool exact=native&&(alpha<1.||margin);
        for(const auto& p:particles) {
          // Enumerate the unwrapped previous/current interpolant, without
          // calling the production wrap or copy helpers.
          const double x=p.x-(exact?1.-alpha:0.)*p.visual_dx;
          const double y=p.y-(exact?1.-alpha:0.)*p.visual_dy;
          for(int i=-5;i<=5;++i) for(int j=-5;j<=5;++j) {
            double a=x+320*i,b=y+200*j;
            if(a+(exact?1.:0.) < -margin || b+(exact?1.:0.) < -margin ||
               (exact&&(a+1<=-margin||b+1<=-margin)) ||
               a>=320+margin||b>=200+margin) continue;
            if(exact) want.emplace(int64_t(s.real_ox)*65536+int64_t(a*unit),
                flipped?int64_t(s.real_sy-s.real_oy-scale)*65536-int64_t(b*unit):
                        int64_t(s.real_oy)*65536+int64_t(b*unit));
            else want.emplace(int64_t(a),int64_t(b));
          }
        }
        for(const auto& c:ff_render::dots) {
            assert(exact && c.op==ff_render::Operation::rectangle && c.view==1);
            assert(c.logicalRectangleOrigin && c.area.x==0 && c.area.y==0);
            assert(c.area.w==scale && c.area.h==scale && c.color==42);
            got.emplace(c.logicalX16,c.logicalY16);
        }
        for(const auto& p:s.plots) {
            assert(!exact && std::get<2>(p)==42);
            got.emplace(std::get<0>(p),std::get<1>(p));
        }
        assert(got==want);
        restored(s);
      }
    Video::upside_down=false;
    // Call the actual expanded lightning and night methods. Odd extents
    // deliberately place the centered stock image at half-world boundaries.
    for(int scale:{2,4,6,8}) for(int w:{321,400,481})
      for(int h:{201,250,301}) for(int status:{0,1,2}) {
        Smooth::scale=scale;
        Screen s; s.sx=w; s.sy=h;
        s.real_sx=w*scale; s.real_sy=h*scale;
        s.real_ox=(w-320)*scale/2; s.real_oy=(h-200)*scale/2;
        s.visual_offset_x=(w-320+1)/2; s.visual_offset_y=(h-200+1)/2;
        Rain rain;
        for(int i=0;i<256;++i) {
          rain.flash[0].conv[i]=char(i);
          rain.flash[1].conv[i]=char(255-i);
        }
        for(int time:{75,76}) {
          rain.ltime=time;
          ff_render::dots.clear();
          rain.draw_object(s,0);
          assert(ff_render::dots.size()==1);
          const auto& c=ff_render::dots.front();
          assert(c.op==ff_render::Operation::effect && c.view==1);
          assert(c.area.x==0 && c.area.y==0 &&
                 c.area.w==s.real_sx && c.area.h==s.real_sy);
          assert(c.lut.size()==256);
          for(int i=0;i<256;++i)
            assert(c.lut[i]==rain.flash[time>75?0:1].conv[i]);
          assert(rain.ltime==time && rain.counter==1 && rain.weather_level==2);
          restored(s);
        }
        Night night; night.status=status;
        night_draws.clear();
        night.draw_object(s,0);
        // Accumulate rectangular clip coverage using a difference grid.
        // Each enabled phase must cover every physical pixel exactly once.
        const int stride=s.real_sx+1;
        for(int phase=0;phase<2-status;++phase) {
          std::vector<int> coverage(size_t(stride)*(s.real_sy+1));
          for(auto [x,y,cw,ch,p,tool]:night_draws) if(p==phase) {
            assert(x>=0 && y>=0 && cw>0 && ch>0 &&
                   x+cw<=s.real_sx && y+ch<=s.real_sy);
            assert(tool==night.tools[phase+status]);
            ++coverage[y*stride+x]; --coverage[y*stride+x+cw];
            --coverage[(y+ch)*stride+x]; ++coverage[(y+ch)*stride+x+cw];
          }
          for(int y=0;y<s.real_sy;++y) for(int x=0;x<s.real_sx;++x) {
            int& v=coverage[y*stride+x];
            if(x) v+=coverage[y*stride+x-1];
            if(y) v+=coverage[(y-1)*stride+x];
            if(x&&y) v-=coverage[(y-1)*stride+x-1];
            assert(v==1);
          }
        }
        if(status==2) assert(night_draws.empty());
        assert(night.status==status);
        restored(s);
      }
    // Trace must be silent by default and exactly match recorded draw commands.
    ff_render::ScopedRenderTarget::native=true;
    Smooth::scale=2; Smooth::dx=0.125; Smooth::dy=-0.125;
    Fog tf; Cloud tc; tf.prepare_visual(); tc.prepare_visual();
    for(int enabled:{0,1}) {
        Cmd_line::trace=enabled;
        Screen ts;
        ts.sx=480; ts.sy=300; ts.visual_offset_x=80; ts.visual_offset_y=50;
        messages.clear();
        tf.draw_object(ts,0);
        const auto fog_count=ts.draws.size();
        tc.draw_object(ts,0);
        assert(fog_count>0 && ts.draws.size()>fog_count);
        assert(messages.size()==(enabled?ts.draws.size():0));
        for(size_t i=0;i<messages.size();++i) {
            const auto& d=ts.draws[i];
            const std::string fields=" anchor="+std::to_string(d.x)+","+std::to_string(d.y)+
              " fine="+std::to_string(d.fx)+","+std::to_string(d.fy)+
              " exact16="+std::to_string(d.dx)+","+std::to_string(d.dy);
            assert(messages[i].find(fields)!=std::string::npos);
            assert(messages[i].find(i<fog_count?"layer=fog":"layer=cloud")!=std::string::npos);
            assert(messages[i].find("native=1 viewport=480,300 offset=80,50")!=std::string::npos);
        }
        restored(ts);
        if(enabled) for(const auto& message:messages) std::puts(message.c_str());
        messages.clear();
        Background bg; bg.prepare_visual(); bg.set_visual_origin(ts,-16,-16);
        assert(messages.size()==size_t(enabled));
        if(enabled) {
            assert(messages[0].find("layer=background-scope")!=std::string::npos);
            std::puts(messages[0].c_str());
        }
    }
    Cmd_line::trace=0;
    SysSet::detail=false;
    Fog f; Cloud c; Screen s;
    f.draw_object(s,0); c.draw_object(s,0);
    assert(s.draws.empty()); restored(s);
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "weather.cpp"
            exe = Path(tmp) / "weather"
            src.write_text(source)
            subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                            "-fsanitize=undefined", "-fno-sanitize-recover=all",
                            "-I", str(ROOT / "source/engine/1sp"), str(src), "-o", str(exe)],
                           check=True, timeout=30)
            result = subprocess.run([str(exe)], check=True, timeout=30,
                                    capture_output=True, text=True)
            report = validate(result.stdout.splitlines(), expanded=True)
            self.assertGreater(report["matching_layers"]["fog"], 0)
            self.assertGreater(report["matching_layers"]["cloud"], 0)


if __name__ == "__main__":
    unittest.main()
