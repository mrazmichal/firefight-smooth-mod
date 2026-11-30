# Detailní implementační plán CPU → CPU/GPU

Živý pracovní checklist pro větev `cpuGpuIntegrationMerge`. Navazuje na [merge_plan.md](merge_plan.md) a rozepisuje [aktivní integrační plán](docs/cpu-gpu-integration-merge-plan.md) do malých ověřitelných kroků. Donor je fixován na `6396392`, auditovaný recipient `0a84c36`, společný předek `df3491a`. Vytvořeno 2026-11-30.

## Aktuální stav

- Celkem: 101 kroků; DONE: 19; TODO: 75; IN_PROGRESS: 0; BLOCKED: 0; IMPLEMENTED: 1; VERIFYING: 6; DEFERRED: 0.
- Implementační progres: 26/101 (25.7 %).
- Akceptovaný progres: 19/101 (18.8 %). Jde o počet kroků, nikoli odhad zbývající práce.
- Aktuální krok: **C07**. A01 je pouze ověřená identita blobů, nikoli build nebo runtime akceptace.
- GPU-first: A–F. G je samostatná P2 etapa po akceptaci A–F; původní aktivní plán ji považuje za volitelnou. Pokud uživatel rozhodne G odložit, zaznamenat důvod a pokračovat H; G kroky označit DEFERRED, nikoli DONE.
- Žádný nový produkční kód ani testy nebyly při tvorbě tohoto checklistu provedeny.

## Pravidla práce a aktualizace

1. Číst AGENTS.md, CLAUDE.md a oba nadřazené plány. Pracovat pouze na cílové větvi. Tento seznam je detailní rozpad, nikoli paralelní fronta úkolů; v nadřazeném plánu udržovat jen souhrn milestone.
2. Dodržet pořadí implementace, nikoli pořadí dokončení CI. Nejvýše jeden IN_PROGRESS, více IMPLEMENTED/VERIFYING současně. Po dokončení kódu pokračovat nejbližším bezpečným krokem, pokud jeho skutečné závislosti existují a výsledek čekajícího testu není nutný. Zaznamenat důvod pokračování. Nepřeskakovat chybějící implementační závislosti; schválené odložení G zůstává výjimkou. Při skutečném blockeru zastavit jen závislou práci.
3. Před změnou porovnat aktuální implementaci s donorem. Pokud již splňuje kritéria, nepsat duplicitní kód; doložit a označit DONE.
4. Stav: TODO = nezačato; IN_PROGRESS = rozpracováno; IMPLEMENTED = kód existuje, akceptace ještě neprošla; VERIFYING = ověřování bylo zadáno a čeká na výsledek; DONE = splněné kritérium a skutečný důkaz; BLOCKED = konkrétní překážka; DEFERRED = výslovně odloženo, nezapočítává se jako hotovo.
5. Každý řádek má stabilní ID, stav a pole Evidence. Při změně stavu aktualizovat stejný řádek: commit/revize, přesný test/příkaz a výsledek nebo konkrétní blocker a další akci. U vizuálních kontrol uvést konfiguraci, scénu a odkaz na log/screenshot, pokud existuje. Nezakládat per-commit deník. Přepočítat souhrn i aktuální ID.
6. Malý krok je jednotka sledování, nikoli povinný commit ani samostatný test. Priorita je dokončit merge a použitelné funkce. Seskupovat související změny a ověření, používat existující cílené testy jen tam, kde přinášejí hodnotu; žádné nové testovací frameworky ani kompletní matice po každé změně. Úplná existující matice až H. Bez dostupného důkazu IMPLEMENTED/VERIFYING, nikoli vymyšlené PASS.
7. Neměnit simulaci (33 ms, RNG, activation, collisions, input assignment, demos/network), goldens, default renderer, main, donor ani deployment. Zachovat strict GPU bez fallbacku, GPU ownership, jeden ff_render/Smooth a browser pacing. Žádné hromadné merge/cherry-pick.
8. Při zjištění nové práce vložit podkrok s ID např. C05a, kritériem a závislostí, upravit počty a vysvětlit důvod. Neměnit ID hotových kroků.

9. Na začátku pracovního cyklu jednou zkontrolovat dostupné předchozí výsledky CI. Žádné pasivní čekání, polling smyčky ani duplicitní ruční dispatch. Preferovat automatické CI po uceleném commitu. Evidovat run ID/URL, testovaný SHA a skutečný stav; cancelled/skipped nejsou PASS. Novější běh může nahradit starší pouze při pokrytí relevantních změn.
10. Selhání testu nejdřív klasifikovat: potvrzená regrese kódu, chybný/zastaralý test, infrastruktura, nevyjasněné. Ověřit očekávané chování podle kontraktu hry, fixture a konfigurace. Opravit prokázanou relevantní regresi před závislou prací. Chybný test opravit pouze s nezávislým zdůvodněním a zachováním pokrytí; neměnit goldens, neoslabovat assertions ani nevypínat testy jen kvůli zelenému CI. Podezřelé či nesouvisející selhání evidovat a pokračovat bezpečnou nezávislou prací; povinný nevyřešený test není akceptován.
11. Akceptace etapy zůstává podmíněna důkazy; čekající CI samo o sobě neblokuje implementaci další nezávislé etapy. G01 a finální H mají výslovné akceptační brány. Pokud bezpečná práce nezbývá, zapsat blocker a ukončit pracovní cyklus bez čekání.
12. Měřit odděleně implementační progres (IMPLEMENTED + VERIFYING + DONE) a akceptovaný progres (DONE). Kroky čistě ověřovací mohou být VERIFYING bez změny kódu. Aktuální ID je nejbližší bezpečně proveditelný krok; čekající ověření zůstávají viditelná.

## Milestones

| Etapa | Priorita | Progres | Výsledek |
|---|---|---|---|
| A | P0 | 9/9 | Reprodukovatelný společný základ |
| B | P0 | 8/11 | Indexed GPU a lifecycle |
| C | P0 | 2/15 | Nativní GPU geometrie a plynulost |
| D | P1 | 0/14 | Zoom, HUD, počasí a aiming |
| E | P1 | 0/12 | Aktivní predikce |
| F | P1 | 0/15 | Diagnostika, výkon a desktop/web |
| G | P2 | 0/19 | Native CPU jako alternativní backend |
| H | P1/P2 | 0/6 | Konsolidace a finální akceptace |

## A. Reprodukovatelný společný základ (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| A01 | DONE | Ověřit identické soubory donoru | 1sp_flic.cpp, 1sp_flic_decode.h, 1sp_gpu_rle.h, 1sp_lreb.cpp, tests/frame_trace.py | Shodné Git blob SHA na 6396392 a 0a84c36; nepřenášet znovu. | GitHub fetch_file: shoda blob SHA obou auditovaných revizí, audit 2026-11-30; runtime netestován. |
| A02 | DONE | Zaznamenat prostředí a výchozí revizi | CLAUDE.md, CMakePresets.json, AGENTS.md | Zapsaná revize, OS, SDK, dostupné GPU/browser a přesné build příkazy. | Baseline a prostředí: viz A02 níže; ověřeno 2026-11-30, pouze dokumentace. |
| A03 | DONE | Inventarizovat všechny donor-only změny | Git diff 6396392 vs cílový HEAD, merge_plan.md | Každý změněný soubor má kategorii převzít / již přítomno / adaptovat / odložit / odmítnout; nevyřešené rozdíly přiřazené ID. | 51/51 cest klasifikováno, shoda compare a Git trees; viz Evidence A03. |
| A04 | DONE | Prověřit portability a dekodéry | 1sp_lev.cpp, 1sp_lreb.cpp, 1sp_gpu_rle.h, FLC testy | Chybějící bezpečnostní opravy integrovány; existující FLC/RLE fixtures projdou. | Donor opravy již přítomny; FLC/RLE PASS na identických zdrojích, viz Evidence A04. |
| A05 | DONE | Sjednotit build registraci | source/CMakeLists.txt, ci.yml | CPU i GPU targety zachovány, žádné ztracené existující testy. | Všechny donor targety a ekvivalentní testy zachovány; CI build/test PASS na nezměněné registraci, viz Evidence A05. |
| A06 | DONE | Sestavit desktop | Existující desktop preset dle CLAUDE.md | Úspěšný configure a build; log a revize. | Configure a link Debug/Release PASS Linux GCC/Clang, Windows MSVC na nezměněném build obsahu; viz Evidence A06. |
| A07 | DONE | Ověřit legacy CPU start | Renderer config, běžná mise | Title a mise skutečně vykresleny; CPU zůstává default. | CPU default + desktop title/level1 capture parity a smoke PASS na nezměněných zdrojích; viz Evidence A07. |
| A08 | DONE | Ověřit strict GPU start | 1sp_renderer_config.h, 1sp_gl.cpp | Title a mise se strict GPU, bez tichého fallbacku. | Lokální renderer_config GCC/Clang PASS; strict indexed title/level1 CI PASS na identických zdrojích; viz Evidence A08. |
| A09 | DONE | Zachytit referenční replay | Existující demo, GPU cadence test | Uložené tick/sync/RNG výsledky a příkaz pro opakování; bez změn goldens. | CI artefakt 15385226340, 4278 ticků CPU/GPU, shodné SHA-256 sync/state; lokální kontrola stop PASS, viz Evidence A09. |

## Evidence A02 — výchozí prostředí (2026-11-30)

- Výchozí HEAD cílové větve před dokumentační změnou: [95c6568d58d3f2da8a3c67a63ce1114a075c198e](https://github.com/mrazmichal/firefight-smooth-mod/commit/95c6568d58d3f2da8a3c67a63ce1114a075c198e); donor a společný předek zůstávají dle záhlaví. HEAD ověřen přes GitHub API.
- Dostupné pracovní prostředí: Debian GNU/Linux 13 (trixie), x86_64, Linux 6.18.57; CMake 3.31.6, Ninja 1.12.1, GCC 14.2.0, Clang 17.0.0, Node v22.16.0, Chromium 144.0.7559.96. Ověřeno příkazy uname, /etc/os-release, command -v a --version. DISPLAY=:0, /dev/dri není dostupné; hardwarové GPU nepotvrzeno, software GL/WebGL ani JSPI runtime neověřeny. Lokální checkout není přítomen; EMSDK a VCPKG_ROOT nejsou nastaveny, emcc a oggenc nejsou na PATH.
- Požadované SDK dle CLAUDE.md a CMakePresets.json: desktop vcpkg v manifest mode s připnutým baseline a VCPKG_ROOT; Windows MSVC x64, Linux GCC/Clang x64, macOS AppleClang arm64 (deployment target 11.0); WASM EMSDK 6.0.11 dle dokumentace CI, aktivace emsdk_env, pro web také oggenc. CMake >= 3.25 a Ninja Multi-Config.
- Přesné příkazy z kořene checkoutu po přípravě závislostí (existující presety, zde nespuštěny):
  - Desktop Linux: `cmake --preset linux-gcc`; `cmake --build --preset linux-gcc-release`; `ctest --preset linux-gcc-release`.
  - Kompletní existující workflow podle platformy: `cmake --workflow --preset linux-gcc`, `cmake --workflow --preset linux-clang`, `cmake --workflow --preset windows-msvc`, `cmake --workflow --preset macos-clang`.
  - Node: `cmake --workflow --preset node-emscripten`. Web: `cmake --workflow --preset web-emscripten`; `python3 -m http.server -d build/web-emscripten/web/Release`; browser výchozí JSPI dle podpory, `?asyncify` pro nucený Asyncify.
  - Existující CI software GL: `cmake --preset linux-gcc -DFF_GPU_GL_TEST=ON`; `cmake --build --preset linux-gcc-release --target gpu_gl_test`; `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --preset linux-gcc-release -R '^gpu_gl$' --no-tests=error --output-on-failure`.
- Jednorázová kontrola předchozího CI přes API: [46432957959](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46432957959) success na c61a3fe0e1079c0bbdfb80cb2dc85cf9bbcf9403; [46431012100](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46431012100) pending na 83ca31bdcf5125463f4cd16a3cfbdfcb7f42ba2f; na 0a84c3697dd2cbd57d7a4a48411c79557ebcec37 [46428894745](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894745) success, [46428894731](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894731) a [46428894752](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752) in_progress. Jde o stav běhů, nikoli akceptaci jednotlivých testů nebo aktuálního HEAD. Žádné nové CI ani build nebyly spuštěny; dokumentační změna je mimo push build filtry. A03 je nezávislý statický audit a může pokračovat bez čekání na CI.

## Evidence A03 — inventář donor-only změn (2026-11-30)

Výchozí HEAD `b2ba0d9bbef0b3d0effd74d2c52dd7aba0e78040`, donor `6396392a4a5d0bf94e277a3ca3b03ee8bca44113`, společný předek `df3491aa78289d7e94566373f70f447635e88ffe`. GitHub compare HEAD...donor (160 donor-only commitů, 151 recipient-only) a tři nezkrácené recursive Git trees: 1442 / 1454 / 1466 položek v pořadí předek/donor/HEAD. Porovnání path + mode + SHA předek→donor dává 51 souborů; přesně stejná množina jako compare API (bez duplicity). Přímé donor→HEAD porovnání dává 77 rozdílných cest celkem, včetně 34 recipient-only cest (ty nepřenášet ani neodstraňovat). Z donor množiny 8 identických a 43 rozdílných. Kategorie jsou rozhodnutí o extrakci, nikoli hotová sémantická či runtime akceptace; dílčí hunks řeší přiřazené existující ID. Odložit znamená až po G01, nikoli schválené DEFERRED checklistu.

| Cesta | Kategorie | ID | Důvod / rozsah |
|---|---|---|---|
| `.github/workflows/ci.yml` | adaptovat | A05, F05 | Zachovat cílovou concurrency politiku a GPU jobs. |
| `.github/workflows/cpu-browser-diagnostics.yml` | adaptovat | F03, F05, F13, F14 | Scénáře připojit ke stávajícímu web CI. |
| `.github/workflows/cpu-renderer-fixtures.yml` | adaptovat | F04, F05, G19 | Jen relevantní fixtures. |
| `.github/workflows/pages.yml` | odmítnout | H01 | CPU-only deployment nepřenášet. |
| `AGENTS.md` | odmítnout | H01 | Cílový pracovní protokol je autoritativní. |
| `docs/README.md` | adaptovat | H03 | Index aktualizovat podle skutečné podpory. |
| `docs/cpu-integration-plan.md` | odmítnout | H01 | Historický donor plán není živý checklist. |
| `source/CMakeLists.txt` | adaptovat | A05, F04, G19 | Zachovat existující targety a registraci testů. |
| `source/engine/1ee/1ee.h` | převzít | E01, E02 | Neinvazivní input API. |
| `source/engine/1ee/1ee_kbrd.cpp` | převzít | E01 | Peek bez spotřeby eventů. |
| `source/engine/1ee/1ee_mous.cpp` | adaptovat | D11, D12, E02 | Peek při zachování GPU transformace. |
| `source/engine/1ee/1ee_virt.cpp` | převzít | E02 | Virtual peek. |
| `source/engine/1sp/1sp.h` | adaptovat | B01, C11, D02, G09, G14 | Autorita, residual a world scope bez druhého backend kontraktu. |
| `source/engine/1sp/1sp_flic.cpp` | již přítomno | A01 / A04 / F04 | Shodný Git blob a mode; nepřenášet. |
| `source/engine/1sp/1sp_flic_decode.h` | již přítomno | A01 / A04 / F04 | Shodný Git blob a mode; nepřenášet. |
| `source/engine/1sp/1sp_gl.cpp` | adaptovat | B10, B11, C06, G13 | GPU lifecycle zachovat; CPU upload jen v G. |
| `source/engine/1sp/1sp_gl.h` | odložit | G13 | Native CPU rozhraní až po G01. |
| `source/engine/1sp/1sp_gpu_geometry.h` | adaptovat | C01–C05 | Porovnat fractional geometry. |
| `source/engine/1sp/1sp_gpu_rle.h` | již přítomno | A01 / A04 / F04 | Shodný Git blob a mode; nepřenášet. |
| `source/engine/1sp/1sp_lev.cpp` | adaptovat | A04, C11, D02, D04 | Bounds gather, kapacita a prezentace bez změn builderů. |
| `source/engine/1sp/1sp_lreb.cpp` | již přítomno | A01 / A04 / F04 | Shodný Git blob a mode; nepřenášet. |
| `source/engine/1sp/1sp_native_cpu.h` | odložit | G07, G08 | Native CPU target/session po G01. |
| `source/engine/1sp/1sp_render.h` | adaptovat | B01–B03, C02–C05, G02–G06, G09 | Společný kontrakt; CPU raster až G. |
| `source/engine/1sp/1sp_scr1.cpp` | adaptovat | B02, C11, G09, G15 | Canonical dispatch a fractional anchor. |
| `source/engine/1sp/1sp_scr2.cpp` | adaptovat | B01, B02, G09–G11 | Raw access, capture a scope. |
| `source/engine/1sp/1sp_vdrv.cpp` | adaptovat | B06, B10, C06, D03, D09, D12, G12–G14 | Lifecycle a projekce; neobnovovat stale CPU pixely na GPU. |
| `source/engine/1sp/1sp_vide.cpp` | adaptovat | A04 | Ověřit palette FLC scratch bounds. |
| `source/engine/1sp/1sp_viewport.h` | adaptovat | C01, D01, D11 | Jednotná projekce. |
| `source/engine/1sp/1sp_visual_phase.h` | adaptovat | C10–C13, E06 | Společná fáze. |
| `source/game/game.cpp` | adaptovat | B06, C09, D03, D08, D12, F02, G14 | Lifecycle, world/HUD a trace. |
| `source/game/gman.cpp` | převzít | B06, F02 | Restart fade trace, ne změna simulace. |
| `source/game/main.cpp` | adaptovat | F10, G17 | Startup flags; CPU-specific opt-in až G. |
| `source/game/my.cpp` | adaptovat | D08–D10, E03, E05, E06 | HUD a detached prediction. |
| `source/game/my.h` | adaptovat | E03, E06 | Prediction API. |
| `source/game/neutral.cpp` | adaptovat | C13, D04–D07 | Pozadí a počasí v GPU world scope. |
| `source/game/neutral.h` | adaptovat | D05, D06 | Weather helper rozhraní. |
| `source/game/smooth.cpp` | adaptovat | B05, C09–C14, E04–E10, F01 | Reset, kamera, forecast a trace. |
| `source/game/smooth.h` | adaptovat | B05, E04–E07 | Forecast a reset rozhraní. |
| `source/game/view.cpp` | adaptovat | B04, D08, D10 | Invalidace a HUD/world marks. |
| `source/game/view.h` | adaptovat | B04 | Invalidace View. |
| `source/game/world.cpp` | adaptovat | B04, B05, D02 | Restart a read-only gather. |
| `source/game/world.h` | adaptovat | D02 | Read-only gather API. |
| `tests/check_simulation_trace.cmake` | adaptovat | F02, E12 | Sjednotit s GPU cadence. |
| `tests/flic_decode_test.cpp` | již přítomno | A01 / A04 / F04 | Shodný Git blob a mode; nepřenášet. |
| `tests/frame_trace.py` | již přítomno | A01 / A04 / F04 | Shodný Git blob a mode; nepřenášet. |
| `tests/frame_trace_test.py` | již přítomno | A01 / A04 / F04 | Shodný Git blob a mode; nepřenášet. |
| `tests/gpu_geometry_test.cpp` | adaptovat | C01–C05, F04 | Doplnit pouze chybějící fixtures. |
| `tests/gpu_rle_test.cpp` | již přítomno | A01 / A04 / F04 | Shodný Git blob a mode; nepřenášet. |
| `tests/render_surface_test.cpp` | adaptovat | F04, G03–G11, G19 | Společné fixtures nejdřív, native CPU až G. |
| `tests/renderer_smoke.py` | adaptovat | F03, F13–F15 | Sloučit scénáře. |
| `tests/renderer_smoke_test.py` | adaptovat | F03 | Sloučit parser fixtures. |

Kontrola: adaptovat 34; odmítnout 3; převzít 4; již přítomno 8; odložit 2; součet 51, nezařazené 0. CI kontrola jednou: běhy 46432957959 (web, c61a3fe) a 46428894745 (fixtures, 0a84c36) success; 46431012100 (CI, 83ca31b) pending; 46428894731 (zoom) a 46428894752 (CI), oba 0a84c36, in_progress. Odkazy a plné SHA v A02; stav nezměněn. Žádný nový build ani runtime test, pouze statický inventář; A04 může bezpečně začít porovnáním dekodérů a bounds.

## Evidence A04 — portability a dekodéry (2026-11-30)

- Audit HEAD `f551febad96e7d4cd203cabbdbc6e6daae5e056f` proti donor `6396392a4a5d0bf94e277a3ca3b03ee8bca44113`: 1sp_flic.cpp, 1sp_flic_decode.h, 1sp_lreb.cpp, 1sp_gpu_rle.h, tests/flic_decode_test.cpp a tests/gpu_rle_test.cpp mají identické blob SHA. Žádné duplicitní portování.
- 1sp_lev.cpp: obě revize mají buffer 65536, kontrolu před zápisem indexu i terminátoru, cílová navíc kontroluje kapacitu před vytvořením ukazatele na buffer a omezuje wide/tall na nezáporné hodnoty do 32767 a read-only gather. 1sp_vide.cpp: shodná kontrola kladných rozměrů a unsigned long long součinu proti cc_size před dekódováním palette FLC. Donor bezpečnostní opravy jsou přítomny; žádná změna produkčního kódu.
- Ověření: [GPU standalone fixtures 46428894745](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894745) na `0a84c3697dd2cbd57d7a4a48411c79557ebcec37`, oba jobs g++ (141883021966) a clang++ (141883022438) success. Workflow příkaz pro gpu_rle a flic_decode: `"$CXX" -std=c++17 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -I source/engine/1sp tests/${fixture}_test.cpp -o /tmp/${fixture}_test` a spuštění binárky (ASAN_OPTIONS=detect_leaks=1, UBSAN_OPTIONS=print_stacktrace=1). Ověřena shoda blobů obou testů, obou headers a workflow mezi testovanou SHA a HEAD; také shoda 1sp_flic.cpp, 1sp_lreb.cpp, 1sp_lev.cpp, 1sp_vide.cpp a source/CMakeLists.txt.
- Dodatečné existující ověření: [GPU parity 46428894763, job 141883021970](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894763/job/141883021970), stejná SHA: krok Synthetic, desktop GL and GLES tests 11/11 PASS včetně gpu_rle a flic_decode (log ověřen). Celý běh FAILURE: native drawable matrix 1080/1440/2160, výjimka std::logic_error "native test window requires positive dimensions and windowed mode". Nevyjasněný problém konfigurace testu vs produkčního kontraktu, nikoli prokázaná regrese dekodéru. Evidovat pro C07/C08, před závislou akceptací vyšetřit tests/check_gpu_native.cmake a startup/window config. Ostatní parity kroky v tomto jobu success. [Browser restart 46428894778](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894778) success na 0a84c36; [CI 46431012100](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46431012100) queued na 83ca31b; [Web 46432957959](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46432957959) success na c61a3fe. Nové buildy ani dispatch nebyly spuštěny. A05 je nezávislý audit registrace a může začít.

## Evidence A05 — build registrace (2026-11-30)

- Audit HEAD `1ca3dd6876db1789f8577966ba78963cc78816e7` proti donor `6396392a4a5d0bf94e277a3ca3b03ee8bca44113`: source/CMakeLists.txt registruje všechny 4 donor knihovny a 8 donor executable targetů, navíc flic_decode_test, renderer_config_test, gpu_optimization_test. Jeden společný firefight_game/cwengine pro CPU/GPU, firefight a browser firefight-asyncify; Node transport stand-in zachován.
- Statická extrakce add_test(NAME ...): 41 unikátních šablon cíle vs 31 donoru. Všechny donor šablony mají protějšek: gpu_demo_level1_parity vzniká z gpu_demo_${name}_parity (ověřeno skutečným CTest logem); simulation_trace_level1/green3 jsou nahrazeny simulation_cadence_level1/green3, oba replays a stejných šest cadences (1,2,3,10,0,-1), kontrola checksum/RNG i state trace, navíc kontinuita ticků a oddělené stdout/stderr. Není důvod registrovat druhý stejný test; detailní sjednocení trace produceru patří F02. Stávající GPU GL/GLES, native, zoom, parity, atlas/batching, renderer a CPU testy zachovány. Donor native CPU-specific fixtures až F04/G.
- ci.yml zachovává Windows, Linux GCC/Clang, Node, browser build a macOS dle eventu, navíc strict GPU GL, desktop smoke a experimentální parity; concurrency správně chrání cílovou větev. Žádné přepisování workflow ani testů.
- [CI 46428894752](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752) na `0a84c3697dd2cbd57d7a4a48411c79557ebcec37`: success, Windows MSVC, Linux GCC/Clang, Node Debug+Release a web build success. [Linux GCC job 141883070858](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752/job/141883070858) log: cmake --workflow --preset linux-gcc, 79/79 PASS v Debug i Release včetně obou simulation_cadence; strict GPU GL 1/1, desktop smoke 1/1, GPU title/level1 parity 2/2 PASS. Ověřeno přes nezkrácené Git trees: mezi testovanou SHA a HEAD se liší pouze ci.yml, pages.yml a šest Markdown souborů (žádné zdroje, testy, presety ani build registrace); výsledky platí pro nezměněný build/test obsah, nikoli novou workflow konfiguraci jako celek.
- Jednorázová CI kontrola: zoom 46428894731 nyní success na 0a84c36; 46431012100 queued na 83ca31b; ostatní stav viz A04. Native drawable matrix 46428894763 zůstává nevyřešena pro C07/C08, nikoli ztracená registrace. Nové buildy ani dispatch nespouštěny. A06 může navázat ověřením existujícího desktop build logu a identity revize.

## Evidence A06 — desktop configure/build (2026-11-30)

- HEAD před dokumentačním commitem `5c2434ee388111a2802f37447e97bcaf87125bb4`. Testovaná revize `0a84c3697dd2cbd57d7a4a48411c79557ebcec37`, [CI 46428894752](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752). Porovnání dvou nezkrácených recursive Git trees (path/mode/SHA): rozdíly pouze ci.yml, pages.yml a šest Markdown souborů; zdroje, data, build presety, závislosti, setup a testy shodné. Výsledky proto použitelné pro nezměněný desktop build, nikoli novou workflow konfiguraci jako celek.
- [Linux GCC job 141883070858](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752/job/141883070858): `cmake --workflow --preset linux-gcc`; configure/generate PASS, Debug i Release link firefight PASS, 79/79 CTest v každé konfiguraci.
- [Linux Clang job 141883070923](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752/job/141883070923): `cmake --workflow --preset linux-clang`; configure/generate PASS, Debug i Release link firefight PASS, 79/79 CTest v každé konfiguraci.
- [Windows MSVC job 141883071110](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752/job/141883071110): `cmake --workflow --preset windows-msvc`; configure/generate PASS, Debug i Release link firefight.exe PASS, 79/79 CTest v každé konfiguraci.
- Ověřeny skutečné job logs (configure, generate, build preset, link executable, následné testy). Nový lokální build ani dispatch nespouštěn; macOS v tomto branch-push běhu nebyl testován. A06 požaduje dostupný desktop preset, splněno.
- Jednorázová CI kontrola: 46431012100 na 83ca31b nyní in_progress; ostatní dostupné běhy beze změny proti A05, včetně nevyřešené native drawable matrix 46428894763 (C07/C08). A07 může navázat kontrolou skutečného vykreslení legacy CPU title/mission, které samotný build neprokazuje.

## Evidence A07 — legacy CPU start (2026-11-30)

- HEAD `01493f87554f317b34ae2493c0dbb0f891fedf49`; Registry::get_string("Mods","renderer","cpu") v 1sp_vdrv.cpp a RendererConfig::resolve v 1sp_renderer_config.h zachovávají CPU jako výchozí režim, auto i headless bez explicitního GPU požadavku. renderer_config_test explicitně ověřuje default, auto, headless a CLI precedence.
- [Linux GCC CI job 141883070858, run 46428894752](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752/job/141883070858), testovaná SHA `0a84c3697dd2cbd57d7a4a48411c79557ebcec37`: renderer_config a golden_title PASS v Debug i Release. renderer_desktop_smoke PASS (9.59 s), skutečný windowed level1 replay s čerstvým pref, gl=1, bez GPU renderer override, OpenGL prezentace bez SDL fallbacku, demo v sync do konce.
- Stejný job: gpu_title_parity PASS (2.46 s) a gpu_demo_level1_parity PASS (80.45 s). Kontrola zdrojů tests/check_gpu_title.cmake a tests/check_gpu_demo.cmake: CPU reference používá reálné okno, gl=1, gpu_indexed=0, scale=1, smooth=0, widescreen=0; title vyžaduje 10 IDX/BMP párů (640x400), level1 s mission_render_every=1 vyžaduje nejméně dva shodné páry IDX/BMP, souvislý sync/state trace a replay do konce. Oba testy ověřují skutečné zachycené vykreslení a shodu hashů CPU/GPU; golden_title navíc porovnává existující referenční title goldens. Příkaz CI: `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --preset linux-gcc-release -R '^gpu_(title|demo_level1)_parity$' --no-tests=error --output-on-failure`; desktop smoke obdobně -R '^renderer_desktop_smoke$'. CPU rasterizace s GL prezentací není strict GPU rasterizace.
- Porovnání nezkrácených Git trees testované SHA a HEAD: rozdíly pouze ci.yml, pages.yml a šest Markdown souborů; všechny zdroje, data, presety, testy a goldens identické. Žádné nové spuštění ani ruční vizuální kontrola screenshotů; akceptace vychází z existujících automatických capture a replay testů. Interaktivní gameplay matice zůstává F15/H05.
- Jednorázová CI kontrola: 46431012100 na 83ca31b in_progress, ostatní dostupné stavy shodné s A06. Native drawable matrix 46428894763 zůstává nevyřešena pro C07/C08; neblokuje A08 strict indexed start.

## Evidence A08 — strict indexed GPU start (2026-11-30)

- HEAD `d99bc79c4f8c3e3891838a267794ef9cf788a747`. RendererConfig::resolve rozlišuje CPU, strict indexed parity a native; 1sp_vdrv.cpp odmítá invalid konfiguraci, strict GL init failure, chybějící GL drawable/hires GL, chybějící GPU scene při prezentaci/capture. Strict režim se nevrací tiše k CPU. Existující kód již splňuje rozsah A08.
- Nově lokálně spuštěn existující renderer_config_test.cpp s 1sp_renderer_config.h; oba soubory přesně ověřeny git hash-object (43027330398a47ad4185b280104671ea23dcb980, f9913fab692e84d380ce142fd9924dd053524802). GCC 14.2 a Clang 17, oba PASS (exit 0), příkaz pro každý CXX: `"$CXX" -std=c++17 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -I. renderer_config_test.cpp -o renderer_config_test; ./renderer_config_test`. Dočasné kopie mimo repo, žádná změna fixture.
- [CI 46428894752 / Linux GCC job 141883070858](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752/job/141883070858), SHA `0a84c3697dd2cbd57d7a4a48411c79557ebcec37`: gpu_gl PASS (3.31 s), gpu_title_parity PASS (2.46 s), gpu_demo_level1_parity PASS (80.45 s). Příkaz `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --preset linux-gcc-release -R '^gpu_(title|demo_level1)_parity$' --no-tests=error --output-on-failure`. Testy vyžadují marker strict indexed GPU scene active, GL prezentaci bez SDL fallbacku, shodné IDX/BMP captures a transfer counters legacy=0, seed=0, uploaded=0; replay navíc souvislé sync/state trace a úspěšný konec. Testovaný GPU režim gpu_indexed=1, gl=1, fullscreen=0, scale=1, smooth=0, widescreen=0; software Mesa GL, nikoli fyzické GPU.
- Nezkrácené Git trees potvrzují mezi testovanou SHA a HEAD pouze změny ci.yml, pages.yml a šesti Markdown souborů; zdroje, data, presety a testy identické. Nové grafické replaye nebyly spuštěny (lokální checkout a SDK chybí); použity existující výsledky dle AGENTS.md. A08 akceptuje strict indexed start, ne native drawable matrix C07/C08.
- Jednorázová CI kontrola: 46431012100 na 83ca31b in_progress, ostatní dostupné stavy shodné s A07. A09 může pokračovat auditováním uloženého referenčního replaye; native drawable failure zůstává otevřeno.

## Evidence A09 — referenční replay (2026-11-30)

- HEAD `a7402eb1a246c731f99aa6bcb9def2dcedb0a6ae`; testovaná SHA `0a84c3697dd2cbd57d7a4a48411c79557ebcec37`. Nezkrácené Git trees potvrzují rozdíly pouze ci.yml, pages.yml a šest Markdown souborů; zdroje, data, presety, testy a goldens identické.
- [CI 46428894752 / Linux GCC job 141883070858](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752/job/141883070858): gpu_demo_level1_parity PASS (80.45 s); simulation_cadence_level1 a simulation_cadence_green3 PASS v Debug i Release, cadence 1,2,3,10,0,-1. Existující cadence test porovnává kompletní FF_SYNC a STATETRACE v každé cadence, ověřuje souvislé ticky a sync do konce.
- Nově stažený [artefakt gpu-game-parity 15385226340](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752/artifacts/15385226340) (platnost do 2027-02-28), ZIP SHA-256 `8fa0b84212c52da4cad36480809316f866c3fe000da7da255dd543b8f3a773df` odpovídá GitHub API. Lokálně Python zipfile/hashlib/re: všechny čtyři soubory source/gpu_demo_level1_parity/{cpu,gpu}/{sync-trace,state-trace}.txt validní formát, přesně 4278 souvislých ticků (1..4278) každý. CPU/GPU sync SHA-256 shodné `dc9607b29c19d6d264efec7a77598b8d0f605a332422d17d9eb2f41b5634d89d`; state SHA-256 shodné `6610e0c2f5def0ef19099d48b3fec431a4c0edfe4e3354a144e0669195ccd959`. První sync: FF_SYNC tick=1 rng=15 checksum=9478; poslední: FF_SYNC tick=4278 rng=740 checksum=9315. První state: STATETRACE 1 931149597 1555; poslední: STATETRACE 4278 3434044086 1509. Referenční výsledky a kontrolní součty uloženy zde; celé stopy v CI artefaktu, nikoli nové goldens.
- Reprodukce po přípravě desktop SDK: `cmake --preset linux-gcc -DFF_GPU_GL_TEST=ON -DFF_GPU_GAMEPLAY_TEST=ON`; `cmake --build --preset linux-gcc-release`; `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --preset linux-gcc-release -R '^gpu_demo_level1_parity$' --no-tests=error --output-on-failure`; `ctest --preset linux-gcc-release -R '^simulation_cadence_(level1|green3)$' --no-tests=error --output-on-failure`. Reference level1: gl=1, gpu_indexed=0/1, smooth=0, scale=1, widescreen=0, fullscreen=0, replay_visual_clock=1, mission_render_every=1, replay_sync_trace=1, simulation_state_trace=1. Nový herní replay nebyl spuštěn; nová kontrola je nezávislá validace skutečných uložených stop.
- Jednorázová CI kontrola: 46431012100 na 83ca31b in_progress, ostatní dostupné stavy shodné s A08. Native drawable matrix C07/C08 zůstává otevřena. Etapa A akceptována v rozsahu svých kritérií; B01 je nezávislý statický audit vlastnictví ploch.

## B. Indexed GPU a lifecycle (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| B01 | DONE | Auditovat vlastnictví ploch | 1sp_render.h, 1sp_scr1.cpp, 1sp_scr2.cpp | Seznam raw přístupů rozdělen na visual a collision/work; žádný nezdůvodněný visual raw access. | Statický inventář Screen/renderer a relevantních volajících, raw legacy API guard pro B02; viz Evidence B01. |
| B02 | DONE | Opravit zjištěné přístupy | Screen, GPU backend | Vizuální operace jdou přes canonical backend; pracovní plochy stále CPU. | Adaptován donor legacyRead/Write guard pro bound logical/physical GPU roots; rozšířen render_surface fixture; GCC/Clang sanitizer fixtures a indexed CI PASS, viz Evidence B02/B03. |
| B03 | DONE | Ověřit pořadí indexed operací | GPU parity, RLE, LUT, shadow/copy, glyph, FLC fixtures | Existující relevantní parity testy projdou bez změny goldens. | GL/GLES fixtures 11/11, indexed parity 13/13 + net3 + optimization PASS na f968dcb; viz Evidence B03. |
| B04 | DONE | Invalidovat View před restartem | world.cpp, view.cpp/.h; donor 3557928/56b0f7e | Žádná borrowed reference na zaniklý objekt po restartu. | Donor invalidace již přítomna; statická kontrola aktivních seznamů a 4/4 browser restart jobs PASS na identickém kódu; viz Evidence B04. |
| B05 | DONE | Resetovat Smooth a rebind kamery | smooth.cpp/.h, world.cpp; donor 5e78b45/a62716b | První frame nové mise nepoužije starý snapshot ani kameru. | Statický audit resetu obou snapshotů, live camera a rebindu + 4/4 browser restart scénářů PASS na shodném kódu; viz Evidence B05. |
| B06 | DONE | Potvrdit skutečný první frame | game.cpp, 1sp_vdrv.cpp | Restart trace rozlišuje začátek, obnovu a skutečnou prezentaci; GPU neobnovuje stale CPU pixely. | 46452718590 na beb8d31: 12/12 browser runtime PASS (8 CPU, 4 GPU); správný backend, trace a neuniformní obraz; viz Evidence B11. |
| B07 | DONE | Ověřit smrt a restart CPU | Běžná single-player mise | Nejméně 3 cykly smrti/restartu bez černé obrazovky; log. | 46452718590 na beb8d31: 12/12 browser runtime PASS (8 CPU, 4 GPU); správný backend, trace a neuniformní obraz; viz Evidence B11. |
| B08 | DONE | Ověřit smrt a restart GPU | Strict GPU běžná mise | Nejméně 3 cykly bez černé obrazovky a fallbacku; log. | 4/4 strict GPU restart PASS po B06 na feac977 (46451270840); B07 změnil pouze smoke/workflow, další běh pending; viz Evidence B08/B09. |
| B09 | IMPLEMENTED | Ověřit pause/menu a přechody | game.cpp, GPU lifecycle | Návrat z pause/menu a přechod mise zachovají správný obraz. | Opt-in lifecycle_trace loguje mission-begin/end a změny skutečně odeslaných gameplay/paused/menu snímků; runtime pending; viz Evidence B09. |
| B10 | VERIFYING | Ověřit resize a generation invalidation | 1sp_gl.cpp, 1sp_vdrv.cpp, cache | Po resize se vytvoří správná generace, žádná stale reference; test. | Rozšířen existující native_resize_commands GL/GLES fixture o explicitní generation a aktivní resize/same-size guard; historická fixture PASS, nový CI pending; viz Evidence B10. |
| B11 | VERIFYING | Ověřit obnovu kontextu | Existující GPU browser restart/context diagnostika | Ztracený kontext obnoven plným redraw; ne starými CPU pixely; pokud prostředí nedovolí, BLOCKED. | Obnova native GPU na hranici plného gameplay redraw, sticky loss/restored handshake, bez CPU framebuffer transferů; dva browser context scénáře pending, ostatní UI fail closed; viz Evidence B11. |

## Evidence B01 — vlastnictví ploch (2026-11-30)

Audit statický, HEAD `6af34a410506ff0088429482200b9009b9fd1e2b`. Rozsah: Screen/SurfaceStorage/ScopedRenderTarget, GPU backend, video driver a relevantní herní volající; žádné nové runtime testy.

| Místo | Kategorie | Zdůvodnění / další akce |
|---|---|---|
| 1sp_render.h:58–117, 363–381 | authority | CPU borrows jen CPU/both, validace generace; dispatch podle aliasu root, odmítnutí unbound GPU target/source. |
| 1sp_render.h:195–275, 1sp_render.cpp:33–41 | CPU legacy/work | CpuBackend a legacy sprite executor zapisují pouze CPU-authoritative storage. |
| 1sp_scr1.cpp:123–192 | visual / collision | Sprity a typed shadow přes command; UPcoll čte CPU. Legacy UPshcopy bez typed source zůstává raw CPU walker; pro bound GPU by vyvolal výjimku. B02: explicitně odmítnout nepodporované raw visual operace před borrow, zachovat CPU shadow a kolize. |
| 1sp_scr1.cpp:247–345 | visual / collision | plot/plotnc mají GPU command branch, CPU raw pouze mimo binding; plot_sampled GPU sampledEffect. check/checknc jsou CPU-only pixel queries, nikoli GPU readback; B02 ověřit explicitní kontrakt a guard. |
| 1sp_scr1.cpp:348–472 | visual | rectangle, LUT, copy a clear přes canonical commands; žádný raw přístup k vizuálnímu root. |
| 1sp_scr2.cpp:75–125; game/gobj.cpp:1139–1140, 1318–1441 | collision/work | Cmanager world je samostatný Spr::collis buffer; sprite scan a pixel check jsou autoritativní CPU; show_cworld kopíruje přes command. Neměnit pořadí scan/sort. |
| 1sp_scr2.cpp:166–235 | visual | GPU glyph coverage je malý dočasný CPU asset, nikoli framebuffer; legacy font zapisuje CPU pouze mimo binding. |
| 1sp_scr2.cpp:309–330 | explicit capture | ScopedRenderTarget::capture a BMP staging, žádné implicitní čtení GPU root. |
| 1sp_gpu_backend.h:461–495, 601, 661 | transition / asset | Seed/endReadback pouze explicit synchronized role; external copy čte CPU source a uploaduje požadovaný region; same-root copy zůstává GPU. |
| 1sp_render.cpp:45–93 | diagnostic | tryGpuSprite pouze CPU role a mimo aktivní binding, explicitní opt-in transakce; ne persistent strict render. |
| 1sp_vdrv.cpp:425–451, 580–610, 635–710, 794–835, 894–900 | presentation | Strict visual root bez screen_buf, side strips/clear přes command, GPU present/capture; CPU screen_buf upload a SDL conversion jen legacy větev. |
| game/world.cpp:554–555, 891–892, 1309–1311 | independent visual asset | Statistics backscreen je CPU scratch, kopírován do visual přes cacheable command, nikoli alias GPU root. |
| game/alienwea.cpp:271,339; game/myweap.cpp:755 | sampled visual | Existující plot_sampled místo raw check/plot; GPU sampledEffect. |
| 1sp_vide.cpp:165; 1sp_flic.cpp:117–180 | decode scratch | Palette FLC dekóduje do nezávislého scratch bufferu; ne do GPU root. |

- Ověření volajících: po dávkách prohledány herní .cpp na cpu_read/cpu_write, cpuRead/cpuWrite, shadow_copy, shcopy, plot_sampled, check/checknc; zjištěné herní pixel checks jsou Cmanager collision. V hlavních drawing souborech view/world/my/gobj/game/alien/neutral/menu/build/data/item/myweap ověřeny shadow shape calls přes LUT (Spr::with_tool), ne raw shadow pointer. Explicitní legacy Spr::with_copy API zůstává; v prověřených herních volajících nenalezen. Neprohlašovat úplný audit všech engine modulů mimo 1sp ani všech headers; B02 ověří zbývající call sites při cílené úpravě.
- B01 inventář dokončen pro vyjmenované Screen/renderer soubory; žádný nezdůvodněný raw zápis do aktivního GPU root není v auditované cestě povolen. Latentní legacy API vyžaduje fail-fast kontrakt, nikoli implicitní readback. Produkční kód nezměněn; B02 řeší guard/zbývající raw API, B03 runtime parity.
- CI kontrola jednou: 46431012100 na 83ca31b in_progress; 46428894745 fixtures, 46428894752 CI, 46428894731 zoom, 46428894778 browser restart success na 0a84c36; 46428894763 native drawable matrix failure zůstává C07/C08. Žádné nové buildy/dispatch.

## Evidence B02 — legacy raw access guard (2026-11-30)

- Výchozí HEAD `4d03e38e2483a98f99d6858ecda7ede1a0de4934`. Adaptace donor `6396392` legacyRead/legacyWrite z native CPU na stávající GPU ScopedRenderTarget. Screen::cpu_read/write používají jediný guard: odmítá alias aktivního logical root i physical root před CPU borrow, i při Authority::both po explicitním handoff. Nezávislé CPU plochy stále používají SurfaceView::cpuRead/Write a jejich validaci generace. Žádné implicitní readback, změna rasterizace, kolizního pořadí ani defaultu. Legacy pointer shadow a pixel check jsou chráněny přes společný vstup; typed shadow a sampledEffect zůstávají canonical.
- Rozšířen existující tests/render_surface_test.cpp: bound synchronized root/subview odmítnut před i po readback, independent CPU write/read zachován, autorita both nezměněna při odmítnutí, po unbind CPU borrow funguje; physical root a jeho subview rovněž odmítnuty během binding. Test nepoužívá skutečný GL.
- Statická kontrola přesných anchorů a minimálního diff; nový build/test zatím nespuštěn (bez lokálního checkoutu/SDK). Automatická push CI pokryje fixture a integraci; žádný duplicitní dispatch. Stav IMPLEMENTED, nikoli DONE, do doložení výsledků. B03 může prověřit existující parity scénáře a nové výsledky bez změny goldens; neakceptovat regresi B02.
- CI jednorázově před změnou: 46431012100 in_progress; native drawable failure 46428894763 zůstává C07/C08.

## Evidence B03 — indexed parity a reconciliation B02 (2026-11-30)

- Testovaná revize i výchozí HEAD `f968dcb45e891f076074e45ce4a2f61c9c6bc231`. [Standalone fixtures 46438293367](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438293367) success: jobs 141916121425 (clang++) a 141916122184 (g++), skutečné sanitizer fixture příkazy a render_surface/gpu_rle/flic_decode skupiny dokončeny. Nové guard regresní testy B02 tak prošly na obou kompilátorech.
- [GPU parity 46438293646 / job 141916121150](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438293646/job/141916121150): Release link PASS; software GL/GLES a související fixtures 11/11 PASS (render_surface, gpu_rle, flic_decode, gpu_gl, gpu_gl_es aj.); strict net3 1/1 PASS, native baseline/smooth 3/3 PASS, strict title a rozšířené mission/sparse parity 13/13 PASS, atlas/batching 1/1 PASS. Příkaz syntetické skupiny: `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --preset linux-gcc-release -R '^(gpu_gl|gpu_gl_es|gpu_geometry|gpu_cache|gpu_rle|flic_decode|gpu_optimization|renderer_config|gpu_native_configuration|render_surface|renderer_desktop_smoke)$' --no-tests=error --output-on-failure`. Kontrola tests/gpu_gl_test.cpp potvrzuje reálné dependent LUT, glyph mask/index zero, sampledEffect, shadow/copy fixtures; replay testy vyžadují pixel parity a nulové legacy uploads. Žádné změny goldens.
- [CI 46438293764](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438293764): Linux GCC job 141927791860 79/79 Debug i Release, GPU GL, desktop smoke, title/level1 parity PASS; Linux Clang a Node jobs success. Windows MSVC job 141927791679 Debug/Release build PASS, render_surface/gpu_rle/flic_decode Debug PASS, ale 78/79 Debug testů: wide_level3 Timeout. Stejný test Timeout již před B02 na 83ca31b (run 46431012100, job 141904262842), nejde o nově prokázanou regresi B02. Příčina timeoutu neověřena; Windows Release testy nejsou akceptovány, otevřeno pro H04/F15. Node na starší 83ca31b failed, aktuální Node success.
- Native drawable resolution matrix 0/3 (1080/1440/2160) opakuje předchozí chybu `native test window requires positive dimensions and windowed mode` z 0a84c36; C07/C08 zůstává nevyřešeno. Nelze považovat celý GPU parity workflow za PASS. Indexed parity a B02 guard akceptace tím nejsou dotčeny. [Browser restart 46438294031](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438294031) success, jednotlivé lifecycle acceptance až B07–B11.
- B02 DONE na základě nových guard fixtures a skutečné integrace/replay; B03 DONE pro indexed operace. Nové lokální testy ani dispatch v tomto cyklu neprovedeny, použity dokončené automatické push testy přesné revize. B04 je nezávislý statický audit View invalidace a může začít.

## Evidence B04 — View invalidation před restartem (2026-11-30)

- Audit HEAD `9ec9590070f4caecbfae189c5dbb4c4707fcf36d` proti pinned donor `6396392a4a5d0bf94e277a3ca3b03ee8bca44113`: view.cpp a view.h se v relevantní implementaci liší pouze komentářem run_hud. View::flush (view.cpp:106–118) nastaví všechny head indexy všech planes/priorit na NIL a first_free=0; run, run_hud a for_each procházejí pouze seznamy z begin. Stará pole Cell mohou fyzicky obsahovat neaktivní pointer hodnoty, nejsou však dosažitelná z aktivního seznamu; View::add přepisuje ptr i next před registrací. Žádné nové nulování všech slotů není potřeba.
- Update::realase (world.cpp:279–348) v obou revizích volá View::flush před Smooth::restart_visual, Display::clear_vga, ShipFucker::quit, Kill::run, Listmanager::quit a gm->clean_up. Po destrukci obnoví level/parameters, init Listmanager/NoNet, nastaví current displayed a znovu registruje objekty; žádný pozdní View::flush nemaže nové registrace. Demo větev vyhazuje TerminateMission před in-place restartem. Relevantní donor ochrana již přítomna, bez změny produkčního kódu. B05 samostatně ověří obsah Smooth resetu a camera rebind.
- [Browser restart diagnostics 46438294031](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438294031) na `f968dcb45e891f076074e45ce4a2f61c9c6bc231`: build 141916123079 success; Exercise in-place restart success ve všech 4 jobs: asyncify death 141917399476, asyncify restart 141917399512, JSPI restart 141917399576, JSPI death 141917399592. Ověřeny job logy s příkazem `python tests/renderer_smoke.py browser --url http://127.0.0.1:8000 --automatic-"$SCENARIO" --restart-output diagnostics "${args[@]}"`. Nezkrácené Git trees testované revize a HEAD se liší pouze implementation_plan.md. Runtime důkaz doplňuje statickou kontrolu dosažitelnosti; není to samostatný sanitizer důkaz absence UAF ani akceptace všech B07–B11 scénářů.
- Jednorázová CI kontrola: stejné dokončené běhy jako B03, žádná nová relevantní regrese. Native drawable C07/C08 a Windows wide_level3 timeout F15/H04 zůstávají otevřené. Nové lokální testy/dispatch nebyly spuštěny; dokumentační změna nemění kód. B04 DONE v rozsahu invalidace View, B05 následuje.

## Evidence B05 — Smooth reset a camera rebind (2026-11-30)

- Audit HEAD `7e7df888b80ebfa610dda7a9abc18ec45809898f` proti pinned donor `6396392a4a5d0bf94e277a3ca3b03ee8bca44113`: smooth.cpp:96–103,228–240 invaliduje obě Step.frame=-1, camera_set/ship_set, všechny table pointers, live_camera_frame, visual pointers, filling, ship_v, blend, alpha, tick_time a frame_active. Donor má navíc reset forecast_sample/forecast_heading, které zde dosud neexistují (E07); nepřenášet mimo B05.
- world.cpp:294–315 resetuje před destrukcí, po NoNet::init_resources obnovuje displayed_now na NoNet::get_this_id() stejně jako game.cpp:375–378. my.cpp:1153–1159 aktualizuje live kameru nové lodi; Smooth::tick_done (261–294) načte nový world camera a použije live hodnoty jen pro odpovídající tick a souhlas s world camera. Smooth::begin_frame (326–417) odmítne neplatný snapshot, blend vyžaduje předchozí tick; aktuální kamera a ship_v jsou vypočteny z nového snapshotu a NoNet. Před prvním tickem zůstává frame_active=0, bez interpolace; žádný starý snapshot není dosažitelný. Relevantní donor ochrany již přítomny.
- Jednorázová CI kontrola: [browser restart 46438294031](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438294031) na `f968dcb45e891f076074e45ce4a2f61c9c6bc231`: Exercise in-place restart PASS 4/4 (asyncify death 141917399476, asyncify restart 141917399512, JSPI restart 141917399576, JSPI death 141917399592); build success. GitHub compare testované revize s HEAD: pouze implementation_plan.md změněn. Runtime evidence doplňuje statickou kontrolu, neobsahuje samostatnou numerickou aserci polohy kamery. Ostatní poslední CI výsledky beze změny proti B04; native drawable C07/C08 a Windows wide_level3 F15/H04 zůstávají otevřené, bez nové relevantní regrese.
- B05 DONE: existující implementace + restart smoke na shodném kódu. Nový build/test ani dispatch nebyl spuštěn; pouze dokumentační změna. B06 následuje samostatně.

## Evidence B06 — skutečná prezentace po restartu (2026-11-30)

- Výchozí HEAD `3e1b836ff2d9cba304500c13e702a308cbe61ed8`, pinned donor 6396392. world.cpp loguje reason/begin/restored a armuje trace až po obnově. game.cpp podmiňuje gameplay-present skutečnou změnou submission serial a gameplay draw bez fade/menu/pause. GPU present v 1sp_vdrv.cpp inkrementuje serial až po validním viewportu, draw, swap/browser pacing a kontrole ztráty kontextu; strict GPU odmítá CPU upload. Donor restore_legacy_frame je native CPU-only a nesmí se přenést do GPU.
- Zjištěná mezera: CPU GL/SDL serial nikdy neinkrementovaly, tedy CPU restart nemohl vydat gameplay-present. V tomto B06 commitu sjednocen název a čítač presentation_submission_serial; CPU GL ověřuje skutečné zavolání draw přes existující present_draws a kladný viewport, SDL úspěšné copy/clear/target operace a kladný viewport po SDL_RenderPresent. Pořadí vykreslovacích volání a GPU ownership/input zoom zůstávají nezměněny. Serial měří submission, nikoli fyzický scan-out.
- Předchozí [browser restart 46438294031](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438294031) na f968dcb45e891f076074e45ce4a2f61c9c6bc231: 4/4 PASS, parser vyžaduje správný reason a posloupnost begin/restored/gameplay-present, native GPU aktivní, žádný fallback a neuniformní canvas. Compare s výchozím HEAD: jen implementation_plan.md. Tento důkaz platí pro předchozí GPU kód, nikoli nové CPU větve. Ostatní CI výsledky beze změny proti B05.
- Statická kontrola změněných větví provedena; lokální build/runtime zde neprovedeny. B06 IMPLEMENTED, čeká automatické push CI a CPU restart smoke v B07 (CPU scénáře stávající smoke zatím nepodporuje). B07 lze bezpečně připravit bez čekání, protože implementační závislost již existuje; žádný ruční duplicitní dispatch. Akceptovaný progres zůstává 14/101.

## Evidence B07 — CPU restart smoke (2026-11-30)

- Výchozí HEAD `feac97714326a4a1bbd6906bdbd2f9a43b14a5a9`. Jednorázová CI kontrola B06: browser restart [46451270840](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46451270840), parity 46451270745, fixtures 46451270806 a CI 46451270846 in_progress; žádný nový PASS ani potvrzená regrese.
- Existující restart_completed zachován beze změny. Browser smoke přijímá explicitní renderer/gl, ověřuje skutečnou aktivaci požadovaného backendu, správnou posloupnost a reason, neuniformní screenshot a absenci page/request errors. Existující GPU scénáře a jejich aserce zachovány. Workflow rozšířen o CPU GL/SDL × JSPI/Asyncify × death/restart (8 samostatných cyklů v čistých browser instancích; nikoli opakované restarty v jedné instanci). Žádná změna produkčního kódu ani goldens.
- Ověření runtime předáno existujícímu automatickému push workflow; bez lokálního game buildu/SDK nelze zde doložit runtime. B07 VERIFYING, B06 stále IMPLEMENTED; aktuální ID zůstává B07 do vyhodnocení podle požadavku uživatele. Nepřecházet na B08 v tomto cyklu.

## Evidence B08 — strict GPU restart (2026-11-30)

- Audit HEAD `d551a197be180d819650feebef6053dad3f4855d`: existující tests/renderer_smoke.py a .github/workflows/gpu-browser-restart.yml pokrývají 4 samostatné GPU cykly (JSPI/Asyncify × death/restart) s explicit renderer=gpu, gl=1, smooth=2, fresh browser, správným reason a pořadím trace, ověřením native GPU, zákazem SDL fallbacku, neuniformním canvas a bez page/request errors. B07 změna zachovala GPU scénáře a přidala explicitní kontrolu GL; není potřeba nový harness ani dispatch. Jde o nezávislé cykly, nikoli tři restarty v jedné instanci, a screenshot po trace není důkaz všech mezilehlých snímků.
- Historický runtime [46438294031](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438294031) na f968dcb45e891f076074e45ce4a2f61c9c6bc231: build a Exercise in-place restart 4/4 PASS (141917399476, 141917399512, 141917399576, 141917399592). Compare proti HEAD obsahuje B06 změnu submission serial a B07 změnu smoke/workflow; nelze připsat předchozí PASS aktuálnímu kódu bez nového běhu.
- Jednorázová CI kontrola: [46451270840](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46451270840) na feac97714326a4a1bbd6906bdbd2f9a43b14a5a9: web Release build job 141962149050 PASS, 4 GPU restart jobs in_progress. [46451270806](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46451270806) na stejné revizi success, GCC/Clang fixtures a restart-trace-analysis job 141962149117 (python3 -m unittest discover -s tests -p 'renderer_smoke_test.py') PASS. [46451508323](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46451508323) na d551a197be180d819650feebef6053dad3f4855d: build in_progress, následných 12 CPU/GPU scénářů zatím bez výsledku. Parity/CI pending nebo in_progress; žádná nová potvrzená relevantní regrese.
- B06/B07/B08 VERIFYING, žádný nový runtime PASS. B08 je čistě ověřovací krok, existující automatické běhy jsou dostatečně cílené; žádné nové testy ani produkční změny v tomto cyklu. B09 audit pause/menu a přechodu mise může proběhnout nezávisle, neboť implementace restartu již existuje a čekající CI není jeho implementační závislost. Akceptace B06–B08 nadále otevřená.

## Evidence B09 — pause/menu a přechody (2026-11-30)

- Audit HEAD `24a0c2e93d13768a3384fe95b408e214f3c77c4e` proti donor 6396392: game.cpp:917–979 vždy volá world->display (nebo gated expanded world), Fade::draw a Menu::display, v pause pouze zastavuje update, nikoli render. get_screen v 1sp_vdrv.cpp:577–611 resetuje zoom/aim a zachovává GPU authority; loop_quit 430–479 čistí misi a Display::clear_vga, loop_init obnovuje Smooth a obraz. Donor restore_legacy_frame je native CPU-only, nepřenášet na GPU. Není prokázána produkční regrese v těchto cestách.
- Doplněn opt-in lifecycle_trace=1 v game.cpp, reuse B06 presentation submission serial. Mission-begin/end logují plnou misi; gameplay/paused/menu-present pouze při změně draw state a skutečné submission, bez fade a NODISPINFO; stav se resetuje na loop_init. Bez změny sim/input/fade/renderer defaults; diagnostika neprokazuje obsah pixelů. Staticky ověřena vazba na stávající draw decision. Runtime dosud neproveden; B09 IMPLEMENTED.
- Ověření B09: běžná strict GPU mise s renderer=gpu gl=1 smooth=2 lifecycle_trace=1, po fade-in stisk Pause, Pause, Esc, Esc (kbdsta.cpp:293,308; menu zavřít standardní akcí), ukončit misi a spustit jinou. Vyžadovat gameplay-present, paused-present, gameplay-present, menu-present, gameplay-present, mission-end, nový mission-begin/gameplay-present; zkontrolovat neuniformní správný obraz po každém návratu a nové misi, žádný fallback. Log/screenshot zatím chybí. Stejnou kontrolu opakovat na CPU dle dostupnosti. Automatické CI build není náhrada interaktivního scénáře.
- Jednorázová CI kontrola: [46451270840](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46451270840) na feac97714326a4a1bbd6906bdbd2f9a43b14a5a9: build a 4/4 GPU restart jobs success (141962887992, 141962888127, 141962888176, 141962888372). B08 DONE; od feac977 do výchozího HEAD pouze smoke/workflow/checklist, žádná změna produkčního kódu. [46451508462](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46451508462) standalone fixtures success na d551a197. [46451508323](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46451508323) build 141962992059 success, 12 CPU/GPU jobs in_progress. B06/B07 VERIFYING, CPU runtime zatím nedoložen. Žádné nové potvrzené relevantní selhání.
- B10 je nezávislý audit resize/generation; může začít bez čekání na B09 interaktivní evidence. Nový build ani ruční dispatch zde neproveden.

## Evidence B07 — oprava diagnostické aserce (2026-11-30)

- Výchozí HEAD `60a928879efd18c5d8c5f19841eb7bd8eafee062`. [46451508323](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46451508323) na d551a197: build PASS, 12/12 Exercise in-place restart FAIL. Job logy 141963682956 (CPU GL), 141963683093 (GPU GL), 141963683016 (CPU SDL) končí až po ordered restart trace na requested GL/SDL presentation not proven. Nejde o prokázanou regresi obrazu: 1lg_main.cpp Log::write_sysinfo ukládá zprávy do sysinfo, vypíše je až Log::quit; browser smoke testuje živou misi před ukončením. Chybná aserce pro všechny režimy nezávisle na rendereru. Screenshot nebyl v těchto neúspěšných jobs vyhodnocen.
- Oprava: skutečný backend (gpu-gl/indexed-gl/cpu-gl/cpu-sdl) se zaznamená současně se změnou již existující presentation submission serial po úspěšném draw/present/pacing a kontrole kontextu. Game::render_frame připojí backend k gameplay-present pouze po skutečné submission. Python vyžaduje explicitní marker správného backendu, native i strict activation pro GPU, nepřítomnost GPU activation u CPU, odmítá chybějící/smíšené markery a známý GL fallback. Zachováno pořadí restart trace, screenshot, page/request error kontroly; žádná změna simulace, výchozího rendereru ani goldens. Desktop restart využívá tutéž aserci.
- Přidány cílené unit testy live log bez SYSINFO, chybějící/nesprávný/smíšený backend, GPU activation a fallback. B06/B07 zůstávají VERIFYING, B08 historický PASS na feac977 beze změny, B09 IMPLEMENTED; nový runtime pending. 46451508462 fixtures PASS na d551a197, 46451508437 parity a 46451508297 CI cancelled (ne PASS). B09 push restart 46452113282 in_progress, parity/CI pending při jednorázové kontrole. Aktuální implementační ID B10, oprava relevantní dřívější diagnostiky má přednost.

- Cílené lokální ověření opravy na `beb8d31480fa0a119bde4bb28815483b63a7a260`: `python3 -m unittest discover -s /tmp/ff-b07-check -p 'renderer_smoke_test.py' -v` 8/8 PASS. Lokální kopie testovacího souboru má přesně shodný Git blob 7adee7d68d7b1821e10a482c26d4298e4b2ce1f0; zkopírované funkce restart_completed a restart_renderer_verified ověřeny proti commitu délkou 2000 znaků a FNV-1a e2c5be8d. Jde o izolované parser unit testy, nikoli celý checkout nebo game build (git ls-remote zde selhal kvůli nedostupnému DNS). Automatické push CI po opravě čeká; bez ručního dispatch. B10 lze provést nezávisle, pokud nový CI neodhalí relevantní regresi.

## Evidence B10 — resize a generace (2026-11-30)

- Audit HEAD `ed0522660444eb230df4df77ba7abd541f2b2442`: 1sp_vdrv.cpp refresh_native_target (325–358) vyměňuje fyzický root pouze při acquisition, zachovává logický token, end() invaliduje staré fyzické views, bez seed/readback; present odloží změnu rozměrů do další acquisition. 1sp_gl.cpp vd_gl_scene_resize odmítá aktivní/invalidní scénu, při stejných rozměrech nemění generaci, při změně volá scene_free (inkrement generation a odstranění scene-local scratch/LUT/glyph resources). GpuBackend::validatePass/end kontrolují generaci a invalidují storage. Kontextové asset caches zůstávají platné při resize stejného GL kontextu.
- Existující tests/gpu_gl_test.cpp native_resize_commands ověřuje tři velikosti, pixelově přesný redraw, zachování nested logical view, odmítnutí retired physical view, nulové seed/upload a jen explicitní testovací readback. Rozšířeno o přímé porovnání GL generation po změně rozměrů, odmítnutí resize aktivního passu i nulových rozměrů bez změny generation a ověření same-size resize bez nové generation po end. Žádné produkční změny; existující gpu_gl/gpu_gl_es registrace a CI trigger zachovány. Statická kontrola asercí proti vd_gl_scene_resize a GpuBackend::end; nový GL/GLES runtime zde neproveden.
- Historický [GPU parity 46438293646](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438293646) f968dcb45e891f076074e45ce4a2f61c9c6bc231, job 141916121150: Synthetic desktop GL/GLES 11/11 PASS (gpu_gl, gpu_gl_es, gpu_cache, render_surface zahrnuty); native drawable resolution matrix FAIL, dosud nevyřešený rozdíl požadovaného drawable (C07/C08). Historický PASS nepokrývá nově přidané aserce ani skutečnou interaktivní změnu velikosti okna. B10 VERIFYING; nový automatický parity CI a interaktivní resize smoke stále otevřené.
- Jednorázová CI kontrola: [46452718513](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46452718513) na beb8d31480fa0a119bde4bb28815483b63a7a260 standalone fixtures success (nová B07 oprava); 46452718590 restart in_progress, 46452718592 parity a 46452719324 CI pending. 46452113282 na předchozí 60a9288 build PASS a 12/12 restart FAIL před opravou SYSINFO, nelze použít jako výsledek opravené verze. B06/B07 VERIFYING, B09 IMPLEMENTED; žádný nový relevantní potvrzený production failure. B11 audit context recovery nezávislý na test-only B10 změně, bez duplicitního dispatch.

## Evidence B11 — obnova WebGL kontextu (2026-11-30)

- Výchozí HEAD `f19790ce0ae75e02a4f3b94f6d1414196d791149`. Reconcile [46452718590](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46452718590) na beb8d31480fa0a119bde4bb28815483b63a7a260: build 141967275976 success, všech 12 browser scénářů success (8 CPU GL/SDL × JSPI/Asyncify × death/restart, 4 strict GPU), explicitní správný submission backend a neuniformní screenshot. Jde o nezávislé cykly v samostatných instancích; B06/B07 DONE podle checklistu, B08 potvrzen. Standalone 46452718513 success, parity/CI 46452718592/46452719324 cancelled, B10 nový parity 46453246962 pending. B09/B10 akceptace stále otevřená.
- Audit: předchozí check_browser_gl_loss vždy ukončil hru, ačkoli vd_gl_restore_presentation již umí zahodit stará GL jména bez delete a obnovit palette/program/VAO. Donor CPU recovery nepřenesen. Přidán sticky lost/restored handshake (pre.js/browser.cpp) a explicitní native GPU recovery před Game::render_frame (plný world redraw); čekání na restored je omezeno na 10 s a používá stávající browser_next_frame. Uvolnění bindingu, abandon GL/cache jmen před ukončením starého backendu, invalidace starých root views, fresh logical/physical scene a generation check, žádný framebuffer seed/upload/readback. Zachovány CPU default, simulace, registry, strict GPU a existující pacing. Ztracený frame během browser wait se nepočítá jako submission; CONTEXTTRACE gameplay-present až po následné skutečné submission. Ostatní partial UI/CPU/parity cesty zůstávají fail-closed, včetně ztráty mimo bezpečnou hranici; B11 není kompletní akceptace všech obrazovek.
- Existující browser smoke rozšířen o opt-in --context-recovery: po ověřeném GPU restartu vyvolá skutečnou ztrátu pomocí WEBGL_lose_context, čeká na restored event a ordered CONTEXTTRACE lost/restored/gameplay-present, kontroluje neuniformní recovered.png a chyby browseru. Dva extra GPU-only scénáře JSPI/Asyncify v existujícím workflow, původních 12 scénářů zachováno. Statická kontrola source/fixture provedena, nový build a browser runtime zatím nedoloženy. B11 VERIFYING; C01 viewport kontrakt je samostatný bezpečný krok během CI, žádný duplicitní dispatch.

## Evidence C01 — viewport contract (2026-11-30)

- HEAD f9f723c7174c2b4d66b43fd0c05d25f0e3e9db45; porovnány existující shared viewport a donor 6396392. Jedna kontrola viewport_fits v 1sp_viewport.h nyní obsluhuje render_viewport, viewport_from_world a stock_input_viewport. Zachována dosavadní geometrie fit/stretch/fill, scale a validace, žádná změna sim ani renderer defaults. Dokumentovány odd letterbox, art grid × Screen::k, world a fyzický drawable vs window points.
- Rozšířen existující gpu_geometry_test: přesný odd fit, shoda obou konstruktorů při k=1..4 a všech fit/stretch kombinacích, nulové a neplatné rozsahy včetně INT32_MAX. Statická kontrola; nový standalone CI čeká, lokální test zatím neproveden.
- B11 browser 46453988900 na f9f723c: build a 12/12 restart PASS, oba context recovery FAIL (JSPI exception, Asyncify target crashed), příčina nevyřešena; B11 VERIFYING, bez tvrzení o akceptaci. C01 nezávislé na context recovery; žádný duplicitní dispatch.

## C. Nativní GPU geometrie a plynulost (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| C01 | DONE | Sjednotit viewport kontrakt | 1sp_viewport.h, 1sp_gpu_geometry.h | Dokumentovaný vztah art grid/world/drawable, fit/stretch, odd sizes, zero size; geometrické fixtures. | Sdílený viewport_fits pro GPU a vstup, dokumentovaný art/world/drawable kontrakt, rozšířená geometrická fixture; 46461279410 na add78eb: GCC/Clang ASan/UBSan fixtures PASS. |
| C02 | DONE | Sjednotit fractional sampling | 1sp_render.h, 1sp_gpu_geometry.h; donor c3015dd/4156d4a | Jedno pravidlo pixel-center a half-open hranic; záporné a sousední hrany bez mezer. | Sdílený pixel_center_edge pro floating scissor, ekvivalentní exact fixed_pixel_edge; doplněna oracle a seam fixture, 46462404270 na e72c69c: GCC/Clang ASan/UBSan PASS. |
| C03 | VERIFYING | Ověřit projekci spritů | NativeCommandBackend, GPU geometry | Mirroring, coverage/index 0 a nested clip odpovídají referenci. | Existující native_scoped_commands rozšířen o nested clip + fractional sprite + mirror + covered zero/transparent oracle; GL/GLES CI pending. |
| C04 | VERIFYING | Ověřit projekci primitiv a glyphů | 1sp_render.h, GPU backend | Solid, LUT, glyph, sampled copy mají správné okraje a pořadí. | Rozšířen existující native_glyph_commands o solid → glyph → LUT → sampled effect, nezávislý pixel oracle a kontrolu nulových transferů; GL/GLES pending. |
| C05 | VERIFYING | Ověřit shadow a alias copy | GPU backend, donor fractional reference | Pořadí write-dependent overlap a displacement zachováno; parity fixture. | Rozšířen native_shadow_commands o vertikální/diagonální overlap, mirror a mixed literal/fill traversal oracle; GL/GLES pending. |
| C06 | VERIFYING | Ověřit nativní target a capture | 1sp_vdrv.cpp, 1sp_gl.cpp | Fyzický indexed target a screenshot mají rozměry drawable viewportu, ne art grid. | Existující replay BMP/IDX + transfer checks rozšířeny o scale=2 v 1440p a native shot_downscale=1; runtime pending. |
| C07 | TODO | Ověřit HiDPI, fullscreen, letterbox | Viewport a device lifecycle | Správné rozměry a aspect po resize, minimizaci a obnově. | — |
| C08 | TODO | Ověřit nativní GPU gameplay | 1080p a druhé dostupné rozlišení | Běžná mise, žádný pravidelný whole-frame upload/readback; evidence counters. | — |
| C09 | TODO | Ověřit zachování simulation/render split | game.cpp, smooth.cpp | Tick 33 ms; render nepřidává tick, nemění RNG ani input assignment. | — |
| C10 | TODO | Sjednotit vizuální pozici kamery | smooth.cpp/.h, donor a59b989/e976b26 | Jedna unrounded kamera; společný pohyb kamery a objektu bez relativního jitteru. | — |
| C11 | TODO | Sjednotit residual spritů a terénu | 1sp_scr1.cpp, 1sp_lev.cpp, GPU geometry | Fractional camera-relative anchor, žádné dvojí Screen::k; test posunu a švů. | — |
| C12 | TODO | Sjednotit fázi parallax vrstev | 1sp_visual_phase.h, smooth.cpp | Každá vrstva má vlastní residual, test odlišných rychlostí. | — |
| C13 | TODO | Sjednotit pozadí, fog a clouds | neutral.cpp, 1sp_lev.cpp | Správný clamp, wrapping a jednotlivé rychlosti bez skoků. | — |
| C14 | TODO | Změřit nezávislé FPS | Existující trace/counters, dostupný high-refresh režim | Počet render frames a ticks za stejný interval zaznamenán; render cadence není omezena na 30 Hz. | — |
| C15 | TODO | Ověřit replay po motion změnách | Referenční replay A09 | Tick/sync/RNG shodné s baseline; vizuální kontrola kamer, spritů a terénu. | — |

## Evidence C02 — pixel-center coverage (2026-11-30)

- C01 DONE: [46461279410](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46461279410) na add78eb492f80235670ce610b01a2bec69523d24, GCC a Clang standalone ASan/UBSan fixtures success (gpu_geometry zahrnut), frame/restart parser success. Browser 46461278885 build a 12/12 restart PASS, oba context recovery FAIL; B11 stále nevyřešeno, nezávislé na coverage. Parity 46461278436 a CI 46461278372 pending.
- Audit donor 6396392 fractionalBounds/executeFractionalShadow/executeFractionalSprite v 1sp_render.h: pixel center i+0.5, half-open, bez blendingu indexů. GPU canonical native projection už používá fixed_pixel_edge a project_translation; floating drawable_scissor měl duplicitní ceil(edge-0.5). Přesun floating varianty do sdíleného 1sp_viewport.h jako pixel_center_edge; zachována exact signed 16.16 varianta a validace finite vstupu, GL bottom-left conversion nezměněna. Žádné CPU raster portování (G), změny simulace nebo goldens.
- Existující gpu_geometry_test rozšířen o shodu floating/fixed s nezávislým pixel-center oracle a partition sousedních scissorů v záporných a kladných hranicích, přesný half tie ±1 fixed jednotka, velikosti 1/7/603. Statická kontrola; nový build/test zatím neproveden, automatický standalone CI pending. C02 VERIFYING, C03 samostatná sprite parity kontrola.

## Evidence C03 — sprite projection (2026-11-30)

- C02 DONE: [46462404270](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46462404270) na e72c69cb236742ced0357a29342fcf77c04a0c87: oba GCC/Clang standalone fixtures s ASan/UBSan success, frame/restart parser success. Parity 46462404147 a CI 46462404125 pending, browser 46462404183 in_progress. B11 zůstává nevyřešeno.
- Audit existující native_sprite_commands (fractional world origin, vertical mirror, covered index 0, transparency), logical_sprite_origin_projection (logical origin and subview), legacy walker parity (horizontal mirror v baked art, vertical flag). Rozšířen pouze native_scoped_commands o vnořený logical clip, fractional origin, oba vertical mirror stavy a nezávislý per-pixel oracle s covered zero a transparent texel. Bez produkční změny; existující GL/GLES workflow, runtime nového testu pending. Statická kontrola fyzické geometrie 2x a clippingu; nejde o runtime PASS. C03 VERIFYING.

## Evidence C04 — ordered native primitives and glyphs (2026-11-30)

- HEAD 6cba9d886930c664589694a0d1436f29379d96da; standalone 46462896867 success (does not exercise GL), parity 46462897011 and CI 46462897036 pending. C03/B10 remain VERIFYING. Earlier browser 46462404183 failure, B11 remains unresolved.
- Existing native_rectangle_commands, native_fractional_effect_commands, native_glyph_commands, native_sampled_commands already cover individual operations. Extended existing registered native_glyph_commands only: solid → fractional mirrored glyph → LUT → overlapping sampled effect. Covered zero at physical (6,3) becomes 255 after LUT and sampled output 30; independent per-pixel coverage and painter-order oracle, zero scene readback/seed/legacy upload during sampled effect. Existing glyph oracle retained, no production or golden changes.
- Static review of sample coordinates, coverage and ordering completed; no new compiled GL/GLES execution here. C04 VERIFYING pending automatic parity. C05 independent shadow/alias-copy audit next; no duplicate dispatch.

## Evidence C05 — ordered shadow overlap (2026-11-30)

- HEAD d93102702933946f6e3c87264b0d92378cee3a56; standalone 46463408716 success; parity 46463409043 and CI 46463408715 in progress. No new GL acceptance evidence for B10/C03/C04. B11 unresolved.
- Existing native_copy_commands covers snapshot/legacyRows, keyed clipping and positive/negative fractional horizontal translations. Existing native_shadow_commands covers mixed literal/fill fractional horizontal dependency. Extended the latter only with distinct per-pixel initial indices and 12 vertical/diagonal cases (dx=-1/0/1, dy=-1/+1, both vertical mirror states). Independent pixel-center oracle preserves encoded row and literal/fill traversal; checks no implicit scene readback/seed/legacy upload. No production/golden changes.
- Static review of bounds and RLE traversal completed; new compiled GL/GLES result pending automatic parity. C05 VERIFYING; C06 independent target/capture audit next.

## Evidence C06 — physical capture (2026-11-30)

- HEAD 1d20b599cebc3b6a5ffda0db99aa3ce757b59dfe; standalone 46465208555 success, parity 46465208545 pending; previous parity 46463409043 in progress. Existing B10/C03–C05 runtime evidence pending, B11 unresolved.
- VD_sdl::dump_frame already captures native_root.rect and forces k=1 for native even with shot_downscale. Existing check_gpu_native.cmake already validates every BMP width/height against IDX byte count, expected fitted drawable and explicit readback totals; native_target_commands already tests 1080/1440/2160 physical GL targets. No production change needed.
- Reuse existing native resolution replay matrix: ART_SCALE defaults to 1 (validated 1..4), 1440p uses 2, native replay explicitly requests shot_downscale=1 while CPU reference keeps 0, logs both settings. No additional long replay or workflow changes. Existing 1080/2160 scale=1 coverage retained. Static review only, runtime pending; prior native window configuration failure remains unresolved for C07. C06 VERIFYING, C07 next.

## D. Zoom, HUD, počasí a aiming (P1)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| D01 | TODO | Sjednotit zoom extent | 1sp_viewport.h, 1sp_vdrv.cpp | 100 % stock, 150 % 320x200 → 480x300 před widescreen; fyzický target stejný. | — |
| D02 | TODO | Dokončit read-only expanded gather | world.cpp/.h, 1sp_lev.cpp | Rozšířený výběr objektů nemění activation/builders/RNG; pop-in zdokumentován. | — |
| D03 | TODO | Dokončit world pass | game.cpp, 1sp_vdrv.cpp | Správný clip a projection scope; návrat na stock UI scope. | — |
| D04 | TODO | Rozšířit terén a pozadí | 1sp_lev.cpp, neutral.cpp | Zoom margins bez prázdných pruhů; správný fog/cloud wrapping. | — |
| D05 | TODO | Rozšířit déšť | neutral.cpp/.h; donor e3d9653/0734e64 | Celý widescreen + zoom-out, původní hustota/velikost/RNG, bez švů. | — |
| D06 | TODO | Rozšířit sníh | neutral.cpp/.h; donor 86868ec/84b3b21 | Stejné podmínky jako déšť, plynulá interpolace částic. | — |
| D07 | TODO | Ověřit lightning/night | neutral.cpp, game.cpp | Efekty pokrývají celý world viewport bez změn simulace. | — |
| D08 | TODO | Oddělit ship HUD pass | my.cpp, view.cpp, game.cpp; donor 091f8fe/9804580 | HUD nezávislý na kameře, horizontálně vycentrovaný; svislá poloha vizuálně ověřena. | — |
| D09 | TODO | Škálovat HUD podle zoomu | 1sp_vdrv.cpp, my.cpp | Lineární scale 100/zoom, při 150 % přibližně 2/3; menu/fade stock. | — |
| D10 | TODO | Zachovat world markers | my.cpp, view.cpp | Radar a aim marker v odpovídajícím world scope. | — |
| D11 | TODO | Invertovat world transform pro myš | 1ee_mous.cpp, 1ee_mouse_geometry.h | Round-trip test rohů/středu při zoom, HiDPI, letterbox a resize; clamp. | — |
| D12 | TODO | Resetovat input transform | game.cpp, 1sp_vdrv.cpp | Pause/menu/restart používá správný UI/world transform bez stale zoom. | — |
| D13 | TODO | Zpřístupnit opt-in zoom | Renderer config, game.cpp | Běžná mise podporuje 100/125/150 %, bez replay-only override; default neměněn. | — |
| D14 | TODO | Akceptovat zoom v gameplay | Desktop strict GPU, widescreen, déšť/sníh | Matice 100/125/150 % × stock/wide, HUD a aim ověřeny; replay A09 shodný. | — |

## E. Aktivní predikce (P1)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| E01 | TODO | Přenést neinvazivní vstupní rozhraní | 1ee.h, 1ee_kbrd.cpp | Peek kláves nemění frontu ani tick assignment. | — |
| E02 | TODO | Přenést mouse a virtual peek | 1ee_mous.cpp, 1ee_virt.cpp | Čtení bez spotřeby eventů a se zachováním D11 transformace. | — |
| E03 | TODO | Přenést detached motion | my.cpp/.h; donor f1b3a9c/3d60117 | VisualMotion/Myship::predict_visual pracuje pouze s value state; žádné audio, weapons, RNG, side effects. | — |
| E04 | TODO | Přenést forecast policy | smooth.cpp/.h; donor 91d54c5/3b684ee | Bound max jeden tick; interpolace fallback; eligibility local single-player. | — |
| E05 | TODO | Sladit kameru a loď | smooth.cpp, my.cpp | Forecast pozice používá společnou kameru bez relativního rozjezdu. | — |
| E06 | TODO | Přenést heading a visual phase | my.cpp/.h, smooth.cpp; donor 8ce12c9/2edd068 | Shortest heading interpolation, všechny relevantní ship sprity a stíny ve stejné fázi. | — |
| E07 | TODO | Resetovat forecast | Smooth, focus, restart, pause/menu | Žádný stale forecast po diskontinuitě nebo ztrátě eligibility. | — |
| E08 | TODO | Vyloučit nepodporované režimy | Smooth policy, demo/network | Demo/network/pause/menu a nepodporované vstupy používají fallback. | — |
| E09 | TODO | Přidat statistiku forecast error | smooth.cpp | Volitelná mean/max odchylka endpointu bez změny hry. | — |
| E10 | TODO | Zpřístupnit predikci | Startup/presentation config | Běžný opt-in, ne jen přepnutí validated_prediction; default beze změny. | — |
| E11 | TODO | Ověřit predikci v gameplay | CPU legacy a strict GPU, běžná mise | Pohyb, otočení, zastavení, kamera, reset; log a vizuální evidence. | — |
| E12 | TODO | Ověřit autoritativní stav | Referenční replay a lokální trace | Shoda tick/sync/RNG; lokální forecast nemění autoritativní stav. | — |

## F. Diagnostika, výkon a desktop/web (P1)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| F01 | TODO | Sjednotit frame trace producer | smooth.cpp, tests/frame_trace.py; donor be267f2 | Sekvence/tick/fraction/frame interval a step/convert/present parsovatelné existujícím nástrojem. | — |
| F02 | TODO | Sjednotit simulation trace | game.cpp, check_simulation_trace.cmake, GPU cadence test | Jeden ověřitelný kontrakt tick/sync/RNG; žádná duplicita bez důvodu. | — |
| F03 | TODO | Sloučit smoke scénáře | renderer_smoke.py, renderer_smoke_test.py | CPU GL/SDL a GPU scénáře, Ready/restart, canvas nonuniformity, failed requests; test parseru. | — |
| F04 | TODO | Registrovat relevantní donor fixtures | CMakeLists.txt, render_surface_test.cpp, gpu_geometry_test.cpp | Pouze chybějící testy aktuálního backendu; Native CPU-specific fixtures při G. | — |
| F05 | TODO | Adaptovat CI diagnostiku | cpu-browser-diagnostics.yml, cpu-renderer-fixtures.yml, existující GPU workflows | CPU/GPU scénáře dostupné, bez přepsání Pages a bez ztráty GPU jobs. | — |
| F06 | TODO | Ověřit atlas | GPU atlas/cache | Běžná mise s atlas on/off; parity a invalidace cache. | — |
| F07 | TODO | Ověřit batching | GPU batch/backend | Pořadí LUT/shadow/copy zachováno, počet draw submissions zaznamenán. | — |
| F08 | TODO | Změřit výkon | Frame trace, GPU counters | Stejná scéna/revize/config, CPU vs GPU, 1080p a další dostupné rozlišení; frame time a submissions. | — |
| F09 | TODO | Rozhodnout o optimalizačních volbách | Renderer config | Zdokumentovat měřený přínos či důvod ponechání opt-in; žádná neautorizovaná změna defaultu. | — |
| F10 | TODO | Sjednotit startup konfiguraci | Renderer config, main.cpp, web/pre.js | Dokumentované skutečné volby a kombinace CPU/GPU, smooth, prediction, zoom, fullscreen/wide. | — |
| F11 | TODO | Ověřit Node/headless | Node Emscripten preset | Build a demo bez GPU závislosti; replay invariant. | — |
| F12 | TODO | Sestavit web | Web Emscripten preset | Úspěšný build a lokálně servírovaná stránka; žádný deployment. | — |
| F13 | TODO | Ověřit JSPI | Reálný browser, existující smoke | CPU i strict GPU pokud podporováno; Ready, mise, restart, zoom/predikce v podporovaných režimech. | — |
| F14 | TODO | Ověřit Asyncify | Reálný browser s ?asyncify | Stejná matice jako JSPI; jedna pacing cesta, bez zablokování. | — |
| F15 | TODO | Ověřit desktop produkt | Dostupný desktop build | CPU/GPU start, input, fullscreen/resize a restart; nepodporované platformy výslovně BLOCKED. | — |

## G. Native CPU jako alternativní backend (P2)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| G01 | TODO | Uzavřít GPU-first milestone | A–F | Všechny A–F DONE; rozhodnutí o aktivaci P2 zaznamenáno, do té doby nezačínat. | — |
| G02 | TODO | Převzít fractional command kontrakt | 1sp_render.h | Fractional16 a společná metadata bez změny existujících GPU příkazů. | — |
| G03 | TODO | Převzít fractional sprite raster | 1sp_render.h, render_surface_test.cpp | Coverage, mirror, clip, padded stride a malformed input fixtures projdou. | — |
| G04 | TODO | Převzít fractional primitiva | 1sp_render.h | Solid, glyph a destination LUT fixtures projdou. | — |
| G05 | TODO | Převzít snapshot copy a sampled LUT | 1sp_render.h | Aliasy a source identity, nearest sampling a pořadí ověřeny. | — |
| G06 | TODO | Převzít ordered shadow | 1sp_render.h, RLE metadata | Mode 4 overlap a validace source span testy projdou. | — |
| G07 | TODO | Integrovat NativeCpuTarget | 1sp_native_cpu.h | Fyzická allocation, root identity, nested clip, projected command fixtures. | — |
| G08 | TODO | Integrovat NativeCpuSession | 1sp_native_cpu.h, 1sp_vdrv.cpp | Reuse, resize transaction, zero-size a teardown fixtures. | — |
| G09 | TODO | Sjednotit scoped authority | 1sp_render.h, 1sp_scr1.cpp, 1sp_scr2.cpp | CPU/GPU scope jsou výlučné; nezávislé work/collision plochy fungují. | — |
| G10 | TODO | Integrovat point sampling a capture | 1sp_scr2.cpp, 1sp_render.h | Logická a fyzická capture, bounds, packed screenshot; žádné stale reads. | — |
| G11 | TODO | Auditovat raw přístupy a FLC handoff | Screen, FLC, game.cpp | Všechny native visual raw accesses migrovány či explicitně zdůvodněny; guard test. | — |
| G12 | TODO | Integrovat SDL prezentaci | 1sp_vdrv.cpp | Physical indexed/ARGB target, resize a skutečné submission; bez legacy upscale. | — |
| G13 | TODO | Integrovat GL prezentaci | 1sp_gl.cpp/.h | Physical CPU upload a palette resolve, správná velikost a obnova kontextu. | — |
| G14 | TODO | Napojit frame lifecycle | game.cpp, 1sp_vdrv.cpp | Clear, draw, capture, present, release v jednom scope; restore jen dokončený frame. | — |
| G15 | TODO | Napojit fractional world dispatch | smooth.cpp, Screen, neutral.cpp | Sprity, pozadí, terén, počasí využívají společný vizuální stav. | — |
| G16 | TODO | Napojit world/HUD scope a input | game.cpp, 1sp_vdrv.cpp, my.cpp | Native CPU zoom/HUD/aim používá stejnou projekční politiku jako GPU. | — |
| G17 | TODO | Přidat explicitní opt-in | Renderer config, native mission gate | Běžná native CPU mise je volitelná, legacy CPU default; jasný unsupported failure. | — |
| G18 | TODO | Ověřit native CPU lifecycle | Desktop a dostupný web | Mise, smrt/restart, resize, pause/menu, capture; žádné stale pixely. | — |
| G19 | TODO | Ověřit CPU/GPU paritu | Společné indexed fixtures, screenshoty a replay | Shoda tam, kde je definována přesná parita; každá odchylka zdokumentována a vysvětlena. | — |

## H. Konsolidace a finální akceptace (P1/P2)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| H01 | TODO | Uzavřít donor inventář | A03, merge_plan.md | Každý rozdíl má finální rozhodnutí a důkaz či důvod; žádné nezařazené položky. | — |
| H02 | TODO | Odstranit prokazatelné duplicity | Společné geometry/phase/command helpers | Žádné používané rozhraní odstraněno; build a relevantní fixtures. | — |
| H03 | TODO | Aktualizovat uživatelskou dokumentaci | docs/README.md a existující integrační plán | Skutečné podporované volby, omezení, stav milestone; žádné konkurenční checklisty. | — |
| H04 | TODO | Spustit závěrečnou regresní matici | Existující CI/presety, původní goldens | Výsledky všech dostupných jobs na jedné revizi; selhání nejsou skryta. | — |
| H05 | TODO | Zopakovat finální gameplay matici | CPU/GPU/native CPU podle scope, desktop a browser | Mise, restart, HUD, počasí, zoom, prediction, resize, cadence a replay ověřeny. | — |
| H06 | TODO | Uzavřít integraci | Tento checklist a merge_plan.md | Všechny povinné kroky DONE, případné P2 odložení explicitně schválené; žádné změny main/deployment. | — |

## Závěrečný report (vyplnit při H06)

- Akceptovaná revize:
- Hotové / odložené / blokované kroky:
- Výsledky desktop, Node, JSPI, Asyncify:
- Výsledky replay a parity:
- Výsledky výkonu:
- Známá omezení a schválené výjimky:
- Další krok:

Reference: [CPU donor](https://github.com/mrazmichal/firefight-smooth-mod/tree/6396392a4a5d0bf94e277a3ca3b03ee8bca44113), [přehled extrakce](merge_plan.md), [aktivní plán](docs/cpu-gpu-integration-merge-plan.md).
