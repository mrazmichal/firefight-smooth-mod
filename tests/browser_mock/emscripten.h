#pragma once
// Only the C++ boundary is under test; the real JavaScript bodies are not run.
#define EM_JS(ret, name, args, ...) ret name args;
#define EM_ASYNC_JS(ret, name, args, ...) ret name args;
double emscripten_get_now();
