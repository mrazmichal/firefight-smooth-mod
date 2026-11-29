# Fire Fight: oddělení simulace a vizualizace

**Architektonický návrh a plán experimentu — 29. 11. 2026**

Pracovní větev: `experimental/mission-render-separation`. Tento dokument navazuje na [smooth-scrolling-timing-plan.md](smooth-scrolling-timing-plan.md), ale staví oddělení simulace a prezentace do role hlavního architektonického cíle. Popisuje návrh, nikoliv dokončenou implementaci.

## 1. Cíl a invarianty

**Modernizovat obraz a odezvu, nikoli původní hru.** Původní Fire Fight má zůstat autoritativním simulačním jádrem. Vizualizace je jeho pozorovatel, který může interpolovat nebo předvídat obraz nezávisle na frekvenci simulace.

- Zachovat původní interval 33 ms (cca 30,3 Hz), fyziku, AI, kolize, herní pravidla, RNG a protokol vstupů.
- Zachovat pořadí herních operací, kompatibilitu dem, checksumů a multiplayerového lockstepu.
- Počet vykreslených snímků ani zvolená vizuální strategie nesmí určovat výsledek simulace při stejných vstupech přiřazených stejným tickům.
- Dosáhnout pravidelného vykreslování při 60/120/144/240 Hz a co nejnižší vizuální latence.
- Minimalizovat zásahy do historického enginu; nepřepisovat fyziku ani všechny blokující smyčky jen kvůli renderingu.
- Zachovat JSPI i Asyncify. Nevyžadovat druhé vlákno; logická nezávislost je první cíl.

## 2. Cílová architektura

```mermaid
flowchart TD
    I["Vstupy / demo / multiplayer"] --> S["Autoritativní simulace — 33 ms"]
    S --> B["Pevná fáze aktivace objektů"]
    B --> P["Rozhraní vizuálního stavu / snapshoty"]
    P --> A["A — interpolace"]
    P --> E["B — extrapolace"]
    P --> C["C — aktivní predikce"]
    L["Živý lokální vstup — pouze čtení"] --> C
    A --> R["Společný renderer"]
    E --> R
    C --> R
    F["Presentation clock / rAF"] --> R
```

Diagram vyjadřuje cílové odpovědnosti, nikoli schválené historické pořadí operací. Přesnou hranici snapshotu, aktivace builders, `View::run()` a checksumů je nutné odvodit z referenčního enginu a ověřit.

Simulační čas řídí původní tick/event machinery. Prezentační čas řídí frekvence zobrazení (na webu requestAnimationFrame). Rendering nesmí zapisovat do autoritativního stavu ani konzumovat vstupy určené simulaci. Jedno vlákno je dostačující, pokud plánování umožňuje včas obsloužit ticky a vykreslovat mezi nimi; neznamená však izolaci proti blokování nebo přetížení.

Rozhraní nemusí kopírovat celý svět. Stačí vizuální data: stabilní identita objektu, tick a čas, pozice, kamera, případně rotace, rychlost a informace o diskontinuitách. Snímky musí být konzistentní. Vizuální výpočet se nesmí promítnout do bounds používaných pro aktivaci objektů nebo kolize. Pro vykreslování je naopak potřeba ověřit culling a dostupnost statických vrstev i v predikovaných okrajích obrazu.

## 3. Ověřený výchozí stav

### Experimentální commit

[c19a788](https://github.com/mrazmichal/firefight-smooth-mod/commit/c19a788f0fbd6fd09023e7adef31bafadb599586) mění šest souborů:

| Soubor | Změna |
|---|---|
| game.cpp | Přesun rozhodnutí o renderingu do mission scheduleru; experimentální aktivace po ticku |
| kbdsta.cpp / kbdsta.h | `poll_step()`, `between_steps()`; zachování původní Eem obsluhy |
| smooth.h | Úprava komentáře k plánování |
| world.cpp / world.h | `activate_display_layers()` pro vrstvy 1–8 (podle detail levelu) |

Experimentální builders jsou omezené na časovaný webový singleplayer se `smooth=2`, mimo untimed/headless a síťový režim. Zachovávají původní bounds, pořadí vrstev a pause/menu gate, ale mění četnost aktivace (každý tick místo renderované dávky) a pořadí vůči `View::run()`. `Smooth::tick_done()` je před builders. To je významné regresní riziko, nikoli prokázaná ekvivalence. Ostatní cesty zůstávají legacy. Úspěšná kompilace a replay testy nebyly při přípravě dokumentu ověřeny.

### Co již existuje v Smooth

[ smooth.cpp ](../source/game/smooth.cpp) obsahuje:

- Dva poziční snapshoty `Step steps[2]` podle parity ticku, pozice objektů v 16.16, kamery a sledované lodě.
- `tick_done()` sbírá stav; `begin_frame()` počítá alpha a synchronizuje kameru s lodí.
- `blended()`, `object_shift()`, `view_object()`, `plane_origin()` a subpixelový model společný pro objekty a level.
- Detekci velkých skoků, výjimky pro screen-space objekty, ochranu stojících objektů proti shimmeringu.
- `frame_due()` stále používá odhad refresh rate, čekání a near-tick cutoff. Větve nejsou dosud plně nezávislé.
- Identifikace objektu adresou a RTTI omezuje, ale neeliminuje riziko opětovného použití adresy objektem stejného typu; před predikcí ověřit životní cyklus.

Tato infrastruktura je z velké části již v main, nikoli novinkou samotného experimentálního commitu. Snapshoty nejsou úplným nezávislým renderovacím světem; renderer stále čte živé objekty. Extrapolace, predikce podle vstupu a korekce zatím nejsou implementovány.

## 4. Tři režimy nad stejným rozhraním

Implementovat všechny tři v jedné pracovní větvi a sdílet snapshoty, výpočet času, renderer, culling a subpixelové transformace. Režim A zachovat jako referenci, nikoli odstranit při zavedení predikce. Navrhované názvy nastavení jsou pouze návrhem (např. presentation=interpolate|extrapolate|predict); zachovat kompatibilitu stávajícího smooth.

| Režim | Princip | Latence / riziko |
|---|---|---|
| A — interpolace | Mezi N-1 a N | Přibližně jeden tick dodatečné latence; věrný pohyb |
| B — lineární extrapolace | Od N podle poslední změny pozice | Bez dodatečného interpolačního ticku; chyby při změnách pohybu |
| C — aktivní predikce | Od N, včetně živého lokálního vstupu a korekcí | Vizuální odezva před dalším tickem; vyšší složitost |

Pro pravidelné ticky s T=33 ms a alpha=clamp((presentationTime-tickTime)/T,0,1):

```cpp
// A: stávající princip
visual = prev + (cur - prev) * alpha;
// B: první jednoduchý experiment
visual = cur + (cur - prev) * alpha;
```

C vyžaduje navíc model pohybu vlastní lodě a čtení aktuálního vstupu bez zásahu do Eem/KbdStat protokolu. Odezva znamená nejbližší dostupný vizuální frame, ne nulovou fyzickou latenci ani dřívější potvrzení gameplay událostí. B samo o sobě nereaguje na nový vstup před tickem. Jednoduchá změna blended() je vhodná jako prototyp B, nikoliv dokončené řešení.

### Pravidla predikce

- Horizont nejvýše jeden tick; při zpoždění nepredikovat bez omezení. Po pauze, skrytí záložky, teleportu, respawnu či změně sledovaného objektu resetovat historii.
- Vlastní loď a kameru řešit společně, aby se loď vůči obrazu nerozcházela. Zohlednit původní kamerové chování a hranice mapy.
- Nepřátele a projektily lze extrapolovat; stacionární objekty nechat stabilní. Rotaci přidat později s korektním wrap-around úhlu. UI, radar a screen-space objekty zachovat.
- Kolize, poškození, životy, spawn/despawn a zničení objektů potvrzuje simulace. Okamžitý kosmetický výstřel lze zvažovat až později, s deduplikací a kontrolou zamítnuté predikce.
- Při příchodu skutečného ticku vypočítat rozdíl mezi predikcí a potvrzeným stavem na stejném časovém bodě; malou odchylku plynule vyrovnávat v prezentačním čase, velkou nebo diskontinuitu resetovat. Neukládat korigovanou vizuální pozici jako simulační vstup.
- Měřit chybu ve světových jednotkách i obrazových pixelech při různých scale. Při náhlém zastavení je jednoduchý odhad chyby rychlost × horizont (např. 150 px/s × 33 ms = 4,95 px; ilustrace, nikoli naměřená rychlost hry).

## 5. Existující větve: co převzít a co nepřepisovat

Stav GitHubu z 29. 11. 2026 před přidáním tohoto dokumentu. Ahead/behind je vůči main `af3ef287`.

| Větev | Ahead / behind | Doporučení |
|---|---:|---|
| main | 0 / 0 | Referenční stabilní základ, neměnit během experimentu |
| experimental/mission-render-separation | 1 / 0 | Pracovní základ architektury |
| feature/web-raf-mission-pacing | 1 / 0 | Převzít po samostatné validaci |
| codex/skip-queued-event-wait | 1 / 4 | Samostatná reference queue fixu; neduplikovat při převzetí rAF |
| smooth-scrolling-timing | 1 / 4 | Využít dokumentaci, ne slučovat slepě |
| subpixel-rendering | 0 / 4 | Historická reference; změny již v main |
| widescreen-support | 3 / 26 | Historická reference, unikátní změny setup action; neslučovat celý branch kvůli predikci |
| claude/project-thread-5nefrq | 0 / 26 | Historická reference |
| claude/project-thread-l9hnij | 0 / 17 | Historická reference |
| claude/project-thread-on6oai | 0 / 14 | Historická reference |

### rAF a Queue fix: jedna integrace, dvě úspory

[Commit b08a543](https://github.com/mrazmichal/firefight-smooth-mod/commit/b08a5431d62f06dc4ff611c52fc48e0b0319346f) ve `feature/web-raf-mission-pacing` mění jen `source/engine/1ee/1ee_main.cpp` a `source/game/smooth.cpp`:

1. Obsahuje stejný funkční queue guard jako [1eafbcf](https://github.com/mrazmichal/firefight-smooth-mod/commit/1eafbcfcfb165d1fb80b833ef0ff8be5eb7405ec): nečekat při konzumovatelné frontě Eem, zachovat čekání při NetWait.
2. Po pumpování zpráv a kontrole Eem fronty povoluje aktivnímu webovému singleplayeru render bez druhého odhadu refresh rate a near-tick cutoffu. SDL a WebGL presentation již čekají na rAF dle popisu commitu. Legacy pacing zůstává pro ostatní režimy.

Nemá smysl implementovat tyto změny znovu ani cherry-pickovat oba commity. Převzít b08a543 jako jeden logický krok po kontrole kompatibility se schedulerem a ověřit na obou rendererech. Při pozdějších změnách smooth.cpp může vzniknout konflikt; řešit podle odpovědností. Queue fix má v přiloženém plánu zdokumentovaný jediný 15s test level1 při 60 Hz: 56,5 → 60 FPS, mezery >=25 ms 46 → 0. Není to plošná validace rAF ani predikce.

Subpixel rendering, widescreen, scaling a stávající WebGL cestu zachovat z aktuálního základu. Historické větve a jejich buildy nemažeme; mohou být potřebné pro porovnávací web. Starší větve neintegrovat bez konkrétního důvodu.

## 6. Doporučený postup

- [ ] Zachytit referenční běh main, zaznamenat checksumy, pořadí builders, aktivaci objektů a přiřazení vstupů k tickům.
- [ ] Ověřit kompilaci a regresní chování c19a788. Odstranit zbývající vedlejší efekty renderingu; zejména ověřit pořadí builders vůči View::run(), checksumům a snapshotům. Neprohlašovat determinismus za vyřešený před testy.
- [ ] Vymezit jednotné read-only prezentační rozhraní na existující Smooth infrastruktuře. Umožnit stejnou simulaci bez vykreslování; odhalit cesty závislé na obrazu.
- [ ] Zachovat A a přidat B jako jednoduchou volbu (první změny ideálně jen Smooth). Přidat bezpečné resetování historie a telemetrii.
- [ ] Přidat plynulé korekce a C pro vlastní loď a kameru. Živý vstup číst odděleně, bez změny autoritativního protokolu.
- [ ] Samostatně převzít rAF commit s queue fixem; neprovádět více změn najednou. Je-li stávající pacing překážkou měření, otestovat jeho integraci v odděleném commitu dříve.
- [ ] Přidat experimentální build na porovnávací web, přepínat A/B/C ideálně i během mise se správným resetem vizuální historie.
- [ ] Dokončit regresní testy včetně multiplayeru, desktopu, JSPI a Asyncify před sloučením do main.

Pro další práci lze volitelně založit `experimental/visual-prediction` z ověřeného separation commitu, aby byl izolován přínos predikce. Není nutné vytvářet samostatnou větev pro každý režim. Tento dokument je záměrně v existující separation větvi; žádná další větev se jeho přidáním nezakládá.

## 7. Ověření a kritéria přijetí

### Simulační správnost (povinná brána)

Stejné vstupy přiřazené stejným tickům musí vést ke stejnému autoritativnímu výsledku v A/B/C, při vypnutém vykreslování, 30/60/120/144/240 FPS i nepravidelných framech. Nestačí testovat jen legacy headless/untimed cestu, která experimentální builders obchází. Potřebujeme také časovaný replay v aktivním experimentálním režimu a způsob, jak potlačit prezentaci při zachování stejné simulační cesty.

- 8 původních a 4 golden dem; porovnat tickové checksumy a širší stav, protože Game::make_csum() není úplný hash světa.
- Trace aktivace objektů, dveří, spínačů, kolizí, RNG a vstupních ticků; pořadí porovnat s referencí.
- Multiplayer bez desynchronizace; web/desktop a JSPI/Asyncify; pauza, menu, focus recovery, respawn, teleport, dlouhý zásek, více ticků v dávce.
- Žádný zápis predikce do simulace. Neaktivovat objekty z predikované kamery. Ověřit, že obraz neodhaluje nežádoucí artefakty na hranách viewportu.

### Vizuální kvalita a výkon

| Metrika | Co sledujeme |
|---|---|
| Frame times, 1% low, missed frames | Pravidelnost při 60/120/144/240 Hz |
| Tick count, tick timing, backlog | Zachování 33ms simulace |
| Input-to-visible-response | Zda C skutečně reaguje dříve než A/B |
| Prediction error | Průměr, percentily, maximum a počet korekcí v px i světových jednotkách |
| Kamera a relativní pozice lodě | Cukání při změně směru, zastavení a korekcích |
| CPU/GPU a draw/present time | Reálná dosažitelnost vysokých frekvencí |

Testovací scénáře: konstantní pohyb, rozjezd, brzdění, rychlá změna směru, rotace, náraz do překážky, projektily, spawn/despawn, pohyb na okraji mapy. Srovnávat A/B/C ve stejném buildu a na stejných scénách. Prahy přijatelné vizuální chyby stanovit až podle měření a subjektivního hraní, ne předem tvrdit, že si hráč nesouladu nevšimne.

## 8. Celkové doporučení

Prioritou není naučit historickou herní smyčku vykreslovat 240 FPS. Prioritou je, aby jí bylo jedno, kolik snímků se vykreslí. Nejprve vytvořit bezpečnou hranici mezi autoritativní simulací a prezentací, využít existující Smooth snapshoty a subpixel model, potom nad jedním rendererem porovnat interpolaci, extrapolaci a aktivní predikci.

Predikce je perspektivní zejména pro akční ovládání vlastní lodě a kamery. Preferovat ji jako výzkumný směr, nikoli předem jako vítěze bez měření. Režim A ponechat jako fallback a referenci. rAF pacing a queue fix již existují společně v jiné větvi a ušetří opakovanou implementaci; integrovat je kontrolovaně. Kompletní přepis mission loop nebo multithreading zvažovat jen tehdy, pokud menší změny neumožní požadovanou plynulost.

**Výsledkem má být původní Fire Fight se stejným gameplayem a determinismem, ale s moderní plynulostí a rychlou vizuální odezvou.**

## Odkazy

- [Experimentální větev](https://github.com/mrazmichal/firefight-smooth-mod/tree/experimental/mission-render-separation)
- [Pacing větev](https://github.com/mrazmichal/firefight-smooth-mod/tree/feature/web-raf-mission-pacing)
- [Původní plán časování](https://github.com/mrazmichal/firefight-smooth-mod/blob/main/docs/smooth-scrolling-timing-plan.md)
- [Porovnávací web](https://mrazmichal.github.io/firefight-smooth-mod/compare/)
- [Seznam větví](https://github.com/mrazmichal/firefight-smooth-mod/branches)

Základ: přiložený plán modernizace, architektonická diskuse a kontrola konkrétních GitHub commitů a smooth.cpp. Dokument nezavádí změny zdrojového kódu, nepotvrzuje funkčnost kompilace ani výsledky runtime testů.
