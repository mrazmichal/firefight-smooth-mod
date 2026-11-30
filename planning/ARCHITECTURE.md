# Target architecture — component, runtime and implementation views

This is a proposed target using existing interfaces, not an automatic compiler include graph. System IDs refer to [SYSTEMS.md](SYSTEMS.md). No new engine layer implied by a diagram box. C4-style separation of static and dynamic views; Mermaid renders directly on GitHub.

## A. Component dependency diagram
Arrow A -> B means A uses B's interface/data; labels describe the relationship. Runtime order is deliberately separate. Dashed links indicate optional forecast/feature support.

```mermaid
flowchart TB
  subgraph platform["Platform / lifecycle"]
    S01["S01 Platform and config"]
    S17["S17 Device / presentation"]
    S19["S19 Mission lifecycle"]
  end
  subgraph sim["Authoritative gameplay"]
    S02["S02 Input"]
    S03["S03 Tick / scheduling"]
    S04["S04 Simulation / demo / network"]
    S20["S20 Audio"]
  end
  subgraph visual["Presentation — no gameplay writes"]
    S05["S05 Snapshots / interpolation"]
    S06["S06 Active prediction"]
    S07["S07 Visual camera"]
    S08["S08 Geometry / viewport"]
    S10["S10 World gathering"]
    S11["S11 Widescreen / zoom"]
    S12["S12 Environment"]
    S13["S13 HUD / overlays"]
    S14["S14 Mouse aiming"]
  end
  subgraph render["Rendering"]
    S09["S09 Indexed assets / LUT"]
    S15["S15 Screen / ff_render"]
    S16["S16 CPU / indexed GPU / native GPU"]
    S18["S18 GPU resources / atlas / batch"]
  end
  S03 -->|poll tick input| S02
  S03 -->|advance original tick| S04
  S02 -->|SDL events| S01
  S02 -->|pointer mapping| S14
  S14 -->|inverse transform| S08
  S14 -->|displayed layout| S17
  S14 -->|active zoom policy| S11
  S04 -->|tick input pack| S02
  S20 -->|game events| S04
  S05 -->|confirmed snapshots| S04
  S05 -->|tick clock| S03
  S06 -->|live non consuming input| S02
  S06 -->|detached motion values| S04
  S06 -->|confirmed samples| S05
  S06 -->|eligibility and fraction| S08
  S07 -->|interpolated positions| S05
  S07 -.->|optional forecast| S06
  S07 -->|plane phase| S08
  S11 -->|extent math| S08
  S10 -->|read only level and objects| S04
  S10 -->|visual origin| S07
  S10 -->|gather margins| S11
  S12 -->|world layers| S10
  S12 -->|parallax phase| S07
  S12 -->|expanded extent| S11
  S13 -->|HUD layout| S08
  S13 -->|world or stock pass| S11
  S13 -->|read only player values| S04
  S10 -->|ordered drawing| S15
  S12 -->|ordered effects| S15
  S13 -->|ordered overlays| S15
  S15 -->|asset data| S09
  S15 -->|coordinate semantics| S08
  S15 -->|Backend interface dispatch| S16
  S16 -->|native projection| S08
  S16 -->|texture / scratch| S18
  S18 -->|asset revisions| S09
  S17 -->|bind and present target| S16
  S17 -->|layout| S08
  S17 -->|window/context| S01
  S19 -->|invalidate references| S05
  S19 -->|rebind world camera| S04
  S19 -->|recreate target| S17
  S19 -->|invalidate generation| S18
```

S02/S04 have interaction in both directions (simulation consumes input, scheduler advances simulation); this is not a request for circular C++ includes. S15 dispatches through existing Backend interface, S16 implements it. S17 provides layout values, not a pure-math dependency of S08. Lifecycle is cross-cutting, not a final downstream feature.

## B. Runtime: one gameplay cycle
Based on pinned GPU game.cpp:481–595 and 917–981, world.cpp:65–140, video driver present. Forecast and ordinary zoom activation are target additions; other details are current or intended to preserve.

```mermaid
sequenceDiagram
    participant SDL as SDL / browser
    participant Loop as Game / KbdStat
    participant Sim as Authoritative simulation
    participant Smooth as Smooth presentation
    participant World as World / View
    participant Screen as Screen / ff_render
    participant GPU as Selected backend
    participant VD as Video device
    SDL->>Loop: Poll events and pending tick
    loop each due authoritative tick
        Loop->>Sim: simulation_step / run_service
        Sim->>Sim: original checksum then activation gate
        Loop->>Smooth: tick_done / capture confirmed sample
    end
    opt frame due (may be no tick)
        Loop->>Smooth: begin_frame
        opt eligible local prediction (target)
            Smooth->>SDL: Peek live input through existing input API
            Smooth->>Smooth: detached forecast + bounded visual heading
        end
        Smooth->>Smooth: resolve shared camera and plane origins
        Loop->>World: prepare_visual / Radar
        Loop->>VD: acquire screen / matching layout
        Loop->>World: display_service
        alt expanded zoom available and active
            World->>VD: enter expanded world scope
            World->>World: read-only gather with margins
            World->>Screen: ordered world / terrain / weather draws
            World->>VD: exit world scope and enter HUD projection
            World->>Screen: ship HUD
        else stock world
            World->>Screen: original world and HUD order
        end
        World->>Screen: remaining overlays / fade / menu / capture
        Screen->>GPU: canonical ordered commands
        Loop->>VD: copy2vga / present
        VD->>GPU: resolve indexed scene through palette
        GPU-->>SDL: swap or browser yield
        Loop->>Smooth: end_frame
    end
    Note over Sim,Smooth: render-only frames never advance authoritative state
```

Command execution is immediate/ordered where required, not necessarily deferred until the end of composition; the sequence aggregates these calls for readability. CPU backend writes CPU pixels and legacy presentation may upload/convert; strict GPU must not silently use that route. Screenshot readback is explicit. Input uses the last coherent layout (and its world/stock mode), not a newly invented transform; handle resize transition coherently.

## C. Spatial contract
```mermaid
flowchart LR
  A["Authoritative world units"] -->|snapshot and camera relative| B["Visual signed 16.16"]
  B -->|art scale and plane phase once| C["Logical picture coordinates"]
  D["Widescreen and zoom extent"] --> C
  C -->|native projection once| E["Physical content rect"]
  E -->|letterbox offset| F["Drawable pixels"]
  F -->|inverse displayed layout| G["Mouse logical input"]
  G -->|original encoding| H["Simulation input"]
  I["HUD stock coordinates"] -->|separate centered projection| E
```
Original world unit is not a drawable pixel. Preserve legacy Screen::k, rounding and clipping semantics; do not double-apply camera residual, zoom or physical scaling. GPU native root is the content rectangle, not necessarily entire window. At zoom 150% base 320x200 world reference expands to 480x300 before widescreen handling; no additional simulation activation. Keep menus/fades in stock projection. No requirement for native CPU parity in this merge.

## D. Ownership and lifecycle
| State | Owner | Consumers | Invariant |
|---|---|---|---|
| Tick/game/RNG/activation | S04 | S05/S06/S10/S13 read-only | no renderer mutations |
| Input pack and queued events | S02/S03 | S04 | live peek does not consume |
| Visual snapshots/camera/heading | S05/S06/S07 | S10/S12/S13 | invalidate before world replacement |
| Layout/target generation | S17 | S08/S14/S16/S18 | coherent displayed transform; no stale target |
| CPU work/collision pixels | S15 CPU storage | S04/S09 | never replaced with GPU-only pixels |
| Visual indexed scene | S16 selected backend | S17 | one authoritative writer; explicit capture |
| Atlas/cache/GL objects | S18 | S16 | revision and context generation checked |

On mission restart invalidate borrowed View/Smooth state before replacing objects; rebuild/rebind camera. On graphics reset destroy old generation and recreate scene/atlas/scratch at safe boundary. On resize retain or skip completed frame coherently; never reinterpret old root as new dimensions. Headless/Node remain CPU.

## E. Implementation dependency DAG
Arrows mean prerequisite -> work that consumes it. These are engineering prerequisites, not runtime call links. Existing capabilities can satisfy a prerequisite without further implementation.

```mermaid
flowchart TD
  M["Phase 1: selective CPU/GPU code integration"]
  A["Shared contracts: input / geometry / ownership"]
  B["Indexed GPU and lifecycle"]
  C["Native drawable activation"]
  D["Smooth presentation"]
  E["Zoom / widescreen / read-only gather"]
  F["Environment / HUD / aiming completion"]
  G["Active prediction activation"]
  H["GPU optimization activation"]
  I["Desktop / web integration"]
  J["Final feature acceptance"]
  M --> A
  A --> B
  A --> D
  B --> C
  A --> C
  C --> E
  D --> E
  E --> F
  A --> G
  D --> G
  B --> H
  C --> H
  B --> I
  F --> J
  G --> J
  H --> J
  I --> J
```

Hard: canonical command contract before changing native projection; shared geometry before dependent zoom/aim; confirmed snapshots and non-consuming input before prediction; context generation before atlas/batch. Soft: smooth presentation benefits from native precision but basic interpolation can run in legacy CPU; native GPU does not require prediction; zoom and prediction are independent except shared camera/input contract; GPU optimization need not wait for zoom. Integration of code in Phase 1 may precede activation of any feature. Platform/lifecycle must be handled during each affected slice, not postponed entirely.
