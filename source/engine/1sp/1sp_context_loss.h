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

// Reconstruction is not presentation readiness. Only an explicit complete
// redraw of the same scene generation may authorize presentation.
class ReconstructionGate {
  enum class State { normal, lost, awaiting_redraw, redraw, ready };
  State state=State::normal;
  unsigned long long generation=0;
public:
  void lost() { state=State::lost; generation=0; }
  bool awaiting_rebuild() const { return state==State::lost; }
  bool rebuilt(unsigned long long next) {
    if(state!=State::lost || !next) return false;
    generation=next;
    state=State::awaiting_redraw;
    return true;
  }
  bool needs_redraw(unsigned long long current) const {
    return state==State::awaiting_redraw && current==generation;
  }
  // Call only after initializing the entire reconstructed scene.
  bool begin_redraw(unsigned long long current) {
    if(state!=State::awaiting_redraw || current!=generation) return false;
    state=State::redraw;
    return true;
  }
  void abort_redraw() {
    if(state==State::redraw) state=State::awaiting_redraw;
  }
  bool complete_redraw(unsigned long long current) {
    if(state!=State::redraw || current!=generation) return false;
    state=State::ready;
    return true;
  }
  // Consume recovery protection only after a successful submission of
  // the reconstructed generation. Future ordinary resizes are then legal.
  bool presented(unsigned long long current) {
    if(state!=State::ready || current!=generation) return false;
    state=State::normal;
    generation=0;
    return true;
  }
  bool can_present(unsigned long long current) const {
    return state==State::normal || (state==State::ready && current==generation);
  }
};
}
