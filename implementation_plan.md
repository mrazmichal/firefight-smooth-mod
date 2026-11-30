# Detailní implementační plán CPU → CPU/GPU

Živý pracovní checklist pro větev `cpuGpuIntegrationMerge`. Navazuje na [merge_plan.md](merge_plan.md) a rozepisuje [aktivní integrační plán](docs/cpu-gpu-integration-merge-plan.md) do malých ověřitelných kroků. Donor je fixován na `6396392`, auditovaný recipient `0a84c36`, společný předek `df3491a`. Vytvořeno 2026-11-30.

## Aktuální stav

- Celkem: 101 kroků; DONE: 7; TODO: 94; IN_PROGRESS: 0; BLOCKED: 0; IMPLEMENTED: 0; VERIFYING: 0; DEFERRED: 0.
- Implementační progres: 7/101 (6.9 %).
- Akceptovaný progres: 7/101 (6.9 %). Jde o počet kroků, nikoli odhad zbývající práce.
- Aktuální krok: **A08**. A01 je pouze ověřená identita blobů, nikoli build nebo runtime akceptace.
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
| A | P0 | 7/9 | Reprodukovatelný společný základ |
| B | P0 | 0/11 | Indexed GPU a lifecycle |
| C | P0 | 0/15 | Nativní GPU geometrie a plynulost |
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
| A08 | TODO | Ověřit strict GPU start | 1sp_renderer_config.h, 1sp_gl.cpp | Title a mise se strict GPU, bez tichého fallbacku. | — |
| A09 | TODO | Zachytit referenční replay | Existující demo, GPU cadence test | Uložené tick/sync/RNG výsledky a příkaz pro opakování; bez změn goldens. | — |

## Evidence A02 — výchozí prostředí (2026-11-30)

- Výchozí HEAD cílové větve před dokumentační změnou: [95c6568d58d3f2da8a3c67a63ce1114a075c198e](https://github.com/mrazmichal/firefight-smooth-mod/commit/95c6568d58d3f2da8a3c67a63ce1114a075c198e); donor a společný předek zůstávají dle záhlaví. HEAD ověřen přes GitHub API.
- Dostupné pracovní prostředí: Debian GNU/Linux 13 (trixie), x86_64, Linux 6.18.57; CMake 3.31.6, Ninja 1.12.1, GCC 14.2.0, Clang 17.0.0, Node v22.16.0, Chromium 144.0.7559.96. Ověřeno příkazy uname, /etc/os-release, command -v a --version. DISPLAY=:0, /dev/dri není dostupné; hardwarové GPU nepotvrzeno, software GL/WebGL ani JSPI runtime neověřeny. Lokální checkout není přítomen; EMSDK a VCPKG_ROOT nejsou nastaveny, emcc a oggenc nejsou na PATH.
- Požadované SDK dle CLAUDE.md a CMakePresets.json: desktop vcpkg v manifest mode s připnutým baseline a VCPKG_ROOT; Windows MSVC x64, Linux GCC/Clang x64, macOS AppleClang arm64 (deployment target 11.0); WASM EMSDK 6.0.11 dle dokumentace CI, aktivace emsdk_env, pro web také oggenc. CMake >= 3.25 a Ninja Multi-Config.
- Přesné příkazy z kořene checkoutu po přípravě závislostí (existující presety, zde nespuštěny):
  - Desktop Linux: `cmake --preset linux-gcc`; `cmake --build --preset linux-gcc-release`; `ctest --preset linux-gcc-release`.
  - Kompletní existující workflow podle platformy: `cmake --workflow --preset linux-gcc`, `cmake --workflow --preset linux-clang`, `cmake --workflow --preset windows-msvc`, `cmake --workflow --preset macos-clang`.
  - Node: `cmake --workflow --preset node-emscripten`. Web: `cmake --workflow --preset web-emscripten`; `python3 -m http.server -d build/web-emscripten/web/Release`; browser výchozí JSPI dle podpory, `?asyncify` pro nucený Asyncify.
  - Existující CI software GL: `cmake --preset linux-gcc -DFF_GPU_GL_TEST=ON`; `cmake --build --preset linux-gcc-release --target gpu_gl_test`; `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --preset linux-gcc-release -R '^gpu_gl a lifecycle (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| B01 | TODO | Auditovat vlastnictví ploch | 1sp_render.h, 1sp_scr1.cpp, 1sp_scr2.cpp | Seznam raw přístupů rozdělen na visual a collision/work; žádný nezdůvodněný visual raw access. | — |
| B02 | TODO | Opravit zjištěné přístupy | Screen, GPU backend | Vizuální operace jdou přes canonical backend; pracovní plochy stále CPU. | — |
| B03 | TODO | Ověřit pořadí indexed operací | GPU parity, RLE, LUT, shadow/copy, glyph, FLC fixtures | Existující relevantní parity testy projdou bez změny goldens. | — |
| B04 | TODO | Invalidovat View před restartem | world.cpp, view.cpp/.h; donor 3557928/56b0f7e | Žádná borrowed reference na zaniklý objekt po restartu. | — |
| B05 | TODO | Resetovat Smooth a rebind kamery | smooth.cpp/.h, world.cpp; donor 5e78b45/a62716b | První frame nové mise nepoužije starý snapshot ani kameru. | — |
| B06 | TODO | Potvrdit skutečný první frame | game.cpp, 1sp_vdrv.cpp | Restart trace rozlišuje začátek, obnovu a skutečnou prezentaci; GPU neobnovuje stale CPU pixely. | — |
| B07 | TODO | Ověřit smrt a restart CPU | Běžná single-player mise | Nejméně 3 cykly smrti/restartu bez černé obrazovky; log. | — |
| B08 | TODO | Ověřit smrt a restart GPU | Strict GPU běžná mise | Nejméně 3 cykly bez černé obrazovky a fallbacku; log. | — |
| B09 | TODO | Ověřit pause/menu a přechody | game.cpp, GPU lifecycle | Návrat z pause/menu a přechod mise zachovají správný obraz. | — |
| B10 | TODO | Ověřit resize a generation invalidation | 1sp_gl.cpp, 1sp_vdrv.cpp, cache | Po resize se vytvoří správná generace, žádná stale reference; test. | — |
| B11 | TODO | Ověřit obnovu kontextu | Existující GPU browser restart/context diagnostika | Ztracený kontext obnoven plným redraw; ne starými CPU pixely; pokud prostředí nedovolí, BLOCKED. | — |

## C. Nativní GPU geometrie a plynulost (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| C01 | TODO | Sjednotit viewport kontrakt | 1sp_viewport.h, 1sp_gpu_geometry.h | Dokumentovaný vztah art grid/world/drawable, fit/stretch, odd sizes, zero size; geometrické fixtures. | — |
| C02 | TODO | Sjednotit fractional sampling | 1sp_render.h, 1sp_gpu_geometry.h; donor c3015dd/4156d4a | Jedno pravidlo pixel-center a half-open hranic; záporné a sousední hrany bez mezer. | — |
| C03 | TODO | Ověřit projekci spritů | NativeCommandBackend, GPU geometry | Mirroring, coverage/index 0 a nested clip odpovídají referenci. | — |
| C04 | TODO | Ověřit projekci primitiv a glyphů | 1sp_render.h, GPU backend | Solid, LUT, glyph, sampled copy mají správné okraje a pořadí. | — |
| C05 | TODO | Ověřit shadow a alias copy | GPU backend, donor fractional reference | Pořadí write-dependent overlap a displacement zachováno; parity fixture. | — |
| C06 | TODO | Ověřit nativní target a capture | 1sp_vdrv.cpp, 1sp_gl.cpp | Fyzický indexed target a screenshot mají rozměry drawable viewportu, ne art grid. | — |
| C07 | TODO | Ověřit HiDPI, fullscreen, letterbox | Viewport a device lifecycle | Správné rozměry a aspect po resize, minimizaci a obnově. | — |
| C08 | TODO | Ověřit nativní GPU gameplay | 1080p a druhé dostupné rozlišení | Běžná mise, žádný pravidelný whole-frame upload/readback; evidence counters. | — |
| C09 | TODO | Ověřit zachování simulation/render split | game.cpp, smooth.cpp | Tick 33 ms; render nepřidává tick, nemění RNG ani input assignment. | — |
| C10 | TODO | Sjednotit vizuální pozici kamery | smooth.cpp/.h, donor a59b989/e976b26 | Jedna unrounded kamera; společný pohyb kamery a objektu bez relativního jitteru. | — |
| C11 | TODO | Sjednotit residual spritů a terénu | 1sp_scr1.cpp, 1sp_lev.cpp, GPU geometry | Fractional camera-relative anchor, žádné dvojí Screen::k; test posunu a švů. | — |
| C12 | TODO | Sjednotit fázi parallax vrstev | 1sp_visual_phase.h, smooth.cpp | Každá vrstva má vlastní residual, test odlišných rychlostí. | — |
| C13 | TODO | Sjednotit pozadí, fog a clouds | neutral.cpp, 1sp_lev.cpp | Správný clamp, wrapping a jednotlivé rychlosti bez skoků. | — |
| C14 | TODO | Změřit nezávislé FPS | Existující trace/counters, dostupný high-refresh režim | Počet render frames a ticks za stejný interval zaznamenán; render cadence není omezena na 30 Hz. | — |
| C15 | TODO | Ověřit replay po motion změnách | Referenční replay A09 | Tick/sync/RNG shodné s baseline; vizuální kontrola kamer, spritů a terénu. | — |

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
 --no-tests=error --output-on-failure`.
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
- Stejný job: gpu_title_parity PASS (2.46 s) a gpu_demo_level1_parity PASS (80.45 s). Kontrola zdrojů tests/check_gpu_title.cmake a tests/check_gpu_demo.cmake: CPU reference používá reálné okno, gl=1, gpu_indexed=0, scale=1, smooth=0, widescreen=0; title vyžaduje 10 IDX/BMP párů (640x400), level1 s mission_render_every=1 vyžaduje nejméně dva shodné páry IDX/BMP, souvislý sync/state trace a replay do konce. Oba testy ověřují skutečné zachycené vykreslení a shodu hashů CPU/GPU; golden_title navíc porovnává existující referenční title goldens. Příkaz CI: `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --preset linux-gcc-release -R '^gpu_(title|demo_level1)_parity a lifecycle (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| B01 | TODO | Auditovat vlastnictví ploch | 1sp_render.h, 1sp_scr1.cpp, 1sp_scr2.cpp | Seznam raw přístupů rozdělen na visual a collision/work; žádný nezdůvodněný visual raw access. | — |
| B02 | TODO | Opravit zjištěné přístupy | Screen, GPU backend | Vizuální operace jdou přes canonical backend; pracovní plochy stále CPU. | — |
| B03 | TODO | Ověřit pořadí indexed operací | GPU parity, RLE, LUT, shadow/copy, glyph, FLC fixtures | Existující relevantní parity testy projdou bez změny goldens. | — |
| B04 | TODO | Invalidovat View před restartem | world.cpp, view.cpp/.h; donor 3557928/56b0f7e | Žádná borrowed reference na zaniklý objekt po restartu. | — |
| B05 | TODO | Resetovat Smooth a rebind kamery | smooth.cpp/.h, world.cpp; donor 5e78b45/a62716b | První frame nové mise nepoužije starý snapshot ani kameru. | — |
| B06 | TODO | Potvrdit skutečný první frame | game.cpp, 1sp_vdrv.cpp | Restart trace rozlišuje začátek, obnovu a skutečnou prezentaci; GPU neobnovuje stale CPU pixely. | — |
| B07 | TODO | Ověřit smrt a restart CPU | Běžná single-player mise | Nejméně 3 cykly smrti/restartu bez černé obrazovky; log. | — |
| B08 | TODO | Ověřit smrt a restart GPU | Strict GPU běžná mise | Nejméně 3 cykly bez černé obrazovky a fallbacku; log. | — |
| B09 | TODO | Ověřit pause/menu a přechody | game.cpp, GPU lifecycle | Návrat z pause/menu a přechod mise zachovají správný obraz. | — |
| B10 | TODO | Ověřit resize a generation invalidation | 1sp_gl.cpp, 1sp_vdrv.cpp, cache | Po resize se vytvoří správná generace, žádná stale reference; test. | — |
| B11 | TODO | Ověřit obnovu kontextu | Existující GPU browser restart/context diagnostika | Ztracený kontext obnoven plným redraw; ne starými CPU pixely; pokud prostředí nedovolí, BLOCKED. | — |

## C. Nativní GPU geometrie a plynulost (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| C01 | TODO | Sjednotit viewport kontrakt | 1sp_viewport.h, 1sp_gpu_geometry.h | Dokumentovaný vztah art grid/world/drawable, fit/stretch, odd sizes, zero size; geometrické fixtures. | — |
| C02 | TODO | Sjednotit fractional sampling | 1sp_render.h, 1sp_gpu_geometry.h; donor c3015dd/4156d4a | Jedno pravidlo pixel-center a half-open hranic; záporné a sousední hrany bez mezer. | — |
| C03 | TODO | Ověřit projekci spritů | NativeCommandBackend, GPU geometry | Mirroring, coverage/index 0 a nested clip odpovídají referenci. | — |
| C04 | TODO | Ověřit projekci primitiv a glyphů | 1sp_render.h, GPU backend | Solid, LUT, glyph, sampled copy mají správné okraje a pořadí. | — |
| C05 | TODO | Ověřit shadow a alias copy | GPU backend, donor fractional reference | Pořadí write-dependent overlap a displacement zachováno; parity fixture. | — |
| C06 | TODO | Ověřit nativní target a capture | 1sp_vdrv.cpp, 1sp_gl.cpp | Fyzický indexed target a screenshot mají rozměry drawable viewportu, ne art grid. | — |
| C07 | TODO | Ověřit HiDPI, fullscreen, letterbox | Viewport a device lifecycle | Správné rozměry a aspect po resize, minimizaci a obnově. | — |
| C08 | TODO | Ověřit nativní GPU gameplay | 1080p a druhé dostupné rozlišení | Běžná mise, žádný pravidelný whole-frame upload/readback; evidence counters. | — |
| C09 | TODO | Ověřit zachování simulation/render split | game.cpp, smooth.cpp | Tick 33 ms; render nepřidává tick, nemění RNG ani input assignment. | — |
| C10 | TODO | Sjednotit vizuální pozici kamery | smooth.cpp/.h, donor a59b989/e976b26 | Jedna unrounded kamera; společný pohyb kamery a objektu bez relativního jitteru. | — |
| C11 | TODO | Sjednotit residual spritů a terénu | 1sp_scr1.cpp, 1sp_lev.cpp, GPU geometry | Fractional camera-relative anchor, žádné dvojí Screen::k; test posunu a švů. | — |
| C12 | TODO | Sjednotit fázi parallax vrstev | 1sp_visual_phase.h, smooth.cpp | Každá vrstva má vlastní residual, test odlišných rychlostí. | — |
| C13 | TODO | Sjednotit pozadí, fog a clouds | neutral.cpp, 1sp_lev.cpp | Správný clamp, wrapping a jednotlivé rychlosti bez skoků. | — |
| C14 | TODO | Změřit nezávislé FPS | Existující trace/counters, dostupný high-refresh režim | Počet render frames a ticks za stejný interval zaznamenán; render cadence není omezena na 30 Hz. | — |
| C15 | TODO | Ověřit replay po motion změnách | Referenční replay A09 | Tick/sync/RNG shodné s baseline; vizuální kontrola kamer, spritů a terénu. | — |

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
 --no-tests=error --output-on-failure`; desktop smoke obdobně -R '^renderer_desktop_smoke a lifecycle (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| B01 | TODO | Auditovat vlastnictví ploch | 1sp_render.h, 1sp_scr1.cpp, 1sp_scr2.cpp | Seznam raw přístupů rozdělen na visual a collision/work; žádný nezdůvodněný visual raw access. | — |
| B02 | TODO | Opravit zjištěné přístupy | Screen, GPU backend | Vizuální operace jdou přes canonical backend; pracovní plochy stále CPU. | — |
| B03 | TODO | Ověřit pořadí indexed operací | GPU parity, RLE, LUT, shadow/copy, glyph, FLC fixtures | Existující relevantní parity testy projdou bez změny goldens. | — |
| B04 | TODO | Invalidovat View před restartem | world.cpp, view.cpp/.h; donor 3557928/56b0f7e | Žádná borrowed reference na zaniklý objekt po restartu. | — |
| B05 | TODO | Resetovat Smooth a rebind kamery | smooth.cpp/.h, world.cpp; donor 5e78b45/a62716b | První frame nové mise nepoužije starý snapshot ani kameru. | — |
| B06 | TODO | Potvrdit skutečný první frame | game.cpp, 1sp_vdrv.cpp | Restart trace rozlišuje začátek, obnovu a skutečnou prezentaci; GPU neobnovuje stale CPU pixely. | — |
| B07 | TODO | Ověřit smrt a restart CPU | Běžná single-player mise | Nejméně 3 cykly smrti/restartu bez černé obrazovky; log. | — |
| B08 | TODO | Ověřit smrt a restart GPU | Strict GPU běžná mise | Nejméně 3 cykly bez černé obrazovky a fallbacku; log. | — |
| B09 | TODO | Ověřit pause/menu a přechody | game.cpp, GPU lifecycle | Návrat z pause/menu a přechod mise zachovají správný obraz. | — |
| B10 | TODO | Ověřit resize a generation invalidation | 1sp_gl.cpp, 1sp_vdrv.cpp, cache | Po resize se vytvoří správná generace, žádná stale reference; test. | — |
| B11 | TODO | Ověřit obnovu kontextu | Existující GPU browser restart/context diagnostika | Ztracený kontext obnoven plným redraw; ne starými CPU pixely; pokud prostředí nedovolí, BLOCKED. | — |

## C. Nativní GPU geometrie a plynulost (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| C01 | TODO | Sjednotit viewport kontrakt | 1sp_viewport.h, 1sp_gpu_geometry.h | Dokumentovaný vztah art grid/world/drawable, fit/stretch, odd sizes, zero size; geometrické fixtures. | — |
| C02 | TODO | Sjednotit fractional sampling | 1sp_render.h, 1sp_gpu_geometry.h; donor c3015dd/4156d4a | Jedno pravidlo pixel-center a half-open hranic; záporné a sousední hrany bez mezer. | — |
| C03 | TODO | Ověřit projekci spritů | NativeCommandBackend, GPU geometry | Mirroring, coverage/index 0 a nested clip odpovídají referenci. | — |
| C04 | TODO | Ověřit projekci primitiv a glyphů | 1sp_render.h, GPU backend | Solid, LUT, glyph, sampled copy mají správné okraje a pořadí. | — |
| C05 | TODO | Ověřit shadow a alias copy | GPU backend, donor fractional reference | Pořadí write-dependent overlap a displacement zachováno; parity fixture. | — |
| C06 | TODO | Ověřit nativní target a capture | 1sp_vdrv.cpp, 1sp_gl.cpp | Fyzický indexed target a screenshot mají rozměry drawable viewportu, ne art grid. | — |
| C07 | TODO | Ověřit HiDPI, fullscreen, letterbox | Viewport a device lifecycle | Správné rozměry a aspect po resize, minimizaci a obnově. | — |
| C08 | TODO | Ověřit nativní GPU gameplay | 1080p a druhé dostupné rozlišení | Běžná mise, žádný pravidelný whole-frame upload/readback; evidence counters. | — |
| C09 | TODO | Ověřit zachování simulation/render split | game.cpp, smooth.cpp | Tick 33 ms; render nepřidává tick, nemění RNG ani input assignment. | — |
| C10 | TODO | Sjednotit vizuální pozici kamery | smooth.cpp/.h, donor a59b989/e976b26 | Jedna unrounded kamera; společný pohyb kamery a objektu bez relativního jitteru. | — |
| C11 | TODO | Sjednotit residual spritů a terénu | 1sp_scr1.cpp, 1sp_lev.cpp, GPU geometry | Fractional camera-relative anchor, žádné dvojí Screen::k; test posunu a švů. | — |
| C12 | TODO | Sjednotit fázi parallax vrstev | 1sp_visual_phase.h, smooth.cpp | Každá vrstva má vlastní residual, test odlišných rychlostí. | — |
| C13 | TODO | Sjednotit pozadí, fog a clouds | neutral.cpp, 1sp_lev.cpp | Správný clamp, wrapping a jednotlivé rychlosti bez skoků. | — |
| C14 | TODO | Změřit nezávislé FPS | Existující trace/counters, dostupný high-refresh režim | Počet render frames a ticks za stejný interval zaznamenán; render cadence není omezena na 30 Hz. | — |
| C15 | TODO | Ověřit replay po motion změnách | Referenční replay A09 | Tick/sync/RNG shodné s baseline; vizuální kontrola kamer, spritů a terénu. | — |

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
. CPU rasterizace s GL prezentací není strict GPU rasterizace.
- Porovnání nezkrácených Git trees testované SHA a HEAD: rozdíly pouze ci.yml, pages.yml a šest Markdown souborů; všechny zdroje, data, presety, testy a goldens identické. Žádné nové spuštění ani ruční vizuální kontrola screenshotů; akceptace vychází z existujících automatických capture a replay testů. Interaktivní gameplay matice zůstává F15/H05.
- Jednorázová CI kontrola: 46431012100 na 83ca31b in_progress, ostatní dostupné stavy shodné s A06. Native drawable matrix 46428894763 zůstává nevyřešena pro C07/C08; neblokuje A08 strict indexed start.

## B. Indexed GPU a lifecycle (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| B01 | TODO | Auditovat vlastnictví ploch | 1sp_render.h, 1sp_scr1.cpp, 1sp_scr2.cpp | Seznam raw přístupů rozdělen na visual a collision/work; žádný nezdůvodněný visual raw access. | — |
| B02 | TODO | Opravit zjištěné přístupy | Screen, GPU backend | Vizuální operace jdou přes canonical backend; pracovní plochy stále CPU. | — |
| B03 | TODO | Ověřit pořadí indexed operací | GPU parity, RLE, LUT, shadow/copy, glyph, FLC fixtures | Existující relevantní parity testy projdou bez změny goldens. | — |
| B04 | TODO | Invalidovat View před restartem | world.cpp, view.cpp/.h; donor 3557928/56b0f7e | Žádná borrowed reference na zaniklý objekt po restartu. | — |
| B05 | TODO | Resetovat Smooth a rebind kamery | smooth.cpp/.h, world.cpp; donor 5e78b45/a62716b | První frame nové mise nepoužije starý snapshot ani kameru. | — |
| B06 | TODO | Potvrdit skutečný první frame | game.cpp, 1sp_vdrv.cpp | Restart trace rozlišuje začátek, obnovu a skutečnou prezentaci; GPU neobnovuje stale CPU pixely. | — |
| B07 | TODO | Ověřit smrt a restart CPU | Běžná single-player mise | Nejméně 3 cykly smrti/restartu bez černé obrazovky; log. | — |
| B08 | TODO | Ověřit smrt a restart GPU | Strict GPU běžná mise | Nejméně 3 cykly bez černé obrazovky a fallbacku; log. | — |
| B09 | TODO | Ověřit pause/menu a přechody | game.cpp, GPU lifecycle | Návrat z pause/menu a přechod mise zachovají správný obraz. | — |
| B10 | TODO | Ověřit resize a generation invalidation | 1sp_gl.cpp, 1sp_vdrv.cpp, cache | Po resize se vytvoří správná generace, žádná stale reference; test. | — |
| B11 | TODO | Ověřit obnovu kontextu | Existující GPU browser restart/context diagnostika | Ztracený kontext obnoven plným redraw; ne starými CPU pixely; pokud prostředí nedovolí, BLOCKED. | — |

## C. Nativní GPU geometrie a plynulost (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| C01 | TODO | Sjednotit viewport kontrakt | 1sp_viewport.h, 1sp_gpu_geometry.h | Dokumentovaný vztah art grid/world/drawable, fit/stretch, odd sizes, zero size; geometrické fixtures. | — |
| C02 | TODO | Sjednotit fractional sampling | 1sp_render.h, 1sp_gpu_geometry.h; donor c3015dd/4156d4a | Jedno pravidlo pixel-center a half-open hranic; záporné a sousední hrany bez mezer. | — |
| C03 | TODO | Ověřit projekci spritů | NativeCommandBackend, GPU geometry | Mirroring, coverage/index 0 a nested clip odpovídají referenci. | — |
| C04 | TODO | Ověřit projekci primitiv a glyphů | 1sp_render.h, GPU backend | Solid, LUT, glyph, sampled copy mají správné okraje a pořadí. | — |
| C05 | TODO | Ověřit shadow a alias copy | GPU backend, donor fractional reference | Pořadí write-dependent overlap a displacement zachováno; parity fixture. | — |
| C06 | TODO | Ověřit nativní target a capture | 1sp_vdrv.cpp, 1sp_gl.cpp | Fyzický indexed target a screenshot mají rozměry drawable viewportu, ne art grid. | — |
| C07 | TODO | Ověřit HiDPI, fullscreen, letterbox | Viewport a device lifecycle | Správné rozměry a aspect po resize, minimizaci a obnově. | — |
| C08 | TODO | Ověřit nativní GPU gameplay | 1080p a druhé dostupné rozlišení | Běžná mise, žádný pravidelný whole-frame upload/readback; evidence counters. | — |
| C09 | TODO | Ověřit zachování simulation/render split | game.cpp, smooth.cpp | Tick 33 ms; render nepřidává tick, nemění RNG ani input assignment. | — |
| C10 | TODO | Sjednotit vizuální pozici kamery | smooth.cpp/.h, donor a59b989/e976b26 | Jedna unrounded kamera; společný pohyb kamery a objektu bez relativního jitteru. | — |
| C11 | TODO | Sjednotit residual spritů a terénu | 1sp_scr1.cpp, 1sp_lev.cpp, GPU geometry | Fractional camera-relative anchor, žádné dvojí Screen::k; test posunu a švů. | — |
| C12 | TODO | Sjednotit fázi parallax vrstev | 1sp_visual_phase.h, smooth.cpp | Každá vrstva má vlastní residual, test odlišných rychlostí. | — |
| C13 | TODO | Sjednotit pozadí, fog a clouds | neutral.cpp, 1sp_lev.cpp | Správný clamp, wrapping a jednotlivé rychlosti bez skoků. | — |
| C14 | TODO | Změřit nezávislé FPS | Existující trace/counters, dostupný high-refresh režim | Počet render frames a ticks za stejný interval zaznamenán; render cadence není omezena na 30 Hz. | — |
| C15 | TODO | Ověřit replay po motion změnách | Referenční replay A09 | Tick/sync/RNG shodné s baseline; vizuální kontrola kamer, spritů a terénu. | — |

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
