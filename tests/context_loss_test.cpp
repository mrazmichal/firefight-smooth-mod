#include "1sp_context_loss.h"
#include <cassert>

int main()
{
  using ff_render::retire_lost_context;
  int active=1, discarded=0;
  auto retire=[&] {
    assert(!active); // no reentrant call can still use GL ownership
    ++discarded;
  };
  assert(!retire_lost_context(false,active,retire));
  assert(active==1 && discarded==0);
  assert(retire_lost_context(true,active,retire));
  assert(active==0 && discarded==1);
  // A second frame, or subsequent shutdown, must still see the sticky loss,
  // but must not destroy the same context again.
  assert(retire_lost_context(true,active,retire));
  assert(active==0 && discarded==1);
  int sdl_active=0;
  assert(retire_lost_context(true,sdl_active,retire));
  assert(discarded==1);
  assert(!retire_lost_context(false,sdl_active,retire));
  assert(discarded==1);
}
