# Role cleanup plan (branch `final`)

Goal: drop the CPU↔GPU ownership state machine that only the removed
"synchronized" path needed. GPU is the only normal renderer; the CPU backend
stays (collisions, headless tests, SDL fallback). **No behaviour change, no
golden file changes.** Every step must keep `gpu_gl_test` and all ctest tests
green in CI.

## Facts (checked at f9f4e4e)

- `Role::synchronized` is used only by `tests/gpu_gl_test.cpp` `ownership_commands()`
  and by the members it calls: `SurfaceStorage::uploaded/readback/readbackPacked`
  (`1sp_render.h`), `GpuBackend::beginSeeded/endReadback` (`1sp_gpu_backend.h`).
  Production never creates a synchronized surface.
- Without it, `Authority::both` can never happen, and the authority is fully
  determined by the role plus one flag:
  `Role::cpu` → `cpu` (or `invalid` after `invalidateExternal`);
  `Role::visual` → `invalid` until `gpuWritten`, `gpu` until `invalidateGpu`.
- `vd_gl_scene_seed` (and its counter `scene_seeds`) is used only by `beginSeeded`.
  `vd_gl_scene_begin_seeded` **stays**: `GpuBackend::presentView` uses it.
- `Role { cpu, visual }` stays (two real kinds of surface; ~40 test lines use it).

## Commit 1 — remove the synchronized path

`source/engine/1sp/1sp_render.h`
- `enum class Role { cpu, visual, synchronized };` → `enum class Role { cpu, visual };`
- Delete the members `uploaded()`, `readback(...)` and `readbackPacked(...)`
  with their comments.

`source/engine/1sp/1sp_gpu_backend.h`
- Delete `void beginSeeded(SurfaceView root) {...}` and `void endReadback() {...}`
  with the comment lines directly above each.

`tests/gpu_gl_test.cpp`: replace the whole body of `static int ownership_commands()` with:

```cpp
static int ownership_commands()
{
  using namespace ff_render;
  auto storage=std::make_shared<SurfaceStorage>(7,5,7,Role::visual);
  auto root=SurfaceView(storage);
  GpuBackend backend;
  backend.begin(root,9);
  if(storage->authority()!=Authority::gpu) return 45;
  {
    const auto generation=storage->generation();
    const auto scene=vd_gl_scene_generation();
    GpuBackend contender;
    auto other=std::make_shared<SurfaceStorage>(9,7,9,Role::visual);
    try { contender.begin(root,0); return 71; } catch(const std::logic_error&) {}
    try { contender.begin(SurfaceView(other),0); return 72; } catch(const std::logic_error&) {}
    if(storage->generation()!=generation || vd_gl_scene_generation()!=scene ||
       storage->authority()!=Authority::gpu || backend.capture()[0]!=9) return 73;
  }
  try { root.cpuRead(); return 46; } catch(const std::logic_error&) {}
  Command rect(Operation::rectangle,root);
  rect.area={1,2,4,2}; rect.color=77; backend.execute(rect);
  if(backend.capture()[2*7+1]!=77 || backend.capture()[0]!=9) return 48;
  // Destroy the indexed target while a pass owns it; the pass and its
  // views are dead afterwards, and a new pass on the storage starts clean.
  vd_gl_scene_free();
  try { backend.execute(rect); return 50; } catch(const std::logic_error&) {}
  if(storage->authority()!=Authority::invalid) return 51;
  try { root.validate(); return 53; } catch(const std::logic_error&) {}
  backend.begin(SurfaceView(storage),12);
  if(backend.capture()[0]!=12) return 54;
  backend.end();
  return 0;
}
```

Check: `grep -rn "synchronized\|beginSeeded\|endReadback\|readbackPacked\|uploaded()" source tests`
→ no hits. Commit: `final cleanup 6a: remove synchronized surfaces (seed/readback path)`.

## Commit 2 — replace `Authority` with one flag

`source/engine/1sp/1sp_render.h`, class `SurfaceStorage`:
- Delete `enum class Authority { cpu, gpu, both, invalid };`.
- Member `Authority authority_;` → `bool live_;`
- Constructor 1 initializer `authority_(role==Role::visual?Authority::invalid:Authority::cpu),`
  → `live_(role==Role::cpu),`
- Constructor 2 (borrowed) `authority_(Authority::cpu)` → `live_(true)`
- `invalidateExternal`: `authority_=Authority::invalid;` → `live_=false;`
- Replace `Authority authority() const { return authority_; }` with:
  ```cpp
  // A CPU surface is live while its bytes are usable; a visual surface
  // while a GPU pass owns it.
  bool valid() const { return live_; }
  bool gpuOwned() const { return role_==Role::visual && live_; }
  ```
- `cpuRead`: condition → `if(role_!=Role::cpu || !live_)` (same message).
- `cpuWrite`: → `uint8_t* cpuWrite() { return const_cast<uint8_t*>(cpuRead()); }`
- `gpuWritten`: body after the throw → `live_=true;`
- `invalidateGpu`: replace the `authority_=...` statement with `live_=false;`
  (keep `if(role_==Role::cpu) return;` and `++generation_;`).

Rewrite every other use with exactly this table (nothing else changes):

| Old | New |
|---|---|
| `X->authority()!=Authority::invalid` / `X.storage->authority()!=ff_render::Authority::invalid` | `X->valid()` / `X.storage->valid()` |
| `X->authority()==Authority::invalid` | `!X->valid()` |
| `X->authority()!=Authority::gpu` | `!X->gpuOwned()` |
| `X->authority()==Authority::gpu` | `X->gpuOwned()` |

Sites: `1sp_gpu_backend.h` (`validatePass`, `validateRoot`, `NativeCommandBackend::validate`),
`1sp_vdrv.cpp` (resize check, ~line 327), `tests/gpu_gl_test.cpp` (all
`authority()` lines, including the new `ownership_commands`).

Check: `grep -rn "Authority\|authority" source tests` → no hits.
Commit: `final cleanup 6b: replace surface Authority with a live flag`.

## Commit 3 — remove the unused scene seed

- `1sp_gl.h`: delete the `vd_gl_scene_seed` declaration; in `VdGlFrameTransfers`
  drop `scene_seeds=0, ` (the line becomes `std::uint64_t legacy_uploads=0, scene_readbacks=0;`).
- `1sp_gl.cpp`: delete the comment line `// Seed an inactive scene ...` and the
  function `vd_gl_scene_seed`. Keep `vd_gl_scene_begin_seeded`.
- `1sp_vdrv.cpp` `same_frame_transfers`: delete `a.scene_seeds==b.scene_seeds &&`.
- `tests/gpu_gl_test.cpp`: delete every `X.scene_seeds!=Y.scene_seeds ||`
  (and `||` neighbours so the condition stays valid; 8 sites). Never remove
  another comparison.

Check: `grep -rn "scene_seed" source tests` → no hits.
Commit: `final cleanup 6c: remove the unused scene seed`.

## Procedure

1. Before each push: `git fetch origin final && git rebase origin/final`.
2. Optional local check (no SDL here): `printf '#include "1sp_gpu_backend.h"\nint main(){}\n' > /tmp/t.cpp && g++ -std=c++20 -fsyntax-only -Isource/engine/1sp -Isource/engine/common /tmp/t.cpp`.
3. Push after each commit (`git push origin final`) or after all three; CI
   (Linux job runs `gpu_gl_test` under Mesa) decides. No golden file may change:
   `git diff origin/final --stat -- tests/golden data music` must stay empty.
4. If a step needs a judgement not in this plan, or CI fails twice, stop and
   report the exact error.
