# Detailní implementační plán CPU → CPU/GPU

Živý pracovní checklist pro větev `cpuGpuIntegrationMerge`. Navazuje na [merge_plan.md](merge_plan.md) a rozepisuje [aktivní integrační plán](docs/cpu-gpu-integration-merge-plan.md) do malých ověřitelných kroků. Donor je fixován na `6396392`, auditovaný recipient `0a84c36`, společný předek `df3491a`. Vytvořeno 2026-11-30.

## Aktuální stav

- Celkem: 101 kroků; DONE: 32; TODO: 25; IN_PROGRESS: 0; BLOCKED: 0; IMPLEMENTED: 11; VERIFYING: 33; DEFERRED: 0.
- Implementační progres: 76/101 (75.2 %).
- Akceptovaný progres: 32/101 (31.7 %). Jde o počet kroků, nikoli odhad zbývající práce.
- Aktuální krok: **E10–E11 / akceptace A–F** (G01 až po GPU-first gate). E10–E11: CPU/GPU validační gameplay a vizuální vzorky PASS; desktop opt-in implementován, běžný build/runtime pending; E12 A09 a lokální stav PASS; F01–F02 jsou nezávislá diagnostika. A01 je pouze ověřená identita blobů, nikoli build nebo runtime akceptace. B11 context recovery PASS; B09–B10 čekají na Linux lifecycle; C03–C05 GL/GLES PASS. Další forward skupina C06–C09/C15 dle dokončených CI scénářů.
- GPU-first: A–F. Rozhodnutí uživatele 2026-11-30: Native CPU (G) je schválenou součástí cílové integrace pro akademické zkoumání, porovnání backendů a referenční rasterizaci. G zůstává P2 po akceptaci A–F, ale není volitelným rozsahem k odložení; H následuje po G. Zachovat legacy CPU jako default.

## Pravidla práce a aktualizace

1. Číst AGENTS.md, instrukce zvolené role, CLAUDE.md a oba nadřazené plány. Při souběhu rolí platí koordinační protokol AGENTS.md; akceptace pracuje s IMPLEMENTED/VERIFYING mimo jediný implementační IN_PROGRESS slot. Pracovat pouze na cílové větvi. Tento seznam je detailní rozpad, nikoli paralelní fronta úkolů; v nadřazeném plánu udržovat jen souhrn milestone.
2. Implementátor dodržuje pořadí implementace, nikoli pořadí dokončení CI; akceptační agent volí skupiny podle ACCEPTANCE_AGENT.md. Nejvýše jeden IN_PROGRESS, více IMPLEMENTED/VERIFYING současně. Po dokončení kódu pokračovat nejbližším bezpečným krokem, pokud jeho skutečné závislosti existují a výsledek čekajícího testu není nutný. Důvod pokračování zaznamenat pouze při netriviální závislosti nebo riziku. Nepřeskakovat chybějící implementační závislosti; schválené odložení G zůstává výjimkou. Při skutečném blockeru zastavit jen závislou práci.
3. Před změnou porovnat aktuální implementaci s donorem. Pokud již splňuje kritéria, nepsat duplicitní kód; doložit a označit DONE.
4. Stav: TODO = nezačato; IN_PROGRESS = rozpracováno; IMPLEMENTED = kód existuje, akceptace ještě neprošla; VERIFYING = ověřování bylo zadáno a čeká na výsledek; DONE = splněné kritérium a skutečný důkaz; BLOCKED = konkrétní překážka; DEFERRED = výslovně odloženo, nezapočítává se jako hotovo.
5. Každý řádek má stabilní ID, stav a pole Evidence. Při změně stavu aktualizovat stejný řádek podle pravidel evidence níže; přepočítat souhrn, milestone progres a aktuální ID.
6. Malý krok je jednotka sledování, nikoli povinný commit ani samostatný test. Priorita je dokončit merge a použitelné funkce. Seskupovat související změny a ověření, používat existující cílené testy jen tam, kde přinášejí hodnotu; žádné nové testovací frameworky ani kompletní matice po každé změně. Úplná existující matice až H. Bez dostupného důkazu IMPLEMENTED/VERIFYING, nikoli vymyšlené PASS.
7. Neměnit simulaci (33 ms, RNG, activation, collisions, input assignment, demos/network), goldens, default renderer, main, donor ani deployment. Zachovat strict GPU bez fallbacku, GPU ownership, jeden ff_render/Smooth a browser pacing. Žádné hromadné merge/cherry-pick.
8. Při zjištění nové práce vložit podkrok s ID např. C05a, kritériem a závislostí, upravit počty a vysvětlit důvod. Neměnit ID hotových kroků.

9. Na začátku pracovního cyklu jednou zkontrolovat dostupné předchozí výsledky CI. Žádné pasivní čekání, polling smyčky ani duplicitní ruční dispatch. Rychlé cílené fixtures automaticky při relevantních změnách; náročné CI a GPU parity spouštět jen podle skutečné potřeby po funkčním celku pomocí značek v commit message podle AGENTS.md. Priorita podle zvolené role: implementátor dokončuje plán, akceptační agent uzavírá doloženou akceptaci a opravuje kód/testy. `[ci]` a výchozí ruční CI znamenají Linux GCC + Mesa software GL; `[ci-windows]`, `[ci-macos]`, `[ci-web]` pouze při konkrétním platformovém riziku. Samostatné GPU parity/zoom/browser kontroly zachovat. `[full-ci]` až při závěrečné konsolidaci H po implementaci, nikoli při průběžných milestone. Historické commity rutinně znovu netestovat, pokud novější evidence pokrývá jejich kritéria. Nové commity nesmí rušit běžící ani čekající CI. Evidovat run ID/URL, testovaný SHA a skutečný stav; cancelled/skipped nejsou PASS. Novější běh může nahradit starší pouze při pokrytí relevantních změn.
10. Selhání testu nejdřív klasifikovat: potvrzená regrese kódu, chybný/zastaralý test, infrastruktura, nevyjasněné. Ověřit očekávané chování podle kontraktu hry, fixture a konfigurace. Opravit prokázanou relevantní regresi před závislou prací. Chybný test opravit pouze s nezávislým zdůvodněním a zachováním pokrytí; neměnit goldens, neoslabovat assertions ani nevypínat testy jen kvůli zelenému CI. Podezřelé či nesouvisející selhání evidovat a pokračovat bezpečnou nezávislou prací; povinný nevyřešený test není akceptován.
11. Akceptace etapy zůstává podmíněna důkazy; čekající CI samo o sobě neblokuje implementaci další nezávislé etapy. G01 a finální H mají výslovné akceptační brány. Pokud bezpečná práce nezbývá, zapsat blocker a ukončit pracovní cyklus bez čekání.
12. Měřit odděleně implementační progres (IMPLEMENTED + VERIFYING + DONE) a akceptovaný progres (DONE). Kroky čistě ověřovací mohou být VERIFYING bez změny kódu. Aktuální ID je nejbližší bezpečně proveditelný krok; čekající ověření zůstávají viditelná.

### Pravidla evidence a údržby checklistu

- Checklist zachycuje aktuální stav, nikoli historii vývoje. Primární evidence patří do sloupce Evidence / blocker: 1–2 věty, nejvýše 50 slov bez odkazů; výsledek, stav ověření, testovaná revize a odkaz na důkaz, případně konkrétní blocker a další akce.
- Existující evidenci nahrazovat nebo konsolidovat, nikoli připojovat chronologické záznamy. Po ověření odstranit zastaralé mezistavy; novější důkaz použít jen při pokrytí relevantních změn. Nezaměňovat statickou kontrolu, pending, skipped ani cancelled za PASS.
- Samostatnou sekci `### Evidence ID` pod odpovídající etapou vytvářet pouze pro unikátní inventář, reprodukční údaje, referenční výsledky, zásadní rozhodnutí nebo nestandardní akceptaci, které nelze stručně vyjádřit v tabulce. Nevytvářet ji pro každý krok. V tabulce uvést odkaz či krátký souhrn, nikoli duplikovat detaily.
- Rutinní implementační detaily, parametry jednotlivých testů, průběh auditu a historii CI ponechat v kódu, Gitu a CI. U vizuálních kontrol zachovat konfiguraci, scénu a dostupný log/screenshot; u lokálních testů přesný příkaz nebo reprodukovatelný odkaz. Zachovat nevyřešená rizika, omezení důkazů a akceptační kritéria. Psát česky s původními technickými termíny.
- Před commitem ověřit, že evidence není duplicitní, nadpisy mají správnou hierarchii a checklist zůstává čitelný. Historické podrobnosti před konsolidací: [původní evidence](https://github.com/mrazmichal/firefight-smooth-mod/blob/e5a0ded3150ee74ac1d47051c5ced51425e81e18/implementation_plan.md).

## Milestones

| Etapa | Priorita | Progres | Výsledek |
|---|---|---|---|
| A | P0 | 9/9 | Reprodukovatelný společný základ |
| B | P0 | 9/11 | Indexed GPU a lifecycle |
| C | P0 | 5/15 | Nativní GPU geometrie a plynulost |
| D | P1 | 1/14 | Zoom, HUD, počasí a aiming |
| E | P1 | 1/12 | Aktivní predikce |
| F | P1 | 7/15 | Diagnostika, výkon a desktop/web |
| G | P2 | 0/19 | Native CPU jako alternativní backend |
| H | P1/P2 | 0/6 | Konsolidace a finální akceptace |

## A. Reprodukovatelný společný základ (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| A01 | DONE | Ověřit identické soubory donoru | 1sp_flic.cpp, 1sp_flic_decode.h, 1sp_gpu_rle.h, 1sp_lreb.cpp, tests/frame_trace.py | Shodné Git blob SHA na 6396392 a 0a84c36; nepřenášet znovu. | GitHub fetch_file: shoda blob SHA obou auditovaných revizí, audit 2026-11-30; runtime netestován. |
| A02 | DONE | Zaznamenat prostředí a výchozí revizi | CLAUDE.md, CMakePresets.json, AGENTS.md | Zapsaná revize, OS, SDK, dostupné GPU/browser a přesné build příkazy. | Baseline a prostředí: viz A02 níže; ověřeno 2026-11-30, pouze dokumentace. |
| A03 | DONE | Inventarizovat všechny donor-only změny | Git diff 6396392 vs cílový HEAD, merge_plan.md | Každý změněný soubor má kategorii převzít / již přítomno / adaptovat / odložit / odmítnout; nevyřešené rozdíly přiřazené ID. | 51/51 cest klasifikováno, shoda compare a Git trees; viz Evidence A03. |
| A04 | DONE | Prověřit portability a dekodéry | 1sp_lev.cpp, 1sp_lreb.cpp, 1sp_gpu_rle.h, FLC testy | Chybějící bezpečnostní opravy integrovány; existující FLC/RLE fixtures projdou. | Donor opravy přítomny; FLC/RLE GCC/Clang ASan/UBSan PASS, [CI 46428894745](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894745) na 0a84c36 (shodné relevantní zdroje). |
| A05 | DONE | Sjednotit build registraci | source/CMakeLists.txt, ci.yml | CPU i GPU targety zachovány, žádné ztracené existující testy. | Všechny donor targety a ekvivalentní testy zachovány; [CI 46428894752](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752) na 0a84c36 PASS pro nezměněný build/test obsah, nikoli novou konfiguraci workflow. |
| A06 | DONE | Sestavit desktop | Existující desktop preset dle CLAUDE.md | Úspěšný configure a build; log a revize. | Linux GCC/Clang a Windows MSVC Debug/Release configure/build PASS, 79/79 testů; [CI 46428894752](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752) na 0a84c36, shodné build vstupy. macOS netestován. |
| A07 | DONE | Ověřit legacy CPU start | Renderer config, běžná mise | Title a mise skutečně vykresleny; CPU zůstává default. | CPU default; desktop smoke, title/level1 capture parity PASS, [CI 46428894752](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752) na 0a84c36 (shodné zdroje). Automatická kontrola, nikoli ruční gameplay. |
| A08 | DONE | Ověřit strict GPU start | 1sp_renderer_config.h, 1sp_gl.cpp | Title a mise se strict GPU, bez tichého fallbacku. | renderer_config GCC/Clang ASan/UBSan PASS; strict indexed title/level1, nulové legacy transfery, [CI 46428894752](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752) na 0a84c36 (shodné zdroje, software GL). |
| A09 | DONE | Zachytit referenční replay | Existující demo, GPU cadence test | Uložené tick/sync/RNG výsledky a příkaz pro opakování; bez změn goldens. | CI artefakt 15385226340, 4278 ticků CPU/GPU, shodné SHA-256 sync/state; lokální kontrola stop PASS, viz Evidence A09. |

### Evidence A02 — výchozí prostředí (2026-11-30)

- Výchozí HEAD cílové větve před dokumentační změnou: [95c6568d58d3f2da8a3c67a63ce1114a075c198e](https://github.com/mrazmichal/firefight-smooth-mod/commit/95c6568d58d3f2da8a3c67a63ce1114a075c198e); donor a společný předek zůstávají dle záhlaví. HEAD ověřen přes GitHub API.
- Dostupné pracovní prostředí: Debian GNU/Linux 13 (trixie), x86_64, Linux 6.18.57; CMake 3.31.6, Ninja 1.12.1, GCC 14.2.0, Clang 17.0.0, Node v22.16.0, Chromium 144.0.7559.96. Ověřeno příkazy uname, /etc/os-release, command -v a --version. DISPLAY=:0, /dev/dri není dostupné; hardwarové GPU nepotvrzeno, software GL/WebGL ani JSPI runtime neověřeny. Lokální checkout není přítomen; EMSDK a VCPKG_ROOT nejsou nastaveny, emcc a oggenc nejsou na PATH.
- Požadované SDK dle CLAUDE.md a CMakePresets.json: desktop vcpkg v manifest mode s připnutým baseline a VCPKG_ROOT; Windows MSVC x64, Linux GCC/Clang x64, macOS AppleClang arm64 (deployment target 11.0); WASM EMSDK 6.0.11 dle dokumentace CI, aktivace emsdk_env, pro web také oggenc. CMake >= 3.25 a Ninja Multi-Config.
- Přesné příkazy z kořene checkoutu po přípravě závislostí (existující presety, zde nespuštěny):
  - Desktop Linux: `cmake --preset linux-gcc`; `cmake --build --preset linux-gcc-release`; `ctest --preset linux-gcc-release`.
  - Kompletní existující workflow podle platformy: `cmake --workflow --preset linux-gcc`, `cmake --workflow --preset linux-clang`, `cmake --workflow --preset windows-msvc`, `cmake --workflow --preset macos-clang`.
  - Node: `cmake --workflow --preset node-emscripten`. Web: `cmake --workflow --preset web-emscripten`; `python3 -m http.server -d build/web-emscripten/web/Release`; browser výchozí JSPI dle podpory, `?asyncify` pro nucený Asyncify.
  - Existující CI software GL: `cmake --preset linux-gcc -DFF_GPU_GL_TEST=ON`; `cmake --build --preset linux-gcc-release --target gpu_gl_test`; `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --preset linux-gcc-release -R '^gpu_gl$' --no-tests=error --output-on-failure`.

### Evidence A03 — inventář donor-only změn (2026-11-30)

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

### Evidence A09 — referenční replay (2026-11-30)

- HEAD `a7402eb1a246c731f99aa6bcb9def2dcedb0a6ae`; testovaná SHA `0a84c3697dd2cbd57d7a4a48411c79557ebcec37`. Nezkrácené Git trees potvrzují rozdíly pouze ci.yml, pages.yml a šest Markdown souborů; zdroje, data, presety, testy a goldens identické.
- [CI 46428894752 / Linux GCC job 141883070858](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752/job/141883070858): gpu_demo_level1_parity PASS (80.45 s); simulation_cadence_level1 a simulation_cadence_green3 PASS v Debug i Release, cadence 1,2,3,10,0,-1. Existující cadence test porovnává kompletní FF_SYNC a STATETRACE v každé cadence, ověřuje souvislé ticky a sync do konce.
- Nově stažený [artefakt gpu-game-parity 15385226340](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46428894752/artifacts/15385226340) (platnost do 2027-02-28), ZIP SHA-256 `8fa0b84212c52da4cad36480809316f866c3fe000da7da255dd543b8f3a773df` odpovídá GitHub API. Lokálně Python zipfile/hashlib/re: všechny čtyři soubory source/gpu_demo_level1_parity/{cpu,gpu}/{sync-trace,state-trace}.txt validní formát, přesně 4278 souvislých ticků (1..4278) každý. CPU/GPU sync SHA-256 shodné `dc9607b29c19d6d264efec7a77598b8d0f605a332422d17d9eb2f41b5634d89d`; state SHA-256 shodné `6610e0c2f5def0ef19099d48b3fec431a4c0edfe4e3354a144e0669195ccd959`. První sync: FF_SYNC tick=1 rng=15 checksum=9478; poslední: FF_SYNC tick=4278 rng=740 checksum=9315. První state: STATETRACE 1 931149597 1555; poslední: STATETRACE 4278 3434044086 1509. Referenční výsledky a kontrolní součty uloženy zde; celé stopy v CI artefaktu, nikoli nové goldens.
- Reprodukce po přípravě desktop SDK: `cmake --preset linux-gcc -DFF_GPU_GL_TEST=ON -DFF_GPU_GAMEPLAY_TEST=ON`; `cmake --build --preset linux-gcc-release`; `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a ctest --preset linux-gcc-release -R '^gpu_demo_level1_parity$' --no-tests=error --output-on-failure`; `ctest --preset linux-gcc-release -R '^simulation_cadence_(level1|green3)$' --no-tests=error --output-on-failure`. Reference level1: gl=1, gpu_indexed=0/1, smooth=0, scale=1, widescreen=0, fullscreen=0, replay_visual_clock=1, mission_render_every=1, replay_sync_trace=1, simulation_state_trace=1. Nový herní replay nebyl spuštěn; nová kontrola je nezávislá validace skutečných uložených stop.

## B. Indexed GPU a lifecycle (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| B01 | DONE | Auditovat vlastnictví ploch | 1sp_render.h, 1sp_scr1.cpp, 1sp_scr2.cpp | Seznam raw přístupů rozdělen na visual a collision/work; žádný nezdůvodněný visual raw access. | Statický inventář Screen/renderer a relevantních volajících, raw legacy API guard pro B02; viz Evidence B01. |
| B02 | DONE | Opravit zjištěné přístupy | Screen, GPU backend | Vizuální operace jdou přes canonical backend; pracovní plochy stále CPU. | Legacy raw guard pro logical/physical GPU roots; render_surface GCC/Clang sanitizer PASS [CI 46438293367](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438293367) a GL/GLES [CI 46438293646](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438293646) na f968dcb. |
| B03 | DONE | Ověřit pořadí indexed operací | GPU parity, RLE, LUT, shadow/copy, glyph, FLC fixtures | Existující relevantní parity testy projdou bez změny goldens. | GL/GLES 11/11, indexed parity 13/13, net3 a optimization PASS na f968dcb, [CI 46438293646](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438293646); celý workflow není PASS (native matrix, C07/C08). |
| B04 | DONE | Invalidovat View před restartem | world.cpp, view.cpp/.h; donor 3557928/56b0f7e | Žádná borrowed reference na zaniklý objekt po restartu. | Donor View invalidace již přítomna; statický audit a 4/4 browser restart PASS na shodném kódu f968dcb, [CI 46438294031](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438294031). Nejde o sanitizer důkaz absence UAF. |
| B05 | DONE | Resetovat Smooth a rebind kamery | smooth.cpp/.h, world.cpp; donor 5e78b45/a62716b | První frame nové mise nepoužije starý snapshot ani kameru. | Reset snapshotů a rebind kamery již přítomny; 4/4 restart PASS na f968dcb, [CI 46438294031](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438294031). Bez samostatné numerické aserce kamery; forecast reset až E07. |
| B06 | DONE | Potvrdit skutečný první frame | game.cpp, 1sp_vdrv.cpp | Restart trace rozlišuje začátek, obnovu a skutečnou prezentaci; GPU neobnovuje stale CPU pixely. | Submission serial sjednocen pro CPU/GPU; 12/12 browser restart PASS (8 CPU, 4 GPU), správný backend a obraz, [CI 46452718590](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46452718590) na beb8d31. |
| B07 | DONE | Ověřit smrt a restart CPU | Běžná single-player mise | Nejméně 3 cykly smrti/restartu bez černé obrazovky; log. | 8 CPU restart scénářů PASS, správný backend a neuniformní canvas; [CI 46452718590](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46452718590) na beb8d31. Samostatné browser instance, nikoli opakované restarty jedné instance. |
| B08 | DONE | Ověřit smrt a restart GPU | Strict GPU běžná mise | Nejméně 3 cykly bez černé obrazovky a fallbacku; log. | 4/4 strict GPU restart PASS na feac977 [CI 46451270840](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46451270840), potvrzeno na beb8d31 [CI 46452718590](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46452718590). Samostatné instance; bez důkazu všech mezilehlých snímků. |
| B09 | VERIFYING | Ověřit pause/menu a přechody | game.cpp, GPU lifecycle | Návrat z pause/menu a přechod mise zachovají správný obraz. | X11 smoke CPU GL/SDL a strict GPU vyžaduje nové ordered Pause/Pause/Esc/Esc submissions; screenshot skutečného okna po každém stavu, zákaz uniformního obrazu, CI artefakt. Runtime, vizuální správnost a přechod mezi různými misemi pending (viz Evidence B09). |
| B10 | VERIFYING | Ověřit resize a generation invalidation | 1sp_gl.cpp, 1sp_vdrv.cpp, cache | Po resize se vytvoří správná generace, žádná stale reference; test. | GL resize fixture PASS [46495016370](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46495016370); X11 runtime guard a A→B→A test 276b70f neprovedeny ([46506658460](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46506658460), vcpkg HTTP 618). Bootstrap 3 pokusy, lokální mock 5/5 PASS; skutečný download, resize a GLES pending. |
| B11 | DONE | Ověřit obnovu kontextu | Existující GPU browser restart/context diagnostika | Ztracený kontext obnoven plným redraw; ne starými CPU pixely; pokud prostředí nedovolí, BLOCKED. | [CI 46506093845](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46506093845) aa6a3ca: JSPI/Asyncify context 2/2 PASS, ordered loss/restore/redraw a nulové delty všech 5 transfer counterů, neuniformní capture; restart 12/12 PASS. Následné resize guardy nemění recovery kontrakt (6b6ed45). |

### Evidence B01 — vlastnictví ploch (2026-11-30)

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

### Evidence B09 — reprodukce interaktivního ověření

- Ověření B09: běžná strict GPU mise s renderer=gpu gl=1 smooth=2 lifecycle_trace=1, po fade-in stisk Pause, Pause, Esc, Esc (kbdsta.cpp:293,308; menu zavřít standardní akcí), ukončit misi a spustit jinou. Vyžadovat gameplay-present, paused-present, gameplay-present, menu-present, gameplay-present, mission-end, nový mission-begin/gameplay-present; zkontrolovat neuniformní správný obraz po každém návratu a nové misi, žádný fallback. Log/screenshot zatím chybí. Stejnou kontrolu opakovat na CPU dle dostupnosti. Automatické CI build není náhrada interaktivního scénáře.

## C. Nativní GPU geometrie a plynulost (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| C01 | DONE | Sjednotit viewport kontrakt | 1sp_viewport.h, 1sp_gpu_geometry.h | Dokumentovaný vztah art grid/world/drawable, fit/stretch, odd sizes, zero size; geometrické fixtures. | Sdílený viewport_fits, art/world/drawable kontrakt a geometry fixture; GCC/Clang ASan/UBSan PASS [CI 46461279410](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46461279410) na add78eb. |
| C02 | DONE | Sjednotit fractional sampling | 1sp_render.h, 1sp_gpu_geometry.h; donor c3015dd/4156d4a | Jedno pravidlo pixel-center a half-open hranic; záporné a sousední hrany bez mezer. | Sdílený pixel_center_edge a exact fixed_pixel_edge, oracle a seam fixture; GCC/Clang ASan/UBSan PASS [CI 46462404270](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46462404270) na e72c69c. |
| C03 | DONE | Ověřit projekci spritů | NativeCommandBackend, GPU geometry | Mirroring, coverage/index 0 a nested clip odpovídají referenci. | GL i GLES PASS, native_scoped_commands: mirror, nested clip, coverage/index 0 a fractional sampling oracle; [CI 46509560732, krok Synthetic, desktop GL and GLES tests](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46509560732/job/142168877581) na b5aede6, HEAD pouze docs změna. Mesa software GL; timing FAIL, celý workflow není PASS. |
| C04 | DONE | Ověřit projekci primitiv a glyphů | 1sp_render.h, GPU backend | Solid, LUT, glyph, sampled copy mají správné okraje a pořadí. | GL i GLES PASS, native_rectangle/glyph/sampled_commands, ordered LUT, pixel oracle a transfer guard; [CI 46509560732, krok Synthetic, desktop GL and GLES tests](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46509560732/job/142168877581) na b5aede6, HEAD pouze docs změna. Mesa software GL; timing FAIL, celý workflow není PASS. |
| C05 | DONE | Ověřit shadow a alias copy | GPU backend, donor fractional reference | Pořadí write-dependent overlap a displacement zachováno; parity fixture. | GL i GLES PASS, native_copy_commands (oba overlap orders), native_shadow_commands (12 mirror/displacement případů, transfer guard); [CI 46509560732, krok Synthetic, desktop GL and GLES tests](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46509560732/job/142168877581) na b5aede6, HEAD pouze docs změna. Mesa software GL; timing FAIL, celý workflow není PASS. |
| C06 | VERIFYING | Ověřit nativní target a capture | 1sp_vdrv.cpp, 1sp_gl.cpp | Fyzický indexed target a screenshot mají rozměry drawable viewportu, ne art grid. | [CI 46489507479](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46489507479) a735d0b: 1080p PASS, 1440p/2160p timeout. CAPTURE_ONLY sdílí původní BMP/IDX a transfer validátor, přidáno 8 regresních scénářů; jejich spuštění a nová runtime evidence pending. |
| C07 | VERIFYING | Ověřit HiDPI, fullscreen, letterbox | Viewport a device lifecycle | Správné rozměry a aspect po resize, minimizaci a obnově. | [CI 46438293646](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438293646) 0/3 na f968dcb: registry fullscreen default a fit_window přepisují testovací geometrii. Izolované prefs a zachování explicitního okna opraveny; runtime matrix, interaktivní HiDPI/fullscreen/minimize pending. |
| C08 | VERIFYING | Ověřit nativní GPU gameplay | 1080p a druhé dostupné rozlišení | Běžná mise, žádný pravidelný whole-frame upload/readback; evidence counters. | Desktop strict GPU timed mission/restart 1920×1080 a 2560×1440, izolované windowed prefs, engine drawable guard, požadovány všechny zero transfer reports; parser a mocked launch fixtures. Linux Mesa CI vyžádáno; skutečný gameplay a HW evidence pending. |
| C09 | VERIFYING | Ověřit zachování simulation/render split | game.cpp, smooth.cpp | Tick 33 ms; render nepřidává tick, nemění RNG ani input assignment. | Existující replay midpoint probe kontroluje local_frame, RNG, sync tick a původní STATETRACE hash/aktivní objekty před/po mezisnímku; statická kontrola, runtime pending. |
| C10 | VERIFYING | Sjednotit vizuální pozici kamery | smooth.cpp/.h, donor a59b989/e976b26 | Jedna unrounded kamera; společný pohyb kamery a objektu bez relativního jitteru. | Jediná fixed16 kamera i pro parallax, sdílený object_origin_fixed v Smooth; geometrický test společné translace přes záporné i kladné kotvy, k=1..4. Standalone [46469884179](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46469884179) na 51916bf PASS; vizuální akceptace pending. |
| C11 | VERIFYING | Sjednotit residual spritů a terénu | 1sp_scr1.cpp, 1sp_lev.cpp, GPU geometry | Fractional camera-relative anchor, žádné dvojí Screen::k; test posunu a švů. | Sdílený exact_picture_origin použit ve sprite emitteru, geometrický test shody s unit-parallax terénem, flip, k=1..4 a sousední hrany; standalone [46470530474](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46470530474) na 6c14845 PASS, gameplay pending. |
| C12 | VERIFYING | Sjednotit fázi parallax vrstev | 1sp_visual_phase.h, smooth.cpp | Každá vrstva má vlastní residual, test odlišných rychlostí. | Sdílený plane_camera_pixels pro raster a exact_plane_camera pro residual; 14 420 kombinací multiplikátorů, znamének a k ověřeno numerickým JS modelem; C++ standalone [46470864067](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46470864067) na 1b7ecdd PASS; gameplay pending. |
| C13 | VERIFYING | Sjednotit pozadí, fog a clouds | neutral.cpp, 1sp_lev.cpp | Správný clamp, wrapping a jednotlivé rychlosti bez skoků. | Native fog používá přesnou fixed16 normalizaci i přes více period; 1008 kombinací ověřeno celočíselným JS modelem. Background clamp a individuální cloud velocity již existují; Standalone [46471117708](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46471117708) na d76ca87 PASS; gameplay pending. |
| C14 | IMPLEMENTED | Změřit nezávislé FPS | Existující trace/counters, dostupný high-refresh režim | Počet render frames a ticks za stejný interval zaznamenán; render cadence není omezena na 30 Hz. | Opt-in cadence_trace=1 v časované singleplayer misi loguje CADENCETRACE (ms, frames, ticks, between, backend) po 5 s; pause/menu/fade reset. High-refresh měření skutečné mise pending; statická kontrola. |
| C15 | VERIFYING | Ověřit replay po motion změnách | Referenční replay A09 | Tick/sync/RNG shodné s baseline; vizuální kontrola kamer, spritů a terénu. | Existující native replay kontroluje 4278 souvislých FF_SYNC/STATETRACE ticků a oba historické SHA-256 A09 pro CPU i GPU; bez změny goldens. Runtime a vizuální akceptace pending. |

## D. Zoom, HUD, počasí a aiming (P1)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| D01 | VERIFYING | Sjednotit zoom extent | 1sp_viewport.h, 1sp_vdrv.cpp | 100 % stock, 150 % 320x200 → 480x300 před widescreen; fyzický target stejný. | Sdílený zoom_picture pro alokaci tokenu i validaci scope, zachován fyzický target a gate. Numerický model 612 kombinací šířky, k, zoomu PASS; Standalone [46473099344](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46473099344) na a3bb5a4 PASS; GPU runtime pending. |
| D02 | IMPLEMENTED | Dokončit read-only expanded gather | world.cpp/.h, 1sp_lev.cpp | Rozšířený výběr objektů nemění activation/builders/RNG; pop-in zdokumentován. | Expanded replay callback porovnává existující hash, aktivní počet, RNG a input/sync tick před/po; zoom test vyžaduje marker. Dormant pop-in zdokumentován; runtime pending. |
| D03 | VERIFYING | Dokončit world pass | game.cpp, 1sp_vdrv.cpp | Správný clip a projection scope; návrat na stock UI scope. | [CI 46488507848](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46488507848) na 3f802f1: expanded nested rectangle fixture FAIL; Screen i CPU kontrakt vyžadují preclip. Fixture nyní ověřuje odmítnutí unresolved a exact-origin clipping se stejným pixel oracle. GL pending. |
| D04 | IMPLEMENTED | Rozšířit terén a pozadí | 1sp_lev.cpp, neutral.cpp | Zoom margins bez prázdných pruhů; správný fog/cloud wrapping. | Background a Snow používají společné weather_margins jako fog/cloud; zachován smooth přesah a stock větvení. Numerická ekvivalence a pokrytí 1020 konfigurací PASS; vizuální runtime pending. |
| D05 | VERIFYING | Rozšířit déšť | neutral.cpp/.h; donor e3d9653/0734e64 | Celý widescreen + zoom-out, původní hustota/velikost/RNG, bez švů. | Native rain používá společné fixed-point periodické kopie, přesná fáze a velikost 1 world unit, bez zásahu do RNG/ticku. Model 240 seam konfigurací PASS; standalone [46475283636](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46475283636) na 10662d6 PASS; vizuální runtime pending. |
| D06 | VERIFYING | Rozšířit sníh | neutral.cpp/.h; donor 86868ec/84b3b21 | Stejné podmínky jako déšť, plynulá interpolace částic. | Snow sdílí native fixed-point emitter s Rain; celočíselný fallback pokrývá obě osy. Respawn reset zachován, model 1080 interpolovaných konfigurací PASS; standalone [46475647693](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46475647693) na 5df8eb6 PASS; vizuální runtime pending. |
| D07 | VERIFYING | Ověřit lightning/night | neutral.cpp, game.cpp | Efekty pokrývají celý world viewport bez změn simulace. | Lightning LUT přímo na celý expanded root; night sdílí legacy reflection helper. Model 1224 osových konfigurací PASS, standalone [46475985577](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46475985577) na ada7b82 PASS; zoom runtime pending. |
| D08 | IMPLEMENTED | Oddělit ship HUD pass | my.cpp, view.cpp, game.cpp; donor 091f8fe/9804580 | HUD nezávislý na kameře, horizontálně vycentrovaný; svislá poloha vizuálně ověřena. | Deferred HUD vstupuje se screen origin 0,0 bez fine residual; RAII vrací stock origin i při výjimce. DispInfo drží původní anchor a pořadí; statická kontrola, vizuální runtime pending. |
| D09 | VERIFYING | Škálovat HUD podle zoomu | 1sp_vdrv.cpp, my.cpp | Lineární scale 100/zoom, při 150 % přibližně 2/3; menu/fade stock. | HUD scope používá native_frame_zoom z úspěšného world passu. Fixture zachovává poměr 100/zoom a nově kontroluje přesné pixel-center hranice HUD a stock overlay pro všech 51 hodnot; GL a vizuální runtime pending. |
| D10 | VERIFYING | Zachovat world markers | my.cpp, view.cpp | Radar a aim marker v odpovídajícím world scope. | Radar/aim ve world passu. Expanded GL fixture nově ověřuje i skutečný typ příkazu aim markeru (indexed sprite, fractional origin) po HUD/overlay, s pixel diagnostikou. GL/GLES a vizuální gameplay pending; poslední Linux setup HTTP 618, [CI 46506658460](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46506658460). |
| D11 | DONE | Invertovat world transform pro myš | 1ee_mous.cpp, 1ee_mouse_geometry.h | Round-trip test rohů/středu při zoom, HiDPI, letterbox a resize; clamp. | Mouse::goto_xy používá inverzní window_pointer (ceil, clamp); round-trip 240 516 případů zoom/HiDPI/letterbox/resize, remap a clamp GCC/Clang ASan/UBSan PASS, [CI 46506094034](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46506094034) na aa6a3ca. Geometrické kritérium splněno; gameplay aiming pending v D14. |
| D12 | VERIFYING | Resetovat input transform | game.cpp, 1sp_vdrv.cpp | Pause/menu/restart používá správný UI/world transform bez stale zoom. | Lifecycle trace nyní loguje aplikovaný mouse_rect při úspěšné prezentaci; X11 fixture používá GPU zoom=150, CPU=100 a nezávisle kontroluje souřadnice při post-restart gameplay a pause/menu/resume. Linux runtime a další restart přechody pending; CI vyžádáno. |
| D13 | VERIFYING | Zpřístupnit opt-in zoom | Renderer config, game.cpp | Běžná mise podporuje 100/125/150 %, bez replay-only override; default neměněn. | Experimentální renderer=gpu zoom=125/150 bez replay gate, výchozí 100; native scope a UI gate zachovány. [GPU zoom CI 46479190756](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46479190756) na 6924b2d: stock 100/125/150 PASS, wide100 timeout; běžná mise a vizuální akceptace pending. |
| D14 | VERIFYING | Akceptovat zoom v gameplay | Desktop strict GPU, widescreen, déšť/sníh | Matice 100/125/150 % × stock/wide, HUD a aim ověřeny; replay A09 shodný. | [CI 46479190756](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46479190756) 6924b2d: stock 3/3 PASS, wide100 timeout (4103/4278 shodných ticků); limit zvýšen na 540s/case. Verifier nyní vyžaduje 4278 ticků a oba A09 SHA-256 v každé konfiguraci; lokální syntetická regrese 8/8 PASS (blob 27554aa). GPU zoom CI vyžádáno; vizuální akceptace pending. |

## E. Aktivní predikce (P1)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| E01 | IMPLEMENTED | Přenést neinvazivní vstupní rozhraní | 1ee.h, 1ee_kbrd.cpp | Peek kláves nemění frontu ani tick assignment. | Kbd::live_scan z donoru 6396392 čte SDL snapshot a focus, bez pump/consume či Eem zápisů. Primární scan aliasy zachovány, parallel_scan přesný dle Vkey::complete; C++ scan fixture [46483294487](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46483294487) na 85a6cb1 PASS; SDL runtime pending. |
| E02 | IMPLEMENTED | Přenést mouse a virtual peek | 1ee_mous.cpp, 1ee_virt.cpp | Čtení bez spotřeby eventů a se zachováním D11 transformace. | Mouse::live_xy sdílí D11 logical_pointer; model 34952 případů clamp/scale PASS. Vkey::live_is čte SDL snapshot, bez event consume; statická kontrola, build/runtime pending. |
| E03 | IMPLEMENTED | Přenést detached motion | my.cpp/.h; donor f1b3a9c/3d60117 | VisualMotion/Myship::predict_visual pracuje pouze s value state; žádné audio, weapons, RNG, side effects. | Převzat detached Posit/Move z 6396392; audit 11 Move/Turn metod bez zápisu do hry, původní simulace beze změny. Predikce nezapojena; build a runtime pending. |
| E04 | VERIFYING | Přenést forecast policy | smooth.cpp/.h; donor 91d54c5/3b684ee | Bound max jeden tick; interpolace fallback; eligibility local single-player. | Existující policy napojena na Smooth, gate zavřená; fallback a native residual zachovány. Standalone [46480358353](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46480358353) na a907a5f PASS (1024 kombinací a časové hranice); gameplay pending. |
| E05 | VERIFYING | Sladit kameru a loď | smooth.cpp, my.cpp | Forecast pozice používá společnou kameru bez relativního rozjezdu. | Společná kvantizace ship/camera offsetu; izolovaný C++17 UBSan harness 3825 forecast a 15300 projekčních případů PASS. GPU geometry standalone [46480802691](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46480802691) na dd6d434 PASS; gameplay pending. |
| E06 | VERIFYING | Přenést heading a visual phase | my.cpp/.h, smooth.cpp; donor 8ce12c9/2edd068 | Shortest heading interpolation, všechny relevantní ship sprity a stíny ve stejné fázi. | Gated forecast heading, shortest arc a legacy phase rounding; 21 render call sites, kolize/trail history beze změny. Standalone [46481186184](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46481186184) na 77c4aa8 PASS; gameplay pending. |
| E07 | IMPLEMENTED | Resetovat forecast | Smooth, focus, restart, pause/menu | Žádný stale forecast po diskontinuitě nebo ztrátě eligibility. | Reset frame-owned heading/ship/camera před frame, při end/restart/mission end; scope guard při výjimce. Statický audit focus/pause/menu/jump fallback PASS; build a runtime pending. |
| E08 | VERIFYING | Vyloučit nepodporované režimy | Smooth policy, demo/network | Demo/network/pause/menu a nepodporované vstupy používají fallback. | Explicitní whitelist keyboard/mouse, ignore_my a NetMsg fallback; demo/network/pause/menu gate zachována. Statický audit a JS model 28 kombinací PASS; C++ fixture [46481764866](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46481764866) na 5cce701 PASS; gameplay pending. |
| E09 | VERIFYING | Přidat statistiku forecast error | smooth.cpp | Volitelná mean/max odchylka endpointu bez změny hry. | [CI 46507301885](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46507301885) 8d9552d: PREDICTTRACE/PREDICTSTATE a skutečný souhrn L1 CPU 0.021/0.981 (1181), GPU 0.023/0.981 (1085), mean/max; artefakt ověřen. |
| E10 | VERIFYING | Zpřístupnit predikci | Startup/presentation config | Běžný opt-in, ne jen přepnutí validated_prediction; default beze změny. | Desktop opt-in bez FF_PREDICTION_VALIDATION; web gate a fallback zachovány. [CI 46507301885](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46507301885) 8d9552d: CPU/GPU gameplay, video a A09 PASS. Izolovaný C++17 UBSan startup 216 případů PASS; běžný build/gameplay pending. Běžný desktop CI `[prediction-validation]` vyžádán (OFF, nový marker); ostatní aserce beze změny. |
| E11 | VERIFYING | Ověřit predikci v gameplay | CPU legacy a strict GPU, běžná mise | Pohyb, otočení, zastavení, kamera, reset; log a vizuální evidence. | [CI 46507301885](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46507301885) 8d9552d: CPU/GPU gameplay, restart, stav a video 300+300 snímků PASS; vizuální vzorky pohybu/otočení/zastavení bez zjevného rozjezdu kamery. Běžný build a high-refresh pending. |
| E12 | DONE | Ověřit autoritativní stav | Referenční replay a lokální trace | Shoda tick/sync/RNG; lokální forecast nemění autoritativní stav. | [CI 46503217878](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46503217878/job/142146487014) e38fada: CPU/GPU lokální PREDICTSTATE a sync/state PASS; headless CPU level1 ve 6 kadencích, 4278 souvislých ticků a oba původní A09 SHA-256 PASS. Validační build; grafická replay parita C15 zvlášť. |

## F. Diagnostika, výkon a desktop/web (P1)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| F01 | IMPLEMENTED | Sjednotit frame trace producer | smooth.cpp, tests/frame_trace.py; donor be267f2 | Sekvence/tick/fraction/frame interval a step/convert/present parsovatelné existujícím nástrojem. | Donor FRAMETRACE adaptován do Smooth; opt-in `frame_trace=1`, mise resetuje sekvenci, alpha před end_frame a timing před resetem HUD. Parser odmítá neúplný marker bez payloadu; přidán regresní test. Runtime producer a ověření fixture pending. |
| F02 | IMPLEMENTED | Sjednotit simulation trace | game.cpp, check_simulation_trace.cmake, GPU cadence test | Jeden ověřitelný kontrakt tick/sync/RNG; žádná duplicita bez důvodu. | Zachován FF_SYNC/STATETRACE a cadence test; `simulation_trace=1` používá stejný producent i lokálně, state po skutečném update. Lokální sync=0 dle make_csum, RNG a hash čteny bez změn simulace. Statický audit; build a runtime pending. |
| F03 | DONE | Sloučit smoke scénáře | renderer_smoke.py, renderer_smoke_test.py | CPU GL/SDL a GPU scénáře, Ready/restart, canvas nonuniformity, failed requests; test parseru. | [Browser CI 46493232717](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46493232717) b36a490 17/17 PASS: Ready/reload, CPU GL/SDL a strict GPU restart/death/context, kontrola obrazu a HTTP/request errors. [Standalone 46493232467](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46493232467) 4/4 PASS včetně parseru. |
| F04 | DONE | Registrovat relevantní donor fixtures | CMakeLists.txt, render_surface_test.cpp, gpu_geometry_test.cpp | Pouze chybějící testy aktuálního backendu; Native CPU-specific fixtures při G. | Doplněny společné donor geometry fixtures; registrace zachována, Native CPU až G. [Standalone 46487291027](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46487291027) na 79e64bb: GCC/Clang ASan/UBSan a Python PASS. |
| F05 | DONE | Adaptovat CI diagnostiku | cpu-browser-diagnostics.yml, cpu-renderer-fixtures.yml, existující GPU workflows | CPU/GPU scénáře dostupné, bez přepsání Pages a bez ztráty GPU jobs. | [Browser CI 46493232717](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46493232717) b36a490 17/17 PASS: sdílený build obou bundle, replay/reload, CPU GL/SDL a GPU restart/death/context. [Standalone 46493232467](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46493232467) PASS. GPU jobs zachovány, Pages nezměněny. |
| F06 | VERIFYING | Ověřit atlas | GPU atlas/cache | Běžná mise s atlas on/off; parity a invalidace cache. | [Replay 46438293646](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46438293646) na f968dcb: atlas/batch matrix PASS, celý workflow FAIL. Přidán packed cache fixture explicitní invalidace stejné revize, pin a chybná revize; [Standalone 46487855974](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46487855974) na 4cc3430 PASS. Aktuální timed gameplay on/off a parity pending. |
| F07 | VERIFYING | Ověřit batching | GPU batch/backend | Pořadí LUT/shadow/copy zachováno, počet draw submissions zaznamenán. | Existující GL fixture ověřuje LUT/copy/shadow a draw counters; doplněn exhaustive planner oracle 19 531 streamů, izolovaný GCC/Clang ASan/UBSan PASS. [Standalone 46488132676](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46488132676) na a28de5c PASS; aktuální GL/gameplay counters pending. |
| F08 | VERIFYING | Změřit výkon | Frame trace, GPU counters | Stejná scéna/revize/config, CPU vs GPU, 1080p a další dostupné rozlišení; frame time a submissions. | Parametrizovaný timed level1 CPU/native, 1080p/1440p, stejný drawable, bez captures, FRAMETRACE a draw counters, A09 trace a zero GPU transfers. [GPU parity 46505231968](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46505231968/job/142153595008) 8be2f30: TEST_INFRASTRUCTURE — download vcpkg-glibc HTTP 618, build i timing/GL/replay přeskočeny; software GL a HW měření pending. |
| F09 | DONE | Rozhodnout o optimalizačních volbách | Renderer config | Zdokumentovat měřený přínos či důvod ponechání opt-in; žádná neautorizovaná změna defaultu. | Atlas/batching zůstávají opt-in: historická replay parity nestačí k prokázání přínosu, aktuální F08 timing a HW evidence chybí. Default nezměněn; batch vyžaduje atlas. |
| F10 | IMPLEMENTED | Sjednotit startup konfiguraci | Renderer config, main.cpp, web/pre.js | Dokumentované skutečné volby a kombinace CPU/GPU, smooth, prediction, zoom, fullscreen/wide. | main.cpp: GPU transfer a donor simulation/state trace forwarding pro CLI/URL, key=value zachováno. Izolovaný C++17 GCC/UBSan harness 63 případů PASS (stejná větev parseru); plný build/runtime pending. Volby v README; predikční gate nezměněna. Acceptance active: F10; source/game/main.cpp, source/engine/1sp/1sp_vide.cpp, README.md; b5aede6; owner=Acceptance Backward. |
| F11 | VERIFYING | Ověřit Node/headless | Node Emscripten preset | Build a demo bez GPU závislosti; replay invariant. | [Node CI 46490099183](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46490099183): cadence level1/green3 PASS, 70/71 aktivních testů PASS; wide_level3 timeout 300 s. [Archiv 15413617450](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46490099183/artifacts/15413617450): LastTest.log bez výstupu timeoutu. Wrapper nyní streamuje stdout/stderr a zachovává všechny aserce i 300s limit; lokální CTest/Node fixture 6/6 očekávaných výsledků PASS (před/po), oba streamy při timeoutu zachovány. Node reprodukce Debug/Release vyžádána; příčina herního timeoutu neověřena. |
| F12 | DONE | Sestavit web | Web Emscripten preset | Úspěšný build a lokálně servírovaná stránka; žádný deployment. | [Build 46489888991](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46489888991) na 8938b91 PASS; artefakt 15410249011 SHA256 ověřen, lokální HTTP 7/7 souborů 200, WASM magic/MIME PASS. HEAD pouze test/docs změny. Chromium lokálně blokuje navigaci administrátorem; browser runtime F13–F14. |
| F13 | DONE | Ověřit JSPI | Reálný browser, existující smoke | CPU i strict GPU pokud podporováno; Ready, mise, restart, zoom/predikce v podporovaných režimech. | [CI 46508141370](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46508141370) df046653: JSPI 10/10 runtime scénářů PASS (CPU GL/SDL, strict GPU restart/death/context, replay/reload, zoom 125/150). Zoom artefakty [15421113442](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46508141370/artifacts/15421113442) a [15421393140](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46508141370/artifacts/15421393140): GPU submission 400x250/480x300, neuniformní 960x600, bez page/request errors. Web predikce gated. |
| F14 | DONE | Ověřit Asyncify | Reálný browser s ?asyncify | Stejná matice jako JSPI; jedna pacing cesta, bez zablokování. | [CI 46508141370](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46508141370) df046653: Asyncify 10/10 runtime scénářů PASS (CPU GL/SDL, strict GPU restart/death/context, replay/reload, zoom 125/150). Zoom artefakty [15422040923](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46508141370/artifacts/15422040923) a [15422265826](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46508141370/artifacts/15422265826): GPU submission 400x250/480x300, neuniformní 960x600, bez page/request errors. Web predikce gated. |
| F15 | VERIFYING | Ověřit desktop produkt | Dostupný desktop build | CPU/GPU start, input, fullscreen/resize a restart; nepodporované platformy výslovně BLOCKED. | Desktop CPU GL/SDL a strict GPU restart fixture; [standalone 46494270790](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46494270790) PASS na a50e1c6. CI 46494483354 odmítlo YAML; opravena duplicita, přesná kontrola diffu. Linux runtime, input/fullscreen/resize pending; Windows wide_level3 timeout viz H04. |

## G. Native CPU jako alternativní backend (P2, schválený rozsah)

Cíl: jeden společný Game/Smooth/Viewport a ff_render kontrakt, dva nativní rasterizační backendy. Z akademických důvodů zachovat Native CPU jako samostatně volitelný režim a referenci pro GPU. Reuse existujících parametrizovaných scénářů pro smooth, zoom, HUD, počasí, aiming, predikci, lifecycle a replay; porovnávat indexed/RGBA výstup při shodném stavu, fázi a projekci tam, kde je definována přesná parita. Samostatné fixtures pouze pro backend-specifické operace a prostředky. Měřit výkon obou backendů za shodných podmínek; shoda sama o sobě není důkaz správnosti.

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| G01 | TODO | Uzavřít GPU-first milestone | A–F | Všechny A–F DONE; rozhodnutí o aktivaci P2 již schváleno uživatelem, do splnění brány nezačínat. | — |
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
| H04 | TODO | Spustit závěrečnou regresní matici | Existující CI/presety, původní goldens | Výsledky všech dostupných jobs na jedné revizi; selhání nejsou skryta. | Otevřené ověření Windows wide_level3 timeout viz F15; nezaměňovat dílčí PASS za celý workflow. |
| H05 | TODO | Zopakovat finální gameplay matici | Legacy CPU / Native GPU / Native CPU, desktop a browser | Mise, restart, HUD, počasí, zoom, prediction, resize, cadence a replay ověřeny. | — |
| H06 | TODO | Uzavřít integraci | Tento checklist a merge_plan.md | Všechny kroky A–H DONE včetně Native CPU; žádné změny main/deployment. | — |

## Závěrečný report (vyplnit při H06)

- Akceptovaná revize:
- Hotové / odložené / blokované kroky:
- Výsledky desktop, Node, JSPI, Asyncify:
- Výsledky replay a parity:
- Výsledky výkonu:
- Známá omezení a schválené výjimky:
- Další krok:

Reference: [CPU donor](https://github.com/mrazmichal/firefight-smooth-mod/tree/6396392a4a5d0bf94e277a3ca3b03ee8bca44113), [přehled extrakce](merge_plan.md), [aktivní plán](docs/cpu-gpu-integration-merge-plan.md).
