#include "1sp_renderer_config.h"
using namespace RendererConfig;
int main() {
    if (resolve(nullptr,nullptr,true,false).requested != Mode::cpu) return 1;
    if (resolve("gpu","CPU",true,false).requested != Mode::cpu) return 2;
    if (resolve("auto",nullptr,false,false).gl) return 3;
    if (parse("GPU") != Mode::gpu || parse("bad") != Mode::invalid) return 4;
    if (!resolve("cpu","gpu",true,true).strict) return 5;
    return 0;
}
