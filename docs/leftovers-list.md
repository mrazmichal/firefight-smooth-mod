# Zbytky a přejmenování (větev `final`)

Stav: dokončeno na větvi `final` (3. 12. 2026). Původní seznam níže je historický návrh; položky a počty odkazů zachycují starší stav. Aktuální výsledek shrnuje tato sekce.

Počty u jmen jsou hrubé: počet výskytů slova v souboru (`grep -io`, včetně komentářů a testů).

## Hotovo (fáze 1 a renderer cleanup)

Commity `d4baea0` a oprava testu po něm. Čísla odkazují na sekce níže.

- 1.1–1.3: smazáno `weather_margins()`, `expanded` a mrtvé větve v `neutral.cpp` (`ex=Video::wide_extra`, `ey=0` přímo). Živá byla vždy větev `else`.
- 1.4: smazán `Myship::visual_phase()`, volá se `get_phase()`.
- 1.5 (= 6.7): deklarace `vd_sdl_begin/end_gameplay_redraw` jsou v `1sp.h`.
- 1.6, 1.7 (= 6.12): komentáře o zoomu přepsány; test `gpu_geometry_test.cpp` zůstává (testuje projekci).
- 1.8 (= 6.8): smazána volba `FF_PREDICTION_VALIDATION` (grep nic dalšího nenašel).
- 1.9: komentář v `1sp_visual_phase.h` bez odkazu na větve.
- 2.1–2.3 (= 6.3): smazána pole `sequence`, `texelWidth`, `lutRevision`.
- 6.1: `strict_indexed()` sloučeno do `native_indexed()`.

Další dokončené body: `CpuBackend` zůstává, protože `executeScreenCommand` jej volá pro CPU cíle; `exactOrigin` sjednocuje přesný počátek sprite i obdélníku; `groundLock` je volitelný pár kamery; stín ukládá 2D delta a byte offset se odvodí při GPU submitu. `keyedCopy` a `copyOrder` zůstávají oddělené, protože legacy keyed copy s průhledností < 0 se chová jinak než nekeyed řádkový memmove a snapshot copy. Renderer názvy byly sjednoceny na `scene`, `drawable`, `exact16`, `gpuOwns`; herní kreslení přesunuto za `Screen`.

## Souhrn

| Kategorie | Položek | Hlavní bod |
|---|---:|---|
| 1. Zbytky po zoomu, predikci a Native CPU | 10 | mrtvé větve `expanded` a `ey`, wrapper `visual_phase()` |
| 2. Příznaky v `Command` (nečtené, zdvojené, redundantní) | 11 | `logicalSpriteOrigin` / `logicalRectangleOrigin`, `shadowOffset` |
| 3. Názvy k přejmenování | 26 | „native“ a „physical“ (viz níže) |
| 4. Herní kód sahá do rendereru | 11 | `nativeOwns` v `neutral.cpp`, `world.cpp`, `smooth.cpp`, ruční `Command` |
| 5. Ověřit | 6 | viz sekce 5 |

Výskyty slov (`grep -ic`, všechny soubory daného adresáře):

| Adresář | „native“ | „physical“ |
|---|---:|---:|
| `source/engine/1sp` | 167 | 89 |
| `source/game` | 13 | 1 |
| `tests` | 188 | 45 |

---

## 1. Zbytky po zoomu, predikci a Native CPU

| # | Kde | Co je zbytek | Navrh |
|---|---|---|---|
| 1.1 | `source/game/neutral.cpp:7-11` | `weather_margins()` vrací vždy `ex=Video::wide_extra`, `ey=0`. Výstup `ey` je pořád nula. Volá se na 5 místech (711, 1161, 1214, 1357, 1605). | Smazat funkci, použít `Video::wide_extra` a `ey=0` přímo. |
| 1.2 | `source/game/neutral.cpp:712` a `721` (`Background::draw_object`) | `expanded = ex>Video::wide_extra || ey>0` je vždy `false`. Větev `if(expanded && …)` na 721 je mrtvá. | Smazat `expanded` a mrtvou větev. **ověřit**, co je ve větvi `else`. |
| 1.3 | `source/game/neutral.cpp:1358` a `1369` (`Snow::draw_snow`) | Stejný mrtvý `expanded` jako 1.2. | Smazat. |
| 1.4 | `source/game/my.cpp:1125-1128`, deklarace `my.h:408` | `Myship::visual_phase()` jen vrací `get_phase()`. Volá se 21× v `my.cpp`. | Smazat wrapper, volat `get_phase()`. |
| 1.5 | `source/game/game.cpp:5-6` | `extern void vd_sdl_begin_gameplay_redraw()` a `…end…` deklarované ručně v `.cpp`, definované v `source/engine/1sp/1sp_vdrv.cpp:341, 382`. | Deklarovat v hlavičce engine a includovat. |
| 1.6 | `source/game/world.cpp:69` | Komentář „zoom must not“. Zbytek po zoomu. | Přepsat komentář. |
| 1.7 | `tests/gpu_geometry_test.cpp:146-149` | Test a komentář „expanded world extent for zoom“. Test zoomu. | Přepsat nebo smazat test. **ověřit**, zda testuje něco, co se dál používá. |
| 1.8 | `source/CMakeLists.txt:124-130` | Volba `FF_PREDICTION_VALIDATION` („presentation=2 for prediction validation“). Predikce je pryč. V kódu jsem nenašel žádné čtení `presentation`. | Smazat volbu, definici a větev `FATAL_ERROR`. **ověřit** grepem `FF_PREDICTION_VALIDATION` v celém repu. |
| 1.9 | `source/engine/1sp/1sp_visual_phase.h:2` | Hlavička hlásí, že je „extracted from feature/subpixel-scrolling and R6“. Historie v komentáři. | Přepsat komentář bez odkazu na větve. |
| 1.10 | `source/engine/1sp/1sp_render.h:171` (`CpuBackend`) | Referenční CPU backend. Není to Native CPU, ale **ověřit**, zda ho kód ještě volá v běhu, nebo jen testy. | Ponechat jako referenci, nebo přesunout do testů. |

## 2. Příznaky v `Command` (`source/engine/1sp/1sp_render.h`)

| # | Pole | Nastavuje | Čte | Stav |
|---|---|---|---|---|
| 2.1 | `sequence` (131) | nikdo | nikdo | **nepoužito** (0 výskytů). Smazat. |
| 2.2 | `texelWidth` (116) | nikdo | nikdo | **nepoužito** (0 výskytů). Smazat. |
| 2.3 | `lutRevision` (129) | nikdo | nikdo | **nepoužito** (jen deklarace). Smazat. |
| 2.4 | `coordinates` / `Coordinates::parity` (111) | výchozí hodnota; `fractional16` nastavuje `1sp_gpu_backend.h:26, 231`, `apply_native_sprite_geometry` | `1sp_gpu_backend.h:17, 39, 62, 88, 130, 313, 433, 440, 479` | Funguje. Jména enumu zavádějí (2.4 v sekci 3). |
| 2.5 | `logicalSpriteOrigin` (120) | `1sp_scr1.cpp:127` | `1sp_gpu_backend.h:149, 151, 262` (vynuluje), `618` (log) | Zdvojuje se s 2.6: obě vlajky znamenají „přesný počátek v `logicalX16/Y16`“. Sloučit do jedné. |
| 2.6 | `logicalRectangleOrigin` (127) | `neutral.cpp:1173` | `1sp_gpu_backend.h:150, 151, 188, 191, 197` | Viz 2.5. |
| 2.7 | `logicalX16` / `logicalY16` (128) | `1sp_scr1.cpp:128`, `neutral.cpp:1174` | `1sp_gpu_backend.h:155, 198, 263, 619` | Sdílené pro sprite i obdélník. Viz 2.5. |
| 2.8 | `snapCamera`, `snapX16`, `snapY16` (124-125) | `1sp_scr1.cpp:129` (jen když `scr.snap_cam`) | `1sp_gpu_backend.h:163-164` | Používá se. Vlajka a souřadnice lze slít do jednoho `optional`. Vzniká jen s `fine_exact` (`1sp.h:255`). |
| 2.9 | `logicalShadow`, `logicalShadowDx/Dy` (137-138) | `1sp_scr1.cpp:142-144` | `1sp_gpu_backend.h:241-251, 620-621`; `tests/gpu_gl_test.cpp:887-904` | Používá se. Nastavuje se jen když zdroj aliasuje cíl. |
| 2.10 | `shadowOffset` (134) | `1sp_scr1.cpp:145` jako `dy*stride+dx`; backend ho nuluje na `254` | `1sp_gpu_backend.h:246, 333, 348, 622` | **Redundantní**: počítá se z `logicalShadowDx/Dy`, backend kontroluje rovnost (246). Ponechat jen dx/dy. |
| 2.11 | `nativeShadow`, `shadowDx`, `shadowDy` (141-142) | backend `1sp_gpu_backend.h:253` (výstup projekce) | `1sp_gpu_backend.h:18, 314, 336`; test `tests/gpu_gl_test.cpp:723` nastavuje je jako **vstup** | **Mísí vstup a výstup.** **ověřit**, jestli test nemá vstup jen pro simulaci projekce. |
| 2.12 | `cacheCopySource` (145) | `1sp_scr1.cpp:409` (z parametru `cache_source`, `392`) | `1sp_gpu_backend.h:500, 563`; test `1258` | Používá se. Opt-in, limit 8 MiB. |
| 2.13 | `keyedCopy` (143) + `copyOrder` (147) | `1sp_scr1.cpp:408-429` (vždy spolu) | `1sp_gpu_backend.h:545-547` | **ověřit** redundanci: `keyedCopy` a `copyOrder==legacyRows` se nastavují vždy spolu. |
| 2.14 | `nativeW`, `nativeH` (115) | `1sp_gpu_backend.h:27, 232, 316-318` a dál | 18 výskytů | Používá se. Název je zavádějící (viz sekce 3). |

Poznámka k 2.4: `1sp_render.h:118-119` píše, že „only the native adapter consumes“ `logicalSpriteOrigin`. Komentář je zastaralý, dokud se to nesjednotí.

## 3. Názvy k přejmenování

Navrhuji nová jména. Michal rozhodne.

**Proč „native“ a „physical“ mění smysl:** „native“ se používá pro GPU scénu v jejím vlastním rozlišení, ne pro „nativní CPU“. „physical“ značí pixely okna, ale v kódu se čte jako „fyzická hodnota ve světě“. Navrhuji `scene` (GPU scéna) a `drawable` (pixely, které se kreslí).

| # | Současný název | Kde (výskytů) | Navržený název | Důvod |
|---|---|---|---|---|
| 3.1 | `Coordinates::parity` | `1sp_render.h:103` a všude (~40) | `Coordinates::legacy` | „parity“ nic neříká; jde o celočíselnou mřížku stock pixelů. |
| 3.2 | `Coordinates::fractional16` | `1sp_render.h`, `1sp_gpu_backend.h` | `Coordinates::exact16` | Popisuje přesnou souřadnici 16.16. |
| 3.3 | `Role::visual` (a `Role::cpu`) | `1sp_render.h:13, 36`, ~41× celkem | `Role::gpu` | „visual“ znamená GPU-owned. |
| 3.4 | `NativeCommandBackend` | `1sp_gpu_backend.h:581`, `1sp_vdrv.cpp` (2×), `tests/gpu_gl_test.cpp` (4×) | `SceneCommandBackend` | Backend nad GPU scénou. |
| 3.5 | `native_root`, `native_backend`, `native_indexed()`, `refresh_native_target()` | `1sp_vdrv.cpp:78-81, 114-326` (~25×) | `scene_root`, `scene_backend`, `scene_indexed()`, `refresh_scene_target()` | Stejný důvod jako 3.4. |
| 3.6 | `native_extent` | `1sp_viewport.h` (7×) | `scene_extent` | Totéž. |
| 3.7 | `ScopedRenderTarget::nativeOwns(view)` | `1sp_render.h:289`, `neutral.cpp` (4×), `world.cpp`, `smooth.cpp` (2×), `1sp_scr1.cpp:89` | `ScopedRenderTarget::sceneOwns(view)` | Jméno, co vlastní. Viz 3.8. |
| 3.8 | `ScopedRenderTarget::owns(view)` | `1sp_render.h:292`, `1sp_scr1.cpp:121, 241, 269, 291` | `ownsCpu(view)` nebo podle **ověřit** významu | Dvojice s 3.7 je nejasná. |
| 3.9 | `NativeQuad`, `NativeSpriteGeometry`, `native_sprite_geometry`, `apply_native_sprite_geometry` | `1sp_gpu_geometry.h`, `1sp_viewport.h`, `1sp_gpu_backend.h`, testy | `SceneQuad`, `SceneSpriteGeometry`, `apply_scene_sprite_geometry` | Stejný důvod. |
| 3.10 | `project_native_legacy_command`, `project_native_rectangle`, `project_native_copy`, `project_native_sampled_effect` | `1sp_gpu_backend.h`, testy (~25×) | `projectLegacyCommand`, `projectRectangle`, `projectCopy`, `projectSampledEffect` | „native“ je nadbytečné; jde o projekci. |
| 3.11 | `physical_*` (20×), `physicalClip`, `physicalQuad` | `1sp_gpu_backend.h` | `drawable_*`, `drawableClip`, `drawableQuad` | „physical“ je špatně; jde o pixely okna. |
| 3.12 | `physical` (pole/parametr) | `1sp_render.h` (17×), `1sp_gpu_geometry.h` (6×), `1sp_viewport.h` (2×), testy | `drawable` | Totéž. |
| 3.13 | `nativeW`, `nativeH` | `1sp_render.h:115`, `1sp_gpu_backend.h` (15× každé) | `drawW`, `drawH` | Jsou to rozměry v pixelech okna. |
| 3.14 | `nativeShadow`, `shadowDx`, `shadowDy` | `1sp_render.h:141-142`, `1sp_gpu_backend.h:253` | `shadowDrawable` (bool), `shadowDx`, `shadowDy` | Překlad v drawable pixelech. |
| 3.15 | `logicalSpriteOrigin`, `logicalRectangleOrigin` | `1sp_render.h:120, 127`, `1sp_gpu_backend.h` | sloučit do `exactOrigin` | Viz 2.5. „logical“ je zavádějící; jde o přesný počátek. |
| 3.16 | `logicalX16`, `logicalY16` | `1sp_render.h:128` | `exactX16`, `exactY16` | Viz 2.7. |
| 3.17 | `logicalShadow`, `logicalShadowDx`, `logicalShadowDy` | `1sp_render.h:137-138` | `legacyShadow`, `legacyShadowDx`, `legacyShadowDy` | Překlad v stock pixelech; „logical“ je špatně. |
| 3.18 | `snapCamera`, `snapX16`, `snapY16` | `1sp_render.h:124-125`, `1sp.h:225-227` | `groundLock`, `groundX16`, `groundY16` | Ground-lock je pojem v komentářích. |
| 3.19 | `snap_cam`, `snap_x16`, `snap_y16` (Screen) | `1sp.h:226-227`, `1sp_scr1.cpp` (9×), `smooth.cpp` | `ground_lock`, `ground_x16`, `ground_y16` | Totéž. |
| 3.20 | `Screen::set_fine_exact(…)` | `1sp.h:254`, `1sp_scr1.cpp:477`, `smooth.cpp:520, 539`, `world.cpp:106`, `neutral.cpp:684, 873, …` (8×) | `set_fine16(…)` | Přesnost je ve 16.16. |
| 3.21 | `Screen::set_snap_camera(…)` | `1sp.h:255`, `smooth.cpp:523, 542`, `world.cpp:108` | `set_ground_lock(…)` | Viz 3.18. |
| 3.22 | `1sp_visual_phase.h` (a `ff_render::…` z něj) | `gpu_backend.h:3`, `1sp_scr1.cpp:4`, `smooth.cpp:6`, `neutral.cpp:1` | `1sp_exact_math.h` | Soubor je matematika přesných posunů, ne „visual phase“. |
| 3.23 | `visual_offsets`, `VisualOffset` | `neutral.h:371`, `neutral.cpp:1503-1593` (~12×) | `cloud_offsets`, `CloudOffset` | Jsou to posuny mraků, ne „vizuální“ obecně. |
| 3.24 | `vd_gl_scene_native_shcopy` | `1sp_gpu_backend.h:334` | `vd_gl_scene_shcopy_spans` | Jiné `shcopy_rle` nese „native“ jen navíc. |
| 3.25 | Testy `native_*_commands` (~20 funkcí) | `tests/gpu_gl_test.cpp` | `scene_*_commands` | Stejný důvod jako 3.4. |
| 3.26 | Komentáře „native adapter“, „native terrain emitter“, „native periodic anchor“, „native projection“ | `1sp_render.h:118`, `1sp_visual_phase.h:37` a jinde | „scene“ nebo podle obsahu | Dokumentace musí sedět s novými jmény. |

## 4. Herní kód sahá do rendereru

Herní kód se rozhoduje podle backendu (`nativeOwns`), volá vlastní `Command` nebo nastavuje interní pole. Cílem je, aby rozhodování žilo v engine (`Screen`).

| # | Kde | Co dělá | Navrh |
|---|---|---|---|
| 4.1 | `source/game/game.cpp:5-6, 489-490` | Volá `vd_sdl_begin/end_gameplay_redraw` přímo z hry, RAII ve hře. | Přesunout do `Screen` / `Video` (engine). |
| 4.2 | `source/game/neutral.cpp:675-685` (`Background::set_visual_origin`) | `nativeOwns` + `set_fine_exact` + `set_snap_camera` (684). | Jedna metoda v `Screen`, která sama rozhodne. |
| 4.3 | `source/game/neutral.cpp:865-873` | Větev `nativeOwns`, `wrap_fixed_anchor` (871-872). | Přesunout výpočet do engine. |
| 4.4 | `source/game/neutral.cpp:1163-1192` (`draw_weather_wide`) | Ručně staví `ff_render::Command` (`rectangle`), nastavuje `logicalRectangleOrigin` a `logicalX16` (1173-1174), volá `executeScreenCommand` (1179). | Funkce v engine „exact rectangle“. |
| 4.5 | `source/game/neutral.cpp:1190-1193` | `weather_repeats` s `-ex`, `Mp::SX+ex` (zbytek po zoomu) | Přepsat na `wide_extra`. |
| 4.6 | `source/game/neutral.cpp:1595-1611` | Větev `nativeOwns` v kreslení mraků, `weather_repeats` s `overscan` (1610-1611). | Přesunout do engine. |
| 4.7 | `source/game/neutral.cpp:1357-1369` | `expanded` (viz 1.3). | Smazat. |
| 4.8 | `source/game/world.cpp:99-108` | `nativeOwns` + `set_fine_exact` + `set_snap_camera`. | Jen `screen.set_fine(…)`, engine rozhodne. |
| 4.9 | `source/game/smooth.cpp:394-398` | Výpočty `terrain_origin_fixed`, `exact_plane_camera` v herním kódu. | Přesunout do engine. |
| 4.10 | `source/game/smooth.cpp:517-541` | Dvě větve `nativeOwns` (obj. posuny). | Jediná cesta přes `Screen`. |
| 4.11 | `source/game/smooth.cpp:6` | `#include <1sp_visual_phase.h>` ve hře. | Po 3.22 přejmenovat, nebo include přesunout do engine. |

Obecná poznámka: herní kód má dvě cesty kreslení (`nativeOwns` ano/ne). Ta druhá je stock. Po sjednocení na GPU zůstane jedna cesta, kterou ovládá `Screen`.

## 5. Ověřit

| # | Co | Proč |
|---|---|---|
| 5.1 | Větev `else` u `expanded` (`neutral.cpp:721`, `1369`) | Před smazáním mrtvé větve potvrdit, že `else` je celá stará cesta. |
| 5.2 | `ScopedRenderTarget::owns` vs `nativeOwns` (3.7, 3.8) | Význam dvojice není z názvů jasný. |
| 5.3 | `nativeShadow`/`shadowDx`/`shadowDy` jako vstup v testu (2.11) | Test nastavuje výstupní pole jako vstup; zkontrolovat, že jde o záměr. |
| 5.4 | `keyedCopy` vs `copyOrder` (2.13) | Zjistit, zda jedno pole stačí. |
| 5.5 | `CpuBackend` a jeho použití v běhu (1.10) | Zda zůstává jen jako reference pro testy. |
| 5.6 | `FF_PREDICTION_VALIDATION` a `presentation=` (1.8) | Ověřit grepem v celém repu, včetně `tools/` a `tests/`. |

Nezkontroloval jsem všechna pole `Command` (`asset`, `definition`, `lut`, `mode`, `phase`, `artworkType`) do hloubky. Jen tři výše mají 0 čtení.

## 6. Další snadné opravy

Odhad velikosti: S = pár řádků, M = jedna funkce nebo soubor, L = více souborů. Riziko: nízké = jen čtení/mazání mrtvého kódu, střední = mění cestu kreslení, vysoké = mění simulaci nebo determinismus. Nic z toho není provedeno, kód se zatím nemění.

| # | Kde | Co opravit | Velikost | Riziko |
|---|---|---|---|---|
| 6.1 | `source/engine/1sp/1sp_vdrv.cpp:81-82` | `native_indexed()` a `strict_indexed()` vracejí totéž (`gpu_scene`). Sloučit do jedné funkce. | S | nízké |
| 6.2 | `source/engine/1sp/1sp_render.h:171-199` a `1sp_render.h:145` (`CpuBackend`) | Mrtvá CPU větev, pokud běh ji nevolá. **ověřit** (1.10). | M | střední |
| 6.3 | `source/engine/1sp/1sp_render.h` `Command` | Mrtvá pole `sequence`, `texelWidth`, `lutRevision` (2.1-2.3). | S | nízké |
| 6.4 | `source/engine/1sp/1sp_scr1.cpp` a `1sp_gpu_backend.h` | Zdvojené `logicalSpriteOrigin` / `logicalRectangleOrigin` a `shadowOffset` (2.5, 2.10). | M | střední |
| 6.5 | `source/game/neutral.cpp` (`expanded`, `weather_margins`) | Mrtvé větve a volání (1.1-1.3). | S | nízké |
| 6.6 | `source/game/my.cpp` `Myship::visual_phase()` | Wrapper 21 volání, nahradit `get_phase()` (1.4). | S | nízké |
| 6.7 | `source/game/game.cpp:5-6` | `extern` deklarace v `.cpp` (1.5). | S | nízké |
| 6.8 | `source/CMakeLists.txt:124-130` | Volba `FF_PREDICTION_VALIDATION` (1.8). | S | nízké |
| 6.9 | `source/game/neutral.cpp:1163-1192`, `source/game/world.cpp:99-108`, `smooth.cpp:517-541`, `neutral.cpp:675-685, 865-873, 1595-1611` | Herní kód přímo rozhoduje podle `nativeOwns` a staví `Command` (sekce 4). Přesunout do `Screen`. | L | vysoké: mění cestu kreslení i časování, nutné porovnat golden hashe a demo testy |
| 6.10 | `source/game/smooth.cpp:394-398` a `1sp_visual_phase.h` výpočty | Fixed-point výpočty v herním kódu (4.9). | M | střední: determinismus výpočtu kamery |
| 6.11 | Přejmenování (sekce 3) | Čistě jmenné změny. Dělat v jednom commitu, bez sémantiky. | L | nízké, ale rozsáhlé diffy |
| 6.12 | `tests/gpu_geometry_test.cpp:146-149` a komentáře „zoom“ (1.6, 1.7) | Zrušit zoomové testy a komentáře. | S | nízké |

Doporučené pořadí: nejdřív 6.1, 6.3, 6.5-6.8, 6.12 (nízké riziko, malé diffy), potom 6.4 a 6.2 po ověření v sekci 5, teprve nakonec 6.9-6.11, každé v samostatném commitu s golden testy (`golden_title`, `demo_*`, `golden_*`).
