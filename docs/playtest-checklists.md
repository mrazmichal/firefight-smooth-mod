# Playtest checklists (C, D, E)

Block acceptance agreed by Michal on 2026-12-01 (see "Zjednodušená akceptace" in [implementation_plan.md](../implementation_plan.md)). One playtest of 10–15 minutes per block replaces separate evidence for each ID. Write the result as one line in the ledger: revision, platform, PASS/FAIL per item, and a note or screenshot for each FAIL.

Common setup: a desktop build of the tested revision, an ordinary mission (brown 1 unless stated), the FPS counter on (`` ` ``). A FAIL on one item reopens only the IDs listed with it.

## Block C: geometry and smoothness (C07, C10, C11, C13, C15)

Run: `firefight --renderer gpu --smooth 2`, then the same with `--renderer cpu`.

1. Fly in straight lines and in circles for 1 minute. The terrain, buildings and enemies don't shake against each other, and the ship doesn't jitter against the camera. (C10, C11)
2. Fly slowly along a terrain edge or a road. No seams, gaps or one-pixel jumps between tiles. (C11)
3. In a mission with fog or clouds (gray or white), the background, fog and clouds move smoothly at their own speeds with no jumps at the wrap. (C13)
4. Switch between a window and full screen, resize the window, minimise it and restore it. The picture keeps its aspect, the letterbox is right, and the mouse hits where it points. (C07)
5. GPU and CPU look the same in items 1–3, apart from the expected subpixel smoothness. (C15, visual part)

## Block D: zoom and weather (D04, D06, D07)

Run: `firefight --renderer gpu --zoom 150 --widescreen 1`, then `--zoom 125`.

1. Fly to all four edges of the level. No empty strips at the screen edges, and the background, fog and clouds wrap without seams. (D04)
2. A mission with snow (white world): snow covers the whole view, moves smoothly with the camera and respawns at the edges without gaps. (D06)
3. A mission with rain and night or lightning: the flash and the darkness cover the whole view, including the strips added by zoom and widescreen. (D07)
4. The upper HUD, system messages and FPS scale from the top edge. Portrait dialogue scales from the lower left and mission objectives from the lower center. Radar and the aim marker scale at their world positions.

## Block E: prediction (E01, E02, E04–E08, E11, E12)

Run: `firefight --renderer gpu --smooth 2 --presentation 2`, then with `--renderer cpu`.

1. Tap and hold the arrow keys and WASD. The ship reacts with no extra delay, and a short tap is not lost or doubled. (E01, E04)
2. Steer with the mouse. Turning and stopping follow the mouse with no lag or overshoot. (E02, E06)
3. Turn quickly in both directions. The ship turns the shorter way, and its shadow and engine flames stay with it. (E06)
4. While flying, the camera and the ship don't drift apart, including at an abrupt stop. (E05)
5. Pause, open the menu, switch to another window and back, then restart the mission. The ship doesn't jump and nothing from before the break is replayed. (E07)
6. Watch an attract demo: no visible prediction, and the demo runs normally. (E08)
7. Finish or fail the mission. The outcome matches the same play without `--presentation 2`, and nothing in the game behaves differently with prediction on. (E11, E12)
