#pragma once

namespace ff_render {
// The page's loss flag is sticky, even if WebGL restores before C++ resumes.
// Retire direct GL ownership once, but continue to reject all later frames.
// SDL/non-GL callers may also have a lost browser context; do not resume them.
template<class Retire>
bool retire_lost_context(bool lost, int& active, Retire retire)
{
  if(!lost) return false;
  if(active) {
    active=0;
    retire();
  }
  return true;
}
}
