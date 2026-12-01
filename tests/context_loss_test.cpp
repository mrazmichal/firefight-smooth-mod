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

  ff_render::ReconstructionGate gate;
  assert(gate.can_present(1));
  assert(!gate.complete_redraw(1));
  gate.lost();
  assert(!gate.can_present(1));
  assert(!gate.rebuilt(0));
  assert(gate.rebuilt(2));
  assert(!gate.rebuilt(3));
  assert(!gate.can_present(2));
  assert(!gate.complete_redraw(1));
  assert(!gate.can_present(2));
  assert(!gate.complete_redraw(2));
  assert(!gate.begin_redraw(1));
  assert(gate.begin_redraw(2));
  assert(!gate.begin_redraw(2));
  assert(!gate.can_present(2));
  gate.abort_redraw();
  assert(!gate.complete_redraw(2));
  assert(gate.begin_redraw(2));
  assert(gate.complete_redraw(2));
  assert(gate.can_present(2));
  assert(!gate.can_present(3));
  assert(!gate.presented(3));
  assert(!gate.can_present(3));
  assert(gate.presented(2));
  assert(gate.can_present(3));
  assert(!gate.presented(2));
  gate.lost();
  assert(!gate.can_present(2));
  assert(!gate.complete_redraw(2));
  assert(gate.rebuilt(3));
  assert(!gate.can_present(3));
  assert(gate.begin_redraw(3));
  gate.lost(); // loss during reconstruction
  assert(!gate.complete_redraw(3));
  assert(!gate.presented(3));
  assert(!gate.can_present(3));
}
