# Integrace cpuIntegration do cpuGpuIntegrationMerge

## 1. Cíl a výchozí stav

Pokračovat ve vývoji výhradně na cpuGpuIntegrationMerge, zachovat dosavadní GPU implementaci a využít veškeré přínosné změny z CPU větve. Neměnit main ani zdrojovou větev.

Audit 2026-11-30:
- CPU donor: 6396392 (160 vlastních commitů).
- Cílová větev: 0a84c36 (140 vlastních commitů).
- Společný předek: df3491aa78289d7e94566373f70f447635e88ffe.

Nepoužívat slepý merge ani hromadný cherry-pick. Přenášet ucelené funkční celky podle přímého sémantického porovnání. Zachovat existující [integrační plán](docs/cpu-gpu-integration-merge-plan.md); tento dokument doplňuje mapu extrakce a doporučený backlog.

## 2. Přehled rozhodnutí

| Funkcionalita | Rozhodnutí | Priorita |
|---|---|---|
| Aktivní predikce lodi, směru a kamery | Přenést | P1 |
| Neinvazivní čtení vstupů | Přenést | P1 |
| Subpixelová interpolace a geometrie | Sloučit | P0 |
| Zoom, HUD, zaměřování | Sloučit | P1 |
| Déšť, sníh, mlha, mraky | Sloučit | P1 |
| Restart mise po smrti | Sloučit | P0 |
| RLE/FLC | Již zčásti identické, ověřit okolní kód | P0 |
| Native CPU renderer | Zachovat a dokončit v samostatné etapě | P2 |
| Fractional CPU rasterizace | Referenční implementace i budoucí backend | P0/P2 |
| Frame time a simulation trace | Doplnit chybějící části | P1 |
| Testy a browser diagnostika | Selektivně sloučit | P1 |
| CPU-only Pages deployment | Nepřenášet přímo | — |
| Deaktivace GPU | Nepřenášet | — |

## 3. Aktivní predikce

Nejvýznamnější chybějící herní funkcionalita, potvrzená porovnáním smooth.cpp a my.cpp.

| Soubor | Co převzít |
|---|---|
| source/game/my.cpp | VisualMotion, Myship::predict_visual(), Myship::visual_phase(), vizuální fáze všech relevantních spritů a stínů |
| source/game/my.h | Deklarace predikce a vizuální fáze |
| source/game/smooth.cpp | Forecast, predikce kamery a směru, eligibility, reset, statistika odchylek |
| source/game/smooth.h | Rozhraní predikce |
| source/engine/1ee/1ee.h | Rozhraní pro aktuální vstup |
| source/engine/1ee/1ee_kbrd.cpp | Neinvazivní čtení klávesnice |
| source/engine/1ee/1ee_mous.cpp | Čtení myši při zachování GPU transformace |
| source/engine/1ee/1ee_virt.cpp | Virtuální vstupy |

Commity: f1b3a9c, 3d60117, 91d54c5, 3b684ee, 8ce12c9, 2edd068.

Predikce musí být společná pro CPU i GPU, maximálně jeden původní tick, pouze nad odděleným vizuálním stavem. Zachovat interpolaci jako fallback, neměnit fyziku, RNG, kolize, síťové vstupy ani dema. Reset při restartu a diskontinuitě; nepoužívat v nepodporovaných režimech. CPU má validated_prediction=false, pouhé přepnutí konstanty nestačí.

## 4. Již přítomné změny

Přímo ověřená identita Git blob SHA mezi analyzovanými revizemi:
- source/engine/1sp/1sp_flic.cpp
- source/engine/1sp/1sp_flic_decode.h
- source/engine/1sp/1sp_gpu_rle.h
- source/engine/1sp/1sp_lreb.cpp
- tests/frame_trace.py

Tyto soubory nepřenášet znovu. FLC, bounded RLE a metadata bloků již existují. Naopak 1sp_viewport.h, 1sp_visual_phase.h, view.cpp a world.cpp se liší a vyžadují sémantické porovnání.

## 5. Native CPU renderer

| Soubor (source/engine/1sp, pokud není uvedeno jinak) | Přínos |
|---|---|
| 1sp_native_cpu.h | NativeCpuTarget, NativeCpuSession; 379 nových řádků |
| 1sp_render.h | Fractional16, pixel-center sampling, stíny, LUT, kopírování |
| 1sp_scr1.cpp | Subpixelové sprity a primitiva |
| 1sp_scr2.cpp | Přístup k pixelům a snímání obrazovky |
| 1sp_vdrv.cpp | Framebuffer lifecycle, resize, prezentace |
| 1sp_gl.cpp | GL prezentace fyzického CPU framebufferu |
| source/game/game.cpp | Napojení do renderovacího cyklu |
| tests/render_surface_test.cpp | 823 nových řádků testů oproti předkovi |

Využít přesná pravidla středu pixelu, 16.16 souřadnice, záporné souřadnice, clipping, vnořené viewporty, ordered LUT/shadow/copy, rozlišení coverage a indexu nula, ochranu před stale framebufferem a testy nestandardních rozlišení.

Cílová architektura: společná Game + Smooth + Viewport → společné ff_render příkazy → Legacy CPU / Native CPU / Native GPU → paleta a prezentace. Žádný paralelní command stream. GPU zůstává prioritou; native CPU zachovat jako alternativní backend a referenci správnosti. CPU validated_native_mission=false: jde o rozpracovanou implementaci, nikoli akceptovaný renderer.

## 6. Zoom, HUD, prostředí a geometrie

| Oblast | Soubory | Požadovaný výsledek |
|---|---|---|
| Kamera a parallax | smooth.cpp, 1sp_visual_phase.h | Nezávislé zlomkové fáze vrstev |
| Projekce | 1sp_viewport.h, 1sp_gpu_geometry.h | Jednotná transformace pro oba renderery i vstup |
| Zoom | game.cpp, world.cpp, 1sp_vdrv.cpp | Větší viditelný svět bez změny simulace |
| HUD | my.cpp, view.cpp, game.cpp | Vycentrovaný HUD se správnou velikostí |
| Počasí | neutral.cpp, neutral.h | Déšť a sníh přes celý widescreen a zoom-out |
| Pozadí | neutral.cpp, 1sp_lev.cpp | Plynulé pozadí, mlha, mraky |
| Myš | 1ee_mous.cpp, 1ee_mouse_geometry.h | Zaměřování podle skutečné projekce |

CPU draw_native_weather() obsahuje zlomkové částice a ošetření švů periodického pole; převzít chování, nikoli CPU-specific dispatch do GPU. Zachovat hustotu, RNG a simulaci. Při zoomu 150 % má HUD přibližně 2/3 původní lineární velikosti, nezávisle na kameře. Menu/fade mají původní projekci. Zoom musí být použitelný v běžné hře, nejen v replay testu. Vyhnout se dvojímu aplikování residual nebo Screen::k.

## 7. Restart a stabilita

Porovnat world.cpp (restart a invalidace), view.cpp (borrowed reference), smooth.cpp (snapshoty), game.cpp (první skutečný frame nové mise), 1sp_vdrv.cpp (obnova prezentace).

CPU native_frame_submitted dokládá skutečné odeslání snímku, nejen návrat z copy2vga. Převzít potřebné lifecycle safeguards, ale nekopírovat CPU framebuffer recovery do GPU, kde je autoritativní obraz v GPU prostředcích. Ověřit smrt, restart, pause/menu, resize, context recovery a přechody mezi misemi. CPU oprava černé obrazovky je kandidátní, nikoli prokázaná.

Commity: 3557928, 56b0f7e, 5e78b45, a62716b.

## 8. Testy a diagnostika

| Soubor | Rozhodnutí |
|---|---|
| tests/render_surface_test.cpp | Převzít relevantní nové fixtures |
| tests/check_simulation_trace.cmake | Přidat nebo sjednotit s GPU cadence testem |
| tests/gpu_geometry_test.cpp | Doplnit chybějící geometrické případy |
| tests/gpu_rle_test.cpp | Ověřit shodu |
| tests/flic_decode_test.cpp | Existuje na obou stranách |
| tests/frame_trace.py | Identický |
| tests/frame_trace_test.py | Ověřit shodu |
| tests/renderer_smoke.py | Sloučit CPU a GPU scénáře |
| tests/renderer_smoke_test.py | Sloučit nové případy |

Doplnit chybějící producenty v smooth.cpp a game.cpp: frame interval, skutečná frekvence, čas simulace/konverze/prezentace, odchylka predikce, tick a RNG trace, restart trace.

Adaptovat .github/workflows/cpu-browser-diagnostics.yml a cpu-renderer-fixtures.yml do existující CI, registrovat testy v source/CMakeLists.txt bez ztráty GPU testů. Nepřenášet CPU-only pages.yml ani neměnit deployment bez explicitního souhlasu. Node není náhradou skutečného browser testu.

## 9. Zachovat GPU práci

Zachovat 1sp_gpu_backend.h, 1sp_gpu_atlas.h, 1sp_gpu_batch.h, 1sp_gpu_cache.h, 1sp_gpu_effects.h, 1sp_gpu_geometry.h, 1sp_gpu_terrain_math.h, 1sp_renderer_config.h, 1sp_gl.cpp/.h, 1ee_mouse_geometry.h, 1ss.cpp/.h, web/pre.js a stávající GPU CI. Nepřepisovat společné 1sp_vdrv.cpp, 1sp_render.h, game.cpp ani smooth.cpp kompletní CPU verzí. Zachovat strict GPU, generation/cache invalidation, ordered batching, atlas, existující browser pacing a CPU headless.

## 10. Implementační backlog

Tato kapitola je strategický přehled, nikoli druhý checklist. Živý stav a detailní pořadí jsou výhradně v [implementation_plan.md](implementation_plan.md). Pracovní protokol stanovuje [AGENTS.md](AGENTS.md): sekvenční implementace, neblokující CI, cílené a seskupené ověřování bez povinného testu pro každý krok. Hlavním cílem je dokončit použitelný merge; podezřelé testy posuzovat podle kontraktu hry, ne automaticky podle barvy CI.

### 1. Společný základ (P0)
- [ ] Dokončit porovnání blobů společných souborů.
- [ ] Přenést chybějící přenositelnostní a bezpečnostní opravy.
- [ ] Ověřit sestavení CPU i GPU varianty.

### 2. Stabilita a restart (P0)
- [ ] Sloučit invalidaci View a Smooth.
- [ ] Doplnit chybějící restart a presentation safeguards.
- [ ] Ověřit smrt hráče, restart a přechody mezi misemi.

### 3. Společná subpixelová geometrie (P0)
- [ ] Sjednotit viewport a visual phase.
- [ ] Převzít chybějící fractional sampling pravidla.
- [ ] Ověřit terén, sprity, kameru a parallax v nativním GPU rozlišení a nezávislé FPS.

### 4. Zoom, HUD a prostředí (P1)
- [ ] Dokončit existující GPU zoom.
- [ ] Převzít chybějící HUD a weather semantiku.
- [ ] Ověřit zaměřování, widescreen a zoom 100–150 %.

### 5. Aktivní predikce (P1)
- [ ] Přenést neinvazivní čtení vstupů.
- [ ] Integrovat Myship::predict_visual.
- [ ] Integrovat forecast kamery a směru do Smooth.
- [ ] Zprovoznit volitelnou predikci a ověřit determinismus.

### 6. Diagnostika a testy (P1)
- [ ] Sjednotit frame trace a simulation trace.
- [ ] Sloučit renderer smoke testy.
- [ ] Ověřit desktop, JSPI a Asyncify.

### 7. Native CPU backend (P2)
- [ ] Převzít NativeCpuTarget a NativeCpuSession.
- [ ] Rozšířit společný command API bez rozbití GPU.
- [ ] Dokončit CPU lifecycle a prezentaci.
- [ ] Ověřit CPU/GPU vizuální paritu.

### 8. Konsolidace (P2)
- [ ] Odstranit prokazatelně duplicitní implementace.
- [ ] Sjednotit dokumentaci a konfiguraci.
- [ ] Provést závěrečné regresní testy.

## 11. Akceptační kritéria

| Požadavek | Kritérium |
|---|---|
| Simulace | Původní tick 33 ms a determinismus |
| FPS | Nezávislé na simulaci |
| Subpixel | Plynulé jednotlivé objekty a vrstvy |
| GPU | Skutečné nativní rozlišení, bez skrytého CPU fallbacku |
| CPU | Funkční kompatibilní renderer |
| Native CPU | Zachovaný a následně dokončený alternativní backend |
| Predikce | Funkční volitelný režim |
| Zoom | Běžné hraní, nikoli pouze test |
| HUD | Správné škálování a vycentrování |
| Počasí | Celý viditelný svět |
| Restart | Bez černé obrazovky |
| Web | JSPI i Asyncify |
| Dema | Bez regresí a desynchronizace |

## 12. Rozsah auditu a reference

Porovnány obě větve, seznamy změněných souborů, integrační plány a vybrané klíčové zdrojové soubory. Nejde o kompletní audit každého řádku 160 CPU commitů. Build ani gameplay nebyly spuštěny. Priority a pořadí jsou doporučení; zejména native CPU je navrhovaná samostatná etapa oproti původnímu GPU-first plánu. Před implementací ověřit každý relevantní rozdíl a evidovat převzato / již přítomno / odloženo / zamítnuto s důvodem. Neměnit goldens za účelem zakrytí regresí.

- [CPU → GPU porovnání](https://github.com/mrazmichal/firefight-smooth-mod/compare/cpuGpuIntegrationMerge...cpuIntegration)
- [GPU → CPU porovnání](https://github.com/mrazmichal/firefight-smooth-mod/compare/cpuIntegration...cpuGpuIntegrationMerge)
- [CPU plán](https://github.com/mrazmichal/firefight-smooth-mod/blob/6396392/docs/cpu-integration-plan.md)
- [CPU zdrojová revize](https://github.com/mrazmichal/firefight-smooth-mod/tree/6396392a4a5d0bf94e277a3ca3b03ee8bca44113)
- [Auditovaná cílová revize](https://github.com/mrazmichal/firefight-smooth-mod/tree/0a84c3697dd2cbd57d7a4a48411c79557ebcec37)

## Current execution policy

AGENTS.md and the live ledger govern scheduling: independent Native CPU slices may proceed alongside A–F acceptance when actual dependencies exist. Prefer compatible coherent donor components and focused adapters, never wholesale merge. All original acceptance criteria remain mandatory for final integrated approval.

## 13. H01 donor inventory baseline

Pinned donor `6396392a4a5d0bf94e277a3ca3b03ee8bca44113`, common ancestor `df3491aa78289d7e94566373f70f447635e88ffe`, integration snapshot `11f3e1bdb51347830853a1da59c302a3704897d8`. Complete recursive Git trees (not truncated). All 51 donor-changed paths are listed; blob identity is exact, other entries are review queues or existing policy decisions, not semantic acceptance. Recheck against final integration HEAD before closing H01.

| Path | Disposition / next review |
|---|---|
| `.github/workflows/ci.yml` | Test/CI semantic review pending (§8) |
| `.github/workflows/cpu-browser-diagnostics.yml` | Test/CI semantic review pending (§8) |
| `.github/workflows/cpu-renderer-fixtures.yml` | Test/CI semantic review pending (§8) |
| `.github/workflows/pages.yml` | Do not import CPU-only deployment (§8) |
| `AGENTS.md` | Integration-specific documentation; H03 |
| `docs/README.md` | Integration-specific documentation; H03 |
| `docs/cpu-integration-plan.md` | Historical donor reference (§12); no competing plan |
| `source/CMakeLists.txt` | Test/CI semantic review pending (§8) |
| `source/engine/1ee/1ee.h` | Input/prediction semantic review pending (§3) |
| `source/engine/1ee/1ee_kbrd.cpp` | Input/prediction semantic review pending (§3) |
| `source/engine/1ee/1ee_mous.cpp` | Input/prediction semantic review pending (§3) |
| `source/engine/1ee/1ee_virt.cpp` | Input/prediction semantic review pending (§3) |
| `source/engine/1sp/1sp.h` | Engine/render semantic review pending (§4–5) |
| `source/engine/1sp/1sp_flic.cpp` | Engine/render semantic review pending (§4–5) |
| `source/engine/1sp/1sp_flic_decode.h` | Identical to donor (blob) |
| `source/engine/1sp/1sp_gl.cpp` | Engine/render semantic review pending (§4–5) |
| `source/engine/1sp/1sp_gl.h` | Engine/render semantic review pending (§4–5) |
| `source/engine/1sp/1sp_gpu_geometry.h` | Engine/render semantic review pending (§4–5) |
| `source/engine/1sp/1sp_gpu_rle.h` | Identical to donor (blob) |
| `source/engine/1sp/1sp_lev.cpp` | Engine/render semantic review pending (§4–5) |
| `source/engine/1sp/1sp_lreb.cpp` | Identical to donor (blob) |
| `source/engine/1sp/1sp_native_cpu.h` | Donor retained with integration adapters; full line diff reviewed at `a153674`: CPU-local fractional fields, logical shadow metadata, explicit physical authority, world margins, sample bounds and failed-frame invalidation. No donor method removed; runtime G14/G16/G18 pending. |
| `source/engine/1sp/1sp_render.h` | Full donor diff reviewed at `50f34e8`: fractional CPU raster, copy/LUT, ordered shadow and scoped authority retained with separate CPU geometry and stronger physical alias checks; GPU root substitution retained. Donor HalfHudScope/hud_scale=50 diagnostic is not exposed by integration (D09 uses inverse zoom); unused backend half-HUD hooks and projection branch removed in H02 cleanup; inverse zoom path unchanged. GPU sampling/capture defaults differ intentionally from Native CPU dispatch; runtime G09/G10/G16 pending. |
| `source/engine/1sp/1sp_scr1.cpp` | Full donor diff reviewed at `8d6a5b6`: Native CPU exact sprite/rectangle geometry and typed shadow displacement adapted to shared command fields; GPU exact projection, visual offsets and pixel views retained. Donor standalone unbound fractional path is not copied (integration uses bound Native CPU only); GPU sprite checkpoint retained. Runtime G15/G16 parity pending. |
| `source/engine/1sp/1sp_scr2.cpp` | Full donor diff reviewed at `560dd95`: physical screenshot dimensions, capture and size validation retained; typed glyph dispatch uses shared scope ownership for CPU and GPU. Only local variable naming and formatting differ. Runtime screenshot acceptance pending. |
| `source/engine/1sp/1sp_vdrv.cpp` | Engine/render semantic review pending (§4–5) |
| `source/engine/1sp/1sp_vide.cpp` | Engine/render semantic review pending (§4–5) |
| `source/engine/1sp/1sp_viewport.h` | Engine/render semantic review pending (§4–5) |
| `source/engine/1sp/1sp_visual_phase.h` | Engine/render semantic review pending (§4–5) |
| `source/game/game.cpp` | Gameplay semantic review pending (§6–7) |
| `source/game/gman.cpp` | Gameplay semantic review pending (§6–7) |
| `source/game/main.cpp` | Gameplay semantic review pending (§6–7) |
| `source/game/my.cpp` | Input/prediction semantic review pending (§3) |
| `source/game/my.h` | Identical to donor (blob) |
| `source/game/neutral.cpp` | Gameplay semantic review pending (§6–7) |
| `source/game/neutral.h` | Gameplay semantic review pending (§6–7) |
| `source/game/smooth.cpp` | Input/prediction semantic review pending (§3) |
| `source/game/smooth.h` | Input/prediction semantic review pending (§3) |
| `source/game/view.cpp` | Gameplay semantic review pending (§6–7) |
| `source/game/view.h` | Gameplay semantic review pending (§6–7) |
| `source/game/world.cpp` | Gameplay semantic review pending (§6–7) |
| `source/game/world.h` | Gameplay semantic review pending (§6–7) |
| `tests/check_simulation_trace.cmake` | Test/CI semantic review pending (§8) |
| `tests/flic_decode_test.cpp` | Identical to donor (blob) |
| `tests/frame_trace.py` | Test/CI semantic review pending (§8) |
| `tests/frame_trace_test.py` | Test/CI semantic review pending (§8) |
| `tests/gpu_geometry_test.cpp` | Test/CI semantic review pending (§8) |
| `tests/gpu_rle_test.cpp` | Identical to donor (blob) |
| `tests/render_surface_test.cpp` | Test/CI semantic review pending (§8) |
| `tests/renderer_smoke.py` | Test/CI semantic review pending (§8) |
| `tests/renderer_smoke_test.py` | Test/CI semantic review pending (§8) |
