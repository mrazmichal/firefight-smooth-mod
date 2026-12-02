# Detailní implementační plán CPU → CPU/GPU

Živý pracovní checklist pro větev `cpuGpuIntegrationMerge`. Navazuje na [merge_plan.md](merge_plan.md) a rozepisuje [aktivní integrační plán](docs/cpu-gpu-integration-merge-plan.md) do malých ověřitelných kroků. Donor je fixován na `6396392`, auditovaný recipient `0a84c36`, společný předek `df3491a`. Vytvořeno 2026-11-30.

## Aktuální stav

- Stav každého ID je v řádku jeho sekce; hotové řádky (DONE) jsou v [docs/ledger-archive.md](docs/ledger-archive.md). Souhrny ani procenta se v ledgeru nepočítají ručně.
- Obě role začínají lokálním desktop buildem a akceptací A–F ve hře; Native CPU zůstává součástí integrace po G01.

## Pravidla práce a aktualizace

1. Číst AGENTS.md a instrukce role; z ledgeru souhrn a relevantní ID. Technické plány podle potřeby. Pracovat pouze na cílové větvi; koordinace podle AGENTS.md.
2. Obě role vybírají bezpečný funkční celek v A–F podle závislostí a AGENTS.md; při blokované části pokračují nezávislou prací.
3. Před změnou porovnat aktuální implementaci s donorem. Pokud již splňuje kritéria, nepsat duplicitní kód; doložit a označit DONE.
4. Stav: TODO = nezačato; IN_PROGRESS = rozpracováno; IMPLEMENTED = kód existuje, akceptace ještě neprošla; VERIFYING = ověřování bylo zadáno a čeká na výsledek; DONE = splněné kritérium a skutečný důkaz; BLOCKED = konkrétní překážka; DEFERRED = výslovně odloženo, nezapočítává se jako hotovo.
5. Každý řádek má stabilní ID, stav a pole Evidence. Při změně stavu aktualizovat stejný řádek podle pravidel evidence níže.
6. Malý krok je jednotka sledování, nikoli povinný commit ani samostatný test. Priorita je dokončit merge a použitelné funkce. Seskupovat související změny a ověření, používat existující cílené testy jen tam, kde přinášejí hodnotu; žádné nové testovací frameworky ani kompletní matice po každé změně. Úplná existující matice až H. Bez dostupného důkazu IMPLEMENTED/VERIFYING, nikoli vymyšlené PASS.
7. Neměnit simulaci (33 ms, RNG, activation, collisions, input assignment, demos/network), goldens, default renderer, main, donor ani deployment. Zachovat strict GPU bez fallbacku, GPU ownership, jeden ff_render/Smooth a browser pacing. Žádné hromadné merge/cherry-pick.
8. Při zjištění nové práce vložit podkrok s ID např. C05a, kritériem a závislostí, upravit počty a vysvětlit důvod. Neměnit ID hotových kroků.

9. Na začátku pracovního cyklu jednou zkontrolovat dostupné předchozí výsledky CI. Žádné pasivní čekání, polling smyčky ani duplicitní ruční dispatch. Rychlé cílené fixtures automaticky při relevantních změnách; náročné CI a GPU parity spouštět jen podle skutečné potřeby po funkčním celku pomocí značek v commit message podle AGENTS.md. Priorita podle zvolené role: implementátor dokončuje plán, akceptační agent uzavírá doloženou akceptaci a opravuje kód/testy. `[ci]` a výchozí ruční CI znamenají Linux GCC Debug/Release + CTest + Mesa GL smoke; `[ci-gameplay]` (ruční scope `gameplay`) přidává kompletní desktop gameplay suite; FAST využívá automatické standalone fixtures. Přeskočené scénáře nejsou PASS; `[ci-windows]`, `[ci-macos]`, `[ci-web]` pouze při konkrétním platformovém riziku. Samostatné GPU parity/zoom/browser kontroly zachovat. `[full-ci]` až při závěrečné konsolidaci H po implementaci, nikoli při průběžných milestone. Historické commity rutinně znovu netestovat, pokud novější evidence pokrývá jejich kritéria. Nové commity nesmí rušit běžící ani čekající CI. Evidovat run ID/URL, testovaný SHA a skutečný stav; cancelled/skipped nejsou PASS. Novější běh může nahradit starší pouze při pokrytí relevantních změn.
10. Selhání testu nejdřív klasifikovat: potvrzená regrese kódu, chybný/zastaralý test, infrastruktura, nevyjasněné. Ověřit očekávané chování podle kontraktu hry, fixture a konfigurace. Opravit prokázanou relevantní regresi před závislou prací. Chybný test opravit pouze s nezávislým zdůvodněním a zachováním pokrytí; neměnit goldens, neoslabovat assertions ani nevypínat testy jen kvůli zelenému CI. Podezřelé či nesouvisející selhání evidovat a pokračovat bezpečnou nezávislou prací; povinný nevyřešený test není akceptován.
11. Před G01 pokračuje pouze práce na G bez zásahu do sdíleného lifecycle, projekce nebo GPU akceptace; výjimkou je oprava prokázané GPU regrese způsobené G.
12. Měřit odděleně implementační progres (IMPLEMENTED + VERIFYING + DONE) a akceptovaný progres (DONE). Kroky čistě ověřovací mohou být VERIFYING bez změny kódu. Aktuální ID je nejbližší bezpečně proveditelný krok; čekající ověření zůstávají viditelná.

### Pravidla evidence a údržby checklistu

- Evidence / blocker obsahuje jednu aktuální větu do 50 slov bez textu odkazu: testované SHA, skutečný výsledek nebo konkrétní mezera a jeden odkaz na důkaz.
- Evidenci nahrazovat při změně stavu nebo v rámci funkčního commitu. Ledger-only commit je povolen jen při skutečném přechodu stavu a jeho související evidenci.
- Tabulka claims byla zrušena; souběh řeší rebase před pushem.
- Původní inventáře, reprodukce, hashe a historie běhů jsou v [archivované revizi ledgeru](https://github.com/mrazmichal/firefight-smooth-mod/blob/772f585ca8c582f279f1efd39b5dbeb1a29c7ab9/implementation_plan.md).

### Zjednodušená akceptace (schválil Michal 2026-12-01)

Platí přednostně před dřívějšími požadavky na důkaz po jednotlivých ID.

1. **Po blocích:** C (C07, C10, C11, C13, C15), D (D04, D06, D07) a E (E01, E02, E04–E08, E11, E12) se uzavírají jedním playtestem na blok, 10–15 minut, podle [checklistů](docs/playtest-checklists.md). PASS celého bloku převádí jeho ID na DONE. FAIL bodu znovu otevře jen ID uvedená u něj.
2. **Automaticky:** kamera, replay a geometrie se ověřují deterministickými replayi se screenshot diffem v CI. Ruční hraní je potřeba jen pro predikci (E) a pro subjektivní plynulost (C body 1–2).
3. **CI:** průběžně jen Linux build a rychlé testy (`[ci]` nebo standalone fixtures). `[full-ci]` na všech platformách se spouští jen jednou, před mergem (H04).

## Stav bloků C, D, E (playtest)

Podle zjednodušené akceptace se C, D a E uzavírají jedním playtestem na blok; u jejich ID se už nesbírá samostatná evidence. Tabulku claims jsme zrušili: práci koordinuje větev a rebase před pushem.

| Blok | ID | Stav playtestu | Výsledek (revize, platforma, PASS/FAIL) |
|---|---|---|---|
| C | C07, C10, C11, C13, C15 | čeká | — |
| D | D04, D06, D07 | čeká | — |
| E | E01, E02, E04–E08, E11, E12 | čeká | — |

## Funkční balíky (závazná jednotka práce)

Balíky jsou pracovní seskupení existujících ID, nikoli nový checklist. Stav a důkazy zůstávají výhradně v řádcích níže. Zpracovat všechna bezpečně proveditelná otevřená ID v balíku v jednom cyklu; již DONE nereimplementovat ani rutinně znovu netestovat. Typicky 5–15 souvisejících ID, menší balík jen při skutečné závislosti, izolaci, riziku nebo malém zbytku práce. Rozsah lze bezpečně rozšířit o související ID při respektování claims.

| Balík | Oblast | ID | Závislosti a společné ověření |
|---|---|---|---|
| BATCH-01 | Lifecycle a startup | A06, F10 | Priorita potvrzených runtime regresí; společný build a startup/lifecycle scénáře. |
| BATCH-02 | GPU geometrie a plynulost | C07, C10–C15 | Stabilní relevantní lifecycle; kamera, sprites, terrain, parallax, replay. |
| BATCH-03 | Zoom, HUD, počasí a aiming | D04–D14 | Relevantní projekční kontrakt; společná zoom/gameplay matice. |
| BATCH-04 | Aktivní predikce | E01–E12 | Vstup, forecast, kamera a reset; společné gameplay a deterministické replay ověření. |
| BATCH-05 | GPU atlas a batching | F06–F07 | Relevantní GPU ownership; společné transfer/performance scénáře. |
| BATCH-06 | Native CPU renderer a prezentace | G02–G13 | Raster, authority, capture, SDL/GL; společné fixtures a cílená prezentace. |
| BATCH-07 | Native CPU gameplay integrace | G14–G17 | G01 a skutečná rozhraní G02–G13; lifecycle, dispatch, HUD/input, opt-in. |
| BATCH-08 | Native CPU lifecycle a parita | G18–G19 | G01 a funkční opt-in G14–G17; společné gameplay, capture, indexed parity a replay. |
| BATCH-09 | Finální konsolidace | G01, H01–H06 | G01 až po A–F DONE; H po G, finální matice na integrované revizi. |

Obě role prioritizují BATCH-01 až BATCH-05 podle skutečných závislostí: lokální desktop build a startup/restart/menu, pak geometrie a plynulost, zoom a počasí, predikce a GPU optimalizace. Pro BATCH-03 použít běžnou strict GPU misi v zoomu 100/125/150 × stock/wide a zkontrolovat rozsah světa, HUD, míření a švy deště a sněhu při pohybu kamery. Pro BATCH-02 a BATCH-04 použít sekvenci skutečně vykreslených snímků, frame trace a porovnání tick/sync/RNG. BATCH-07 a BATCH-08 navazují po G01; BATCH-06 může dříve pokračovat pouze v izolovaném rozsahu podle pravidla 11.

## Milestones

| Etapa | Priorita | Výsledek |
|---|---|---|
| A | P0 | Reprodukovatelný společný základ |
| B | P0 | Indexed GPU a lifecycle |
| C | P0 | Nativní GPU geometrie a plynulost |
| D | P1 | Zoom, HUD, počasí a aiming |
| E | P1 | Aktivní predikce |
| F | P1 | Diagnostika, výkon a desktop/web |
| G | P2 | Native CPU jako alternativní backend |
| H | P1/P2 | Konsolidace a finální akceptace |

## A. Reprodukovatelný společný základ (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|

_Hotové řádky této sekce: [docs/ledger-archive.md](docs/ledger-archive.md)._

## B. Indexed GPU a lifecycle (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|

_Hotové řádky této sekce: [docs/ledger-archive.md](docs/ledger-archive.md)._

## C. Nativní GPU geometrie a plynulost (P0)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| C07 | VERIFYING | Ověřit HiDPI, fullscreen, letterbox | Viewport a device lifecycle | Správné rozměry a aspect po resize, minimizaci a obnově. | Build na `03ffe1e` prošel, ale scénář 2× Wayland HiDPI selhal; dřívější fullscreen, minimize a restore při 1× prošly na `0a665cf` ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46601800061)). |
| C10 | VERIFYING | Sjednotit vizuální pozici kamery | smooth.cpp/.h, donor a59b989/e976b26 | Jedna unrounded kamera; společný pohyb kamery a objektu bez relativního jitteru. | Validator korelace frame trace na `554e6f9` prošel 5/5 fixtures; chybí korelace skutečných CAMERAPRESENTTRACE, snímků CPU/GPU a A09 ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46530838722)). |
| C10a | TODO | Sjednotit zaokrouhlení native GPU s CPU při smooth 1/2 | smooth.cpp, 1sp_gpu_geometry.h; C10 | Replay diff `tests/compare_replay_frames.py` pro smooth 1/2 bez celosnímkového posunu a s malým reziduem. | Lokální native replay level1 na `824df53`: smooth=0 je pixelově shodný s CPU (71/71), ale u smooth 1/2 je obraz v ~70 % snímků posunutý o −1 px (x, y nebo obojí) a reziduum po zarovnání je až 16 %. **Pravidlo shody:** povinné jsou jen dvojice Legacy CPU = Strict GPU a Native CPU (`native_cpu=1`) = Native GPU, obě bajtově (smooth 0/1/2); Native GPU vs Legacy CPU je jen informativní, tolerance 1 px na hranách objektů, bez celosnímkového posunu. |
| C11 | VERIFYING | Sjednotit residual spritů a terénu | 1sp_scr1.cpp, 1sp_lev.cpp, GPU geometry | Fractional camera-relative anchor, žádné dvojí Screen::k; test posunu a švů. | Strict GPU capture na `6c115af` má 6083 projekčních vzorků, bez mapování snímků na presentation serial; po opravě zrcadlených dlaždic chybí GL/GLES ověření a vizuální kontrola švů ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46516923501)). |
| C13 | VERIFYING | Sjednotit pozadí, fog a clouds | neutral.cpp, 1sp_lev.cpp | Správný clamp, wrapping a jednotlivé rychlosti bez skoků. | Replay na `a32e1f5` pokryl zoom a referenční stav; oddělené fáze pozadí, fog a clouds pořád vyžadují kontrolu skutečného obrazu ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46534567989)). |
| C15 | VERIFYING | Ověřit replay po motion změnách | Referenční replay A09 | Tick/sync/RNG shodné s baseline; vizuální kontrola kamer, spritů a terénu. | CPU/native replay na `b5aede6` prošel pro Smooth 0/1/2 s 4278 ticky a oběma A09 hashi; po motion změnách chybí vizuální kontrola kamery, spritů a terénu ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46509560732)). |

## D. Zoom, HUD, počasí a aiming (P1)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| D04 | IMPLEMENTED | Rozšířit terén a pozadí | 1sp_lev.cpp, neutral.cpp | Zoom margins bez prázdných pruhů; správný fog/cloud wrapping. | Fixtures periodického pokrytí včetně změny z `f93dc57` prošly; v běžné misi zbývá zkontrolovat prázdné okraje a wrapping fog/cloud ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46530524116)). |
| D06 | VERIFYING | Rozšířit sníh | neutral.cpp/.h; donor 86868ec/84b3b21 | Stejné podmínky jako déšť, plynulá interpolace částic. | Snow2 gameplay na `cd51ad1` prošel na CPU/strict GPU s přesnou parity a video vzorky; běžná mise zatím neprokazuje sněhový respawn ani mezisnímkovou interpolační fázi ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46625041911)). |
| D07 | VERIFYING | Ověřit lightning/night | neutral.cpp, game.cpp | Efekty pokrývají celý world viewport bez změn simulace. | Přenosový regex je opraven (`cf17a27`). Run `46630500937` odhalil, že 150% průchod chybně používal parity backend; `ba29a02` jej přepnul na native GPU. V `46631879750` native zoom a state guard uspěly, ale CMake kontrola chybně odmítla extent kvůli newline regexu; opraveno hranicí následující nečíselné číslice a čeká se na gameplay validaci. |
| D07a | IMPLEMENTED | Zrychlit noční masku při zoomu | neutral.cpp `Night::draw_object` | Noční mise při 150 % na strict GPU kreslí snímky v rozumném čase; pořadí LUT zachováno. | `930afd7`: GPU noční maska jedním drawem (složená LUT podle `status`); green1 při 150 % na Mesa 181 snímků za 33 s, dřív ani první. Snímky 120 a 180 shodné s Native CPU, snímek 60 se liší v 88 px na jednom řádku (spíš C10a); čeká playtest bloku D. |

## E. Aktivní predikce (P1)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| E01 | VERIFYING | Přenést neinvazivní vstupní rozhraní | 1ee.h, 1ee_kbrd.cpp | Peek kláves nemění frontu ani tick assignment. | `keyboard_live` na `5de110d` prošel v Linux Debug/Release; zbývá focused held key a zachování fronty i přiřazení ke skutečnému ticku ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46600997466)). |
| E02 | VERIFYING | Přenést mouse a virtual peek | 1ee_mous.cpp, 1ee_virt.cpp | Čtení bez spotřeby eventů a se zachováním D11 transformace. | `keyboard_live` na `5de110d` prošel v Linux Debug/Release; zbývá focused Vkey a přiřazení vstupu ke skutečnému ticku ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46600997466)). |
| E04 | VERIFYING | Přenést forecast policy | smooth.cpp/.h; donor 91d54c5/3b684ee | Bound max jeden tick; interpolace fallback; eligibility local single-player. | Fixture časových hranic a neplatných hodnot prošla pro změnu `83658c1`; v běžné misi zbývá ověřit hranici jednoho ticku a fallback ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46531519740)). |
| E05 | VERIFYING | Sladit kameru a loď | smooth.cpp, my.cpp | Forecast pozice používá společnou kameru bez relativního rozjezdu. | CPU/GPU projekční trace na `63c523a` potvrdil společnou relativní projekci; nezávislá kontrola driftu na vykreslených snímcích čeká ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46530169597)). |
| E06 | VERIFYING | Přenést heading a visual phase | my.cpp/.h, smooth.cpp; donor 8ce12c9/2edd068 | Shortest heading interpolation, všechny relevantní ship sprity a stíny ve stejné fázi. | Shortest arc a výběr phase pro změnu `7ab68d7` prošly fixture; vizuální shoda všech spritů lodi a stínů v misi čeká ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46530938401)). |
| E07 | VERIFYING | Resetovat forecast | Smooth, focus, restart, pause/menu | Žádný stale forecast po diskontinuitě nebo ztrátě eligibility. | Skutečná CPU/GPU mise na `63c523a` prošla pause, menu a focus-loss resetem; zbývá reset po skoku a výjimce ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46530169597)). |
| E08 | VERIFYING | Vyloučit nepodporované režimy | Smooth policy, demo/network | Demo/network/pause/menu a nepodporované vstupy používají fallback. | Mise na `63c523a` potvrdila fallback při pause, menu a ztrátě focusu; zbývá demo, síťová hra a nepodporovaný vstup ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46530169597)). |
| E11 | IMPLEMENTED | Ověřit predikci v gameplay | CPU legacy a strict GPU, běžná mise; E01–E08 musí být DONE před uzavřením | Pohyb, otočení, zastavení, kamera, reset; log a vizuální evidence. | Vizuální CPU/GPU reset scénář na `b3aca8d` prošel; dřívější záznamy pohybu platí pro své revize a finální akceptace kamery, pohybu a resetu čeká na E01–E08 ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46555315402)). |
| E12 | IMPLEMENTED | Ověřit autoritativní stav | Referenční replay a lokální trace; E01–E08 musí být DONE před uzavřením | Shoda tick/sync/RNG; lokální forecast nemění autoritativní stav. | CPU/GPU PREDICTSTATE a headless A09 na `e38fada` zachovaly 4278 ticků, sync i state; finální kontrola čeká na E01–E08 ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46503217878)). |

## F. Diagnostika, výkon a desktop/web (P1)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| F10 | IMPLEMENTED | Sjednotit startup konfiguraci | Renderer config, main.cpp, web/pre.js | Dokumentované skutečné volby a kombinace CPU/GPU, smooth, prediction, zoom, fullscreen/wide. | CLI a URL forwarding volitelných diagnostik prošel izolovaným parser harness; integrovaný build, skutečný startup a kontrola kombinací čekají ([podklady](https://github.com/mrazmichal/firefight-smooth-mod/blob/772f585ca8c582f279f1efd39b5dbeb1a29c7ab9/implementation_plan.md#L273)). |

## G. Native CPU jako alternativní backend (P2, schválený rozsah)

Cíl: jeden společný Game/Smooth/Viewport a ff_render kontrakt, dva nativní rasterizační backendy. Z akademických důvodů zachovat Native CPU jako samostatně volitelný režim a referenci pro GPU. Reuse existujících parametrizovaných scénářů pro smooth, zoom, HUD, počasí, aiming, predikci, lifecycle a replay; porovnávat indexed/RGBA výstup při shodném stavu, fázi a projekci tam, kde je definována přesná parita. Samostatné fixtures pouze pro backend-specifické operace a prostředky. Měřit výkon obou backendů za shodných podmínek; shoda sama o sobě není důkaz správnosti.

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| G01 | TODO | Uzavřít GPU-first milestone | A–F | Všechny A–F DONE před finální integrovanou akceptací; dřívější izolovaná práce na G podléhá pravidlu 11. | Finální integrovaná akceptace Native CPU čeká na DONE všech řádků A–F ([podklady](https://github.com/mrazmichal/firefight-smooth-mod/blob/772f585ca8c582f279f1efd39b5dbeb1a29c7ab9/implementation_plan.md#L286)). |
| G02 | VERIFYING | Převzít fractional command kontrakt | 1sp_render.h | Fractional16 a společná metadata bez změny existujících GPU příkazů. | Izolace CPU geometry metadata na `1058f38` prošla fixtures GCC/Clang, skutečná GPU consumer parity čeká ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46574865985)). |
| G09 | VERIFYING | Sjednotit scoped authority | 1sp_render.h, 1sp_scr1.cpp, 1sp_scr2.cpp | CPU/GPU scope jsou výlučné; nezávislé work/collision plochy fungují. | Izolovaná exkluzivita CPU/GPU scope a work ploch na `1058f38` prošla; integrovaná kolizní cesta ještě čeká ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46574865985)). |
| G10 | VERIFYING | Integrovat point sampling a capture | 1sp_scr2.cpp, 1sp_render.h | Logická a fyzická capture, bounds, packed screenshot; žádné stale reads. | Point sample a fyzický i logický capture na `1058f38` prošly izolovanou kontrolou bounds, padding a stale storage; integrovaný runtime čeká ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46574865985)). |
| G11 | VERIFYING | Auditovat raw přístupy a FLC handoff | Screen, FLC, game.cpp | Všechny native visual raw accesses migrovány či explicitně zdůvodněny; guard test. | Raw alias guard na `1058f38` prošel fixtures; integrovaný FLC handoff ještě čeká ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46574865985)). |
| G12 | VERIFYING | Integrovat SDL prezentaci | 1sp_vdrv.cpp | Physical indexed/ARGB target, resize a skutečné submission; bez legacy upscale. | Audit `849f43d` potvrdil SDL prezentační cestu fyzických bufferů; skutečné SDL submission a resize v misi čekají ([podklady](https://github.com/mrazmichal/firefight-smooth-mod/blob/772f585ca8c582f279f1efd39b5dbeb1a29c7ab9/implementation_plan.md#L297)). |
| G13 | VERIFYING | Integrovat GL prezentaci | 1sp_gl.cpp/.h | Physical CPU upload a palette resolve, správná velikost a obnova kontextu. | Audit `849f43d` potvrdil fyzický upload a GL palette resolve; skutečný resize a obnova kontextu v misi čekají ([podklady](https://github.com/mrazmichal/firefight-smooth-mod/blob/772f585ca8c582f279f1efd39b5dbeb1a29c7ab9/implementation_plan.md#L298)). |
| G14 | IN_PROGRESS | Napojit frame lifecycle | game.cpp, 1sp_vdrv.cpp | Clear, draw, capture, present, release v jednom scope; restore jen dokončený frame. | Audit `849f43d` potvrdil frame guard a handoff po submission; skutečný lifecycle včetně návratu z menu čeká ([podklady](https://github.com/mrazmichal/firefight-smooth-mod/blob/772f585ca8c582f279f1efd39b5dbeb1a29c7ab9/implementation_plan.md#L299)). |
| G15 | VERIFYING | Napojit fractional world dispatch | smooth.cpp, Screen, neutral.cpp | Sprity, pozadí, terén, počasí využívají společný vizuální stav. | Fractional raster fixtures na `1058f38` prošly; integrované vykreslení terénu a počasí v běžné misi čeká ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46574865985)). |
| G16 | IN_PROGRESS | Napojit world/HUD scope a input | game.cpp, 1sp_vdrv.cpp, my.cpp | Native CPU zoom/HUD/aim používá stejnou projekční politiku jako GPU. | Audit `849f43d` potvrdil world/HUD scope a sdílenou projekční politiku; běžná mise se zoomem a aim markerem čeká ([podklady](https://github.com/mrazmichal/firefight-smooth-mod/blob/772f585ca8c582f279f1efd39b5dbeb1a29c7ab9/implementation_plan.md#L301)). |
| G17 | IN_PROGRESS | Přidat explicitní opt-in | Renderer config, native mission gate | Běžná native CPU mise je volitelná, legacy CPU default; jasný unsupported failure. | Native CPU opt-in a odmítnutí nepodporovaných kombinací jsou zapojeny; běžná SDL/GL mise a ověření přesné hodnoty CLI čekají ([CI](https://github.com/mrazmichal/firefight-smooth-mod/actions/runs/46575764433)). |
| G18 | IN_PROGRESS | Ověřit native CPU lifecycle | Desktop a dostupný web | Mise, smrt/restart, resize, pause/menu, capture; žádné stale pixely. | Desktop SDL/GL scénáře pokrývají dvě mise, ale ještě čekají na runtime ověření lifecycle, resize a capture ([podklady](https://github.com/mrazmichal/firefight-smooth-mod/blob/772f585ca8c582f279f1efd39b5dbeb1a29c7ab9/implementation_plan.md#L303)). |
| G19 | IN_PROGRESS | Ověřit CPU/GPU paritu | Společné indexed fixtures, screenshoty a replay | Shoda tam, kde je definována přesná parita; každá odchylka zdokumentována a vysvětlena. | Přímé CPU/GL fixtures pokrývají indexed capture a fractional copy/LUT/sprity; GL/GLES výsledek, screenshoty a replay čekají ([podklady](https://github.com/mrazmichal/firefight-smooth-mod/blob/772f585ca8c582f279f1efd39b5dbeb1a29c7ab9/implementation_plan.md#L304)). |

## H. Konsolidace a finální akceptace (P1/P2)

| ID | Stav | Úkol | Soubory / zdroj | Akceptační kritérium | Evidence / blocker |
|---|---|---|---|---|---|
| H01 | IN_PROGRESS | Uzavřít donor inventář | A03, merge_plan.md | Každý rozdíl má finální rozhodnutí a důkaz či důvod; žádné nezařazené položky. | V inventáři 51 cest je hotové srovnání Git stromů; finální sémantická rozhodnutí čekají ([podklady](https://github.com/mrazmichal/firefight-smooth-mod/blob/772f585ca8c582f279f1efd39b5dbeb1a29c7ab9/implementation_plan.md#L310)). |
| H01a | TODO | Zapracovat změny z main | README.md, .github/workflows/pages.yml | Integrační větev obsahuje všech 14 commitů z `main`; pravidla publikace z `main` zachována. | Zkušební třístranné porovnání (Codex, `082e843` proti `e7e57fd`) našlo konflikty v README.md a pages.yml. |
| H02 | TODO | Odstranit prokazatelné duplicity | Společné geometry/phase/command helpers | Žádné používané rozhraní odstraněno; build a relevantní fixtures. | — |
| H03 | VERIFYING | Aktualizovat uživatelskou dokumentaci | docs/README.md a existující integrační plán | Skutečné podporované volby, omezení, stav milestone; žádné konkurenční checklisty. | README a navigace dokumentace popisují dostupný Native CPU opt-in a omezení; finální popis čeká na akceptaci ([podklady](https://github.com/mrazmichal/firefight-smooth-mod/blob/772f585ca8c582f279f1efd39b5dbeb1a29c7ab9/implementation_plan.md#L312)). |
| H04 | TODO | Spustit závěrečnou regresní matici | Existující CI/presety, původní goldens | Výsledky všech dostupných jobs na jedné revizi; selhání nejsou skryta. | Závěrečná matice čeká na integrovanou revizi; Windows wide_level3 timeout zůstává k ověření ([podklady](https://github.com/mrazmichal/firefight-smooth-mod/blob/772f585ca8c582f279f1efd39b5dbeb1a29c7ab9/implementation_plan.md#L313)). |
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
