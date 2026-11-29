# Active prediction implementation
1. Add opt-in presentation=2 (0 interpolation, 1 extrapolation) without changing smooth=2 scheduling.
2. Read live keyboard/mouse bindings without consuming Eem events. Unsupported controller input falls back.
3. Copy only Posit/Turn/Move value state into a detached motion object; reuse original fixed-point methods. No Object/Listmanager/Sound/RNG or gameplay methods.
4. Important: original Game::run_service calls ship go before steering. For responsive visual translation, deliberately anticipate the next steering result before integrating the forecast; this is a visual approximation, not an exact next tick. Camera uses next go's existing ScrCatch offset. Blend current confirmed and predicted endpoint for elapsed fraction.
5. Use renderer-only heading and position, snap at each tick; disable for demos, multiplayer, pause, menus, unusual ship modes and camera shake. Keep non-player positions extrapolated in B only; C uses interpolation for others initially.
6. Record forecast endpoint error against the next confirmed snapshot; test CI and manually compare browser modes. Do not claim determinism or visual quality until verified.
