# Barnes-Hut-Simulation auf die GPU bringen

Diese Anleitung beschreibt einen konkreten, inkrementellen Weg, den bestehenden
CPU-Barnes-Hut-Simulator (`Simulation::CpuSimulator`) als reinen Compute-Pfad
auf die GPU zu portieren. Der Renderer muss dafür nicht angefasst werden.

> **Hinweis:** Der CpuSimulator wird nicht mehr gebaut und liegt nur noch als
> Referenz unter `docs/dead-code/`. Zwischenstände, die im Text erwähnt werden
> (u. a. `OctreeBuilder`, `Inizialiser`, `Atom2OctantPass`), wurden entfernt;
> der aktive Pfad ist `Simulator` + `TreeBuilder`.

## 1. Ziel und Scope

- Ausgangspunkt: `docs/dead-code/CpuSimulator.cpp` (BFS-Oktree, kompakte
  Atom-Ranges, `parent = (octant << 29) | branchId`).
- Ziel: Dieselbe Simulation auf der Compute-Queue, ohne CPU-Roundtrips pro
  Schritt. Readback nur zur Validierung.
- Nicht Teil dieser Anleitung: Anbindung an den Instanz-Buffer des Renderers.
  Der GPU-Pfad schreibt in einen eigenen Device-Buffer; später kann daraus ein
  Publish-Pass werden.
- Annahme: 64-bit-freie Implementierung (FP32, 32-bit-Atomics), damit sie auf
  allen gängigen Desktop-GPUs läuft. Die vorhandene Hardware (RX 6900 XT /
  RADV, Vulkan 1.4) kann mehr, aber die Portabilität ist es wert.

## 2. Architekturentscheidung

Es gibt zwei realistische Varianten:

### Variante A: BFS-Oktree (direkte Portierung, empfohlen für den Start)

- Ein Workgroup-Aufruf verarbeitet einen Knoten der aktuellen Ebene.
- Pro Ebene: Oktanten zählen, Präfixsumme, Kinder allokieren, Atome per
  Counting-Scatter umsortieren.
- Der Baum ist ebenenweise zusammenhängend; die Atom-Ranges bleiben kontiguierlich.
- Vorteile: 1:1 zur CPU-Logik, einfach zu debuggen, deterministische Ranges,
  cachefreundlicher Force-Pass.
- Nachteile: viele Dispatches pro Ebene, Lastungleichgewicht am Wurzelknoten,
  globale Atomare für die Branch-Allokation.
- Für 100k Atome ist das völlig ausreichend. Die vorhandenen
  `octreeInit/Level/Advance/Permute.comp` sind ein guter Start, aber **ihr
  Layout passt nicht zu `Structures.h`** (siehe Abschnitt 3).

### Variante B: Morton-Codes + LBVH (Skalierungspfad)

- Morton-Code pro Atom (30 Bit), Radix-Sort, danach Karras-Baumaufbau.
- Vorteile: weniger Dispatches, bessere Parallelität, skaliert auf Millionen
  Atome.
- Nachteile: deutlich mehr Implementierungsaufwand (stabiler Radix-Sort,
  LCP-Baumaufbau, anderer Traversierungs-Code).

**Empfehlung:** Mit Variante A starten. Wenn die Force-Zeit bei großen
Atomzahlen dominiert, auf B gwechseln. Die Datenlayouts und der Force-Pass aus
A bleiben größtenteils gültig.

## 3. Datenlayout: eine einzige Quelle der Wahrheit

### 3.1 Das aktuelle Problem

Die alten Shader gehen von folgenden Größen aus:

- `AtomData` = 40 Byte (9 Floats + `parent`)
- `BranchData` = 88 Byte (`min`, `atomsOffset`, `atomsSize[8]`,
  `branchesOffset`, `branchSize[8]`, `parent`)

Die aktuellen C++-Strukturen in `Structures.h` sind aber:

- `Simulation::Atom` = **48 Byte** (`pos`, `vel`, `acc`, `mass`, `epot`, `parent`)
- `Simulation::Branch` = **112 Byte** (`boxOffset`, `box`, `com`,
  `atomsOffset`, `atomsSize[8]`, `branchIds[8]`, `parent`, `mass`)

Die `static_assert`s in `Structures.h` sind auskommentiert. Genau hier entstehen
die klassischen Fehler: Der Shader liest `mass` dort, wo in Wirklichkeit
`parent` liegt, oder die Array-Strides verschieben sich.

Da du die Shader ohnehin neu schreibst: Definiere zuerst das GPU-Layout, dann
C++ und GLSL exakt danach. Verwende **nur skalare Mitglieder** (`float`, `uint`)
in den GPU-Strukturen. `vec3` hat im std430-Layout 16-Byte-Alignment und
16-Byte-Stride in Arrays; Skalare sind dicht gepackt und vorhersagbar.

### 3.2 Vorgeschlagenes Atom-Layout (48 Byte)

`Simulation::Atom` kann unverändert weiterverwendet werden, wenn das GLSL-Layout
dazu passt:

```cpp
struct Atom
{
    float    px, py, pz;   //  0..11
    float    vx, vy, vz;   // 12..23
    float    ax, ay, az;   // 24..35
    float    mass;         // 36
    float    epot;         // 40
    uint32_t parent;       // 44
};
static_assert(sizeof(Atom) == 48);
static_assert(offsetof(Atom, mass)   == 36);
static_assert(offsetof(Atom, epot)   == 40);
static_assert(offsetof(Atom, parent) == 44);
```

GLSL:

```glsl
struct AtomData
{
    float px, py, pz;
    float vx, vy, vz;
    float ax, ay, az;
    float mass;
    float epot;
    uint  parent;
};
```

`epot` kann entfallen, wenn keine Energie-Diagnose gebraucht wird. Dann ist das
Atom 44 Byte groß; die Shader müssen aber überall mitziehen.

### 3.3 Vorgeschlagenes Branch-Layout (88 Byte, mit Bitmaske)

Statt acht direkter Kind-IDs speicherst du eine Bitmaske und einen
zusammenhängenden Kinder-Block. Das spart 24 Byte pro Branch und damit
Bandbreite im Force-Pass – dort ist Bandbreite der Flaschenhals.

```cpp
struct Branch
{
    float    minX, minY, minZ;      //  0..11
    float    sizeX, sizeY, sizeZ;   // 12..23
    float    comX, comY, comZ;      // 24..35
    float    mass;                  // 36
    uint32_t atomsOffset;           // 40
    uint32_t branchesOffset;        // 44  erster Kind-Branch
    uint32_t childMask;             // 48  Bit o = Oktant o ist ein Kind-Branch
    uint32_t parent;                // 52  (octant << 29) | parentBranch
    uint32_t atomsSize[8];          // 56..87
};
static_assert(sizeof(Branch) == 88);
```

Kind-ID für Oktant `o`:

```glsl
uint childId(uint o)
{
    return b.branchesOffset + bitCount(b.childMask & ((1u << o) - 1u));
}
bool isChild(uint o) { return (b.childMask & (1u << o)) != 0u; }
```

`bitCount` ist in GLSL 4.50 Core verfügbar. Die Kinder eines Branches werden
zusammenhängend allokiert; `branchesOffset + rank` ist die ID.

Wenn dir die Bitmasken-Logik zu viel ist, nimm für den ersten Durchlauf acht
direkte `childIds[8]`. Das Layout ist dann 112 Byte und der Force-Pass etwas
einfacher, aber langsamer.

### 3.4 Frontier-Knoten (40 Byte)

Identisch zum vorhandenen `OctreeNode` in `Inizialiser.cpp`:

```cpp
struct Node
{
    uint32_t branch;    //  0
    uint32_t begin;     //  4  Start in der sortierten Atomordnung
    uint32_t end;       //  8
    uint32_t depth;     // 12
    float    minX, minY, minZ;    // 16..27
    float    sizeX, sizeY, sizeZ; // 28..39
};
static_assert(sizeof(Node) == 40);
```

### 3.5 Zähler und Level-Metadaten

Beide Strukturen beginnen mit einem gültigen
`VkDispatchIndirectCommand` (`{x, 1, 1}`), damit der Host sie direkt für
`vkCmdDispatchIndirect` verwenden kann.

```cpp
struct Counters
{
    uint32_t levelCount;   //  0  groupCountX für den Level-Pass
    uint32_t oneY;         //  4  immer 1
    uint32_t oneZ;         //  8  immer 1
    uint32_t nextCount;    // 12
    uint32_t branchAlloc;  // 16
    uint32_t pad[3];       // 20..31
};
static_assert(sizeof(Counters) == 32);

struct Level
{
    uint32_t groupCountX;  //  0  = branchCount (COM-Pass)
    uint32_t groupCountY;  //  4  immer 1
    uint32_t groupCountZ;  //  8  immer 1
    uint32_t branchBegin;  // 12
    uint32_t branchCount;  // 16
    uint32_t nodeCount;    // 20
    uint32_t pad[2];       // 24..31
};
static_assert(sizeof(Level) == 32);
```

`parent`-Sentinel: `0xFFFFFFFFu`. Branch-IDs müssen kleiner als
`0x1FFFFFFFu` sein (29 Bit). Das ist bei realistischen Atomzahlen gegeben.

## 4. Buffer- und Speicherplan

### 4.1 Buffer-Liste

Alle Buffer werden einmalig mit einer festen Kapazität angelegt; pro Schritt
wird nur Inhalt überschrieben. `atomCount` bleibt während der Simulation
konstant (keine Ein-/Ausgänge von Teilchen), das vereinfacht die
Kapazitätsplanung erheblich.

| Buffer | Größe | Usage | Inhalt |
|---|---|---|---|
| `atoms` | `N * 48` | STORAGE, TRANSFER_DST, TRANSFER_SRC | Position, Velocity, Acc, Masse, `parent` |
| `order` | `N * 4` | STORAGE | Permutation: `order[slot] = atomId` |
| `branches` | `B * 88` | STORAGE | Oktree-Branches, Index 0 = Wurzel |
| `frontier[2]` | `F * 40` | STORAGE | Knoten der aktuellen/nächsten Ebene (Ping-Pong) |
| `counters` | `32` | STORAGE, INDIRECT | Level-Zähler + indirekte Dispatch-Größe |
| `levels` | `L * 32` | STORAGE, INDIRECT | Pro Ebene: Branch-Range + COM-Dispatch |
| `params` | Push-Constant | – | `N`, `theta`, `dt`, `level`, `frontierIndex` … |

Kapazitäten (großzügig, aber billig):

```cpp
const uint32_t N = atomCount;
const uint32_t B = std::max(1u, N);                 // Branches <= Atome
const uint32_t F = std::max(2u, N / 2u + 2u);       // Frontier pro Ebene
const uint32_t L = 24;                              // max. Baumtiefe
```

Bei 100k Atomen sind das ca. 4,8 MB Atome + 8,8 MB Branches + 4 MB Frontier –
unkritisch. `B = N` reicht, weil ein Branch mit nur einem Atom kein Kind-Branch
mehr erzeugt; bei `kMaxAtomsPerLeaf = 1` ist die Branch-Zahl sogar deutlich
kleiner. Sicherheitshalber kannst du `B = N` lassen und die Allokation im
Shader gegen `B` prüfen (Debug-Ausgabe über einen Fehlerzähler).

### 4.2 Warum ein `order`-Array statt Permutation

Die CPU permutiert die Atome selbst, damit die Ranges kontiguierlich sind. Auf
der GPU kostet das einen zusätzlichen Scatter-Pass über alle Atome plus einen
zweiten Atom-Buffer (Ping-Pong), und der Force-Pass müsste danach wieder über
`order` indirekt lesen. Stattdessen:

- Atome bleiben an ihrem ursprünglichen Index.
- `order[slot]` sagt, welches Atom an diesem Slot liegt.
- Der Counting-Scatter schreibt nur `order` um (4 Byte pro Atom statt 48).
- Force- und COM-Pass lesen `atom = atoms[order[slot]]`.

Das ist ein zusätzlicher Indirektionsschritt, aber `order` ist klein und bleibt
im Cache. Der Permute-Pass der alten Shader entfällt komplett.

### 4.3 Descriptor-Strategie

Ein häufiger Vulkan-Fehler: Ein Descriptor-Set wird zwischen zwei Dispatches im
selben Command-Buffer neu beschrieben. Das ist ohne `VK_KHR_descriptor_update_template`
und passende Synchronisation nicht erlaubt und führt zu undefiniertem Verhalten.

Deshalb: **Alle Descriptor-Sets einmalig beim Anlegen erzeugen und nie wieder
beschreiben.** Variabilität pro Schritt/Pass läuft ausschließlich über
Push-Constants.

Vorschlag: ein Set pro Pass-Familie.

- Set 0: `atoms`, `order`, `branches`, `frontier[0]`, `frontier[1]`,
  `counters`, `levels` – für alle Baum-Pässe.
- Set 1: `atoms`, `order`, `branches` – für COM/Force/Integrate.

Wenn du mit einem einzigen Set arbeitest, ist das auch okay, solange alle
verwendeten Buffer gleichzeitig gebunden sind. Die Trennung erleichtert aber
das Debuggen mit RenderDoc.

Push-Constant-Layout (einheitlich, 32 Byte):

```cpp
struct SimPush
{
    uint32_t atomCount;
    uint32_t level;         // aktuelle Baumtiefe
    uint32_t frontierSrc;   // 0 oder 1 (Ping-Pong)
    uint32_t orderIndex;    // 0 oder 1 (Ping-Pong der Atomordnung)
    uint32_t maxDepth;
    float    theta;
    float    dt;
    float    boxHalf;
};
static_assert(sizeof(SimPush) == 32);
```

### 4.4 Indirekte Dispatches

Zwei Pässe kennen ihre Arbeitsmenge erst auf der GPU:

- **Level-Pass:** Anzahl der Knoten der aktuellen Ebene.
- **COM-Pass:** Anzahl der Branches dieser Ebene.

Beide lesen ihre `VkDispatchIndirectCommand` aus einem Storage-Buffer. Dafür
gilt:

1. Buffer mit `VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT`
   anlegen.
2. Nach dem Schreiben der Zähler eine Barriere einfügen:
   `srcStage = COMPUTE_SHADER`, `srcAccess = SHADER_WRITE`,
   `dstStage = DRAW_INDIRECT`, `dstAccess = INDIRECT_COMMAND_READ`.
3. `vkCmdDispatchIndirect(cmd, buffer, offset)` verwenden.

Die Zähler-Struktur beginnt bewusst mit `{x, 1, 1}`, damit Offset 0 direkt als
Dispatch-Kommando taugt. Für den COM-Pass liegt das Kommando in `levels[level]`
am Offset `level * 32`; die Felder `groupCountX/Y/Z` sind die ersten drei
`uint32_t`.

Wenn dein `ComputeContext` noch kein `dispatchIndirect` hat, ergänze:

```cpp
void ComputeContext::dispatchIndirect(VkBuffer buffer, VkDeviceSize offset)
{
    vkCmdDispatchIndirect(m_commandBuffer, buffer, offset);
}
```

und analog eine Variante von `computeBarrier()`, die zusätzlich
`INDIRECT_COMMAND_READ` als Ziel-Access setzt.

### 4.5 Speicher-Init und Reset pro Schritt

Ein `vkCmdFillBuffer` ist billiger als ein Compute-Shader zum Nullen:

- `counters` mit 0 füllen, dann im ersten Dispatch `{1,1,1}` und
  `branchAlloc = 1` (Wurzel reserviert) setzen.
- `levels` nicht nullen; jede Ebene überschreibt ihren eigenen Eintrag.
- `branches[0]` (Wurzel) vor dem Level-0-Pass initialisieren: Box = ganze
  Simulationsbox, `atomsOffset = 0`, `atomsSize[0] = N`, Rest 0,
  `childMask = 0`, `branchesOffset = 1`, `parent = 0xFFFFFFFF`.

Das Initialisieren der Wurzel kann ein winziger Compute-Shader mit einem
einzigen Invocation sein (`octreeInit.comp`), der auch `counters` setzt.

## 5. Pass-Reihenfolge pro Simulationsschritt

### 5.1 Integrationsschema

Der CPU-Pfad verwendet einen Predictor-Corrector mit bis zu 100
Korrektor-Iterationen, die jeweils einen kompletten Kraft-Durchlauf kosten. Das
ist auf der GPU zu teuer. Stattdessen: **Velocity Verlet mit genau einem
Kraft-Pass pro Schritt**.

Der Trick besteht darin, den Schritt mit dem halben Kick und dem Drift zu
beginnen und die Beschleunigung vom Ende des vorherigen Schritts
weiterzuverwenden:

```
v_half = v + 0.5 * a * dt
x_neu  = x + v_half * dt
--- Baum neu aufbauen, Kraft an x_neu berechnen -> a_neu ---
v_neu  = v_half + 0.5 * a_neu * dt
a      = a_neu
```

Damit gilt `x(t)`, `v(t)`, `a(t)` als konsistenter Zustand am Schrittende. Die
Trajektorie weicht vom CPU-Corrector ab, ist aber für kleine `dt` genauso
stabil und deutlich billiger. Wenn du exakt die CPU-Trajektorie brauchst, kannst
du später 2–3 Korrektor-Iterationen ergänzen; die Pass-Struktur bleibt gleich.

### 5.2 Reihenfolge

```
1. wrap            (Positionen in die periodische Box)
2. integratePos    (halber Kick + Drift, schreibt x und v_half)
3. treeInit        (Wurzel, counters, levels nullen)
4. für d = 0 .. maxDepth-1:
     a) levelPass(d)      indirekt, verarbeitet Frontier[d]
     b) advancePass(d)    schreibt Frontier[d+1], levels[d+1], counters
5. für d = maxDepth-1 .. 0:
     c) comPass(d)        indirekt über branches von Ebene d
6. forcePass       (ein Thread pro Atom, schreibt acc direkt neu)
7. integrateVel    (v += 0.5 * acc * dt)
8. optional: publish/readback
```

Wichtig: Der COM-Pass läuft **von der tiefsten Ebene zur Wurzel**, weil ein
Branch die COM seiner Kind-Branches braucht. Die Tiefe ist dynamisch, deshalb
dispatchst du fest `maxDepth` Ebenen und lässt leere Ebenen als
`groupCountX = 0` no-op laufen. Das kostet nur ein paar leere Dispatches.

`forcePass` darf `acc` **in-place überschreiben**, weil `integratePos` den
alten Wert vorher gelesen hat und `integrateVel` nur den neuen braucht. Damit
entfällt ein zweiter Beschleunigungs-Buffer und ein Copy-Pass.

### 5.3 Reset pro Schritt

`levels` enthält Werte vom vorherigen Schritt und muss vor dem Baumaufbau
genullt werden (768 Byte bei `L = 24`). Das erledigt `treeInit` mit oder ein
`vkCmdFillBuffer`:

```cpp
vkCmdFillBuffer(cmd, levelsBuffer, 0, L * sizeof(Level), 0);
```

`counters` wird von `treeInit` gesetzt:

```glsl
counters.levelCount  = 1;   // Wurzel
counters.oneY        = 1;
counters.oneZ        = 1;
counters.nextCount   = 0;
counters.branchAlloc = 1;   // Wurzel belegt Index 0
levels[0].groupCountX = 1;  // ein Branch auf Ebene 0
levels[0].branchBegin = 0;
levels[0].branchCount = 1;
levels[0].nodeCount   = 1;
```

### 5.4 Barrieren

Zwischen allen Compute-Pässen, die Buffer lesen, die ein vorheriger Pass
geschrieben hat, ist eine Barriere nötig. Ein Helper reicht:

```cpp
void ComputeContext::storageBarrier()
{
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 1, &b, 0, nullptr, 0, nullptr);
}
```

Zusätzlich nach jedem Pass, der `counters` oder `levels` schreibt und
unmittelbar danach indirekt dispatcht:

```cpp
b.dstAccessMask |= VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
dstStage          = VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT;
```

Konkret:

| Nach | Vor | Barriere |
|---|---|---|
| `wrap` | `integratePos` | storage (x) |
| `integratePos` | `treeInit`/`levelPass` | storage (x) |
| `levelPass(d)` | `advancePass(d)` | storage + indirect (counters) |
| `advancePass(d)` | `levelPass(d+1)` | storage + indirect |
| Baum fertig | `comPass` | storage + indirect (levels) |
| `comPass(d)` | `comPass(d-1)` | storage (Branches) |
| `comPass(0)` | `forcePass` | storage (Branches) |
| `forcePass` | `integrateVel` | storage (acc) |
| `integrateVel` | nächster Schritt | storage (Atome) |

Die `wrap`- und `integratePos`-Pässe können zu einem einzigen Pass
zusammengefasst werden, wenn `wrap` nur auf den neuen Positionen arbeitet:
erst rechnen, dann `x -= box * floor(x / box + 0.5)`. Das spart einen Dispatch
und eine Barriere.

### 5.5 Command-Buffer-Recording

Der Host zeichnet pro Schritt alles neu auf (kein persistentes Command-Buffer-
Recycling nötig, solange `maxDepth` fest ist). Der Ablauf ist rein sequenziell:

```cpp
ctx.begin();
recordWrapAndDrift();
recordTreeInit();
for (uint32_t d = 0; d < maxDepth; ++d) {
    ctx.dispatchIndirect(counters, 0);          // levelPass
    ctx.indirectBarrier();
    ctx.dispatchIndirect(counters, 0);          // advancePass
    ctx.indirectBarrier();
}
for (int d = int(maxDepth) - 1; d >= 0; --d) {
    ctx.dispatchIndirect(levels, d * sizeof(Level));  // comPass
    ctx.storageBarrier();
}
ctx.dispatch(forceGroups);      // forcePass
ctx.storageBarrier();
ctx.dispatch(integrateGroups);  // integrateVel
ctx.submitAndWait();
```

Wenn du mehrere Schritte ohne CPU-Sync ausführen willst, reicht ein
Command-Buffer mit einer Schleife über die Schritte und Barriers dazwischen;
die Descriptor-Sets bleiben unverändert.

## 6. Baumaufbau: die drei Build-Shader

Alle drei Shader arbeiten mit `local_size_x = 64`. Ein Workgroup-Aufruf
entspricht einem Frontier-Knoten. Die Frontier-Einträge werden über
`gl_WorkGroupID.x` adressiert, nicht über `gl_GlobalInvocationID`, damit die
Atom-Schleifen im Workgroup-Speicher kooperieren können.

Gemeinsame Bindings (Set 0):

```glsl
layout(set = 0, binding = 0, std430) buffer Atoms    { AtomData atoms[]; };
layout(set = 0, binding = 1, std430) buffer Order    { uint order[2][]; };  // zwei Ebenen
layout(set = 0, binding = 2, std430) buffer Branches { Branch branches[]; };
layout(set = 0, binding = 3, std430) buffer Frontier { Node frontier[2][]; };
layout(set = 0, binding = 4, std430) buffer Counters { uint counters[]; };
layout(set = 0, binding = 5, std430) buffer Levels   { Level levels[]; };

layout(push_constant) uniform Push {
    uint atomCount;
    uint level;
    uint frontierSrc;   // 0/1
    uint orderIndex;    // 0/1
    uint maxDepth;
    float theta;
    float dt;
    float boxHalf;
} pc;
```

`counters[]` wird als flaches Array interpretiert:
`counters[0] = levelCount`, `[1] = 1`, `[2] = 1`, `[3] = nextCount`,
`[4] = branchAlloc`.

Ein kleiner Helfer, den alle Build-Shader teilen:

```glsl
Node makeNode(uint branch, uint begin, uint end, uint depth,
              float minX, float minY, float minZ,
              float sizeX, float sizeY, float sizeZ)
{
    Node n;
    n.branch = branch; n.begin = begin; n.end = end; n.depth = depth;
    n.minX = minX; n.minY = minY; n.minZ = minZ;
    n.sizeX = sizeX; n.sizeY = sizeY; n.sizeZ = sizeZ;
    return n;
}
```

### 6.1 `octreeInit.comp`

Ein einziger Workgroup-Aufruf (`vkCmdDispatch(cmd, 1, 1, 1)`), Thread 0 macht
die Arbeit:

```glsl
void main()
{
    if (gl_GlobalInvocationID.x != 0u) return;

    counters[0] = 1u;  // levelCount = 1 (Wurzel)
    counters[1] = 1u;
    counters[2] = 1u;
    counters[3] = 0u;  // nextCount
    counters[4] = 1u;  // branchAlloc, Wurzel = 0

    Branch root;
    root.minX = -pc.boxHalf; root.minY = -pc.boxHalf; root.minZ = -pc.boxHalf;
    root.sizeX = 2.0 * pc.boxHalf; // analog Y/Z
    root.comX = 0.0; root.comY = 0.0; root.comZ = 0.0;
    root.mass = 0.0;
    root.atomsOffset = 0u;
    root.branchesOffset = 1u;
    root.childMask = 0u;
    root.parent = 0xFFFFFFFFu;
    for (int o = 0; o < 8; ++o) root.atomsSize[o] = (o == 0) ? pc.atomCount : 0u;
    branches[0] = root;

    frontier[0][0] = makeNode(0u, 0u, pc.atomCount, 0u,
                              root.minX, root.minY, root.minZ,
                              root.sizeX, root.sizeY, root.sizeZ);

    levels[0].groupCountX = 1u;
    levels[0].groupCountY = 1u;
    levels[0].groupCountZ = 1u;
    levels[0].branchBegin = 0u;
    levels[0].branchCount = 1u;
    levels[0].nodeCount   = 1u;
}
```

Die `order`-Buffer müssen vor dem ersten Schritt mit der Identität gefüllt
werden (`order[0][i] = i`), einmalig beim Anlegen.

### 6.2 `octreeLevel.comp`

Verarbeitet genau einen Knoten `n = frontier[src][gl_WorkGroupID.x]`.

```glsl
shared uint sCount[8];
shared uint sOffset[8];    // exklusive Präfixsumme
shared uint sCursor[8];    // Scatter-Zeiger
shared uint sChild[8];     // Kind-Branch-ID oder 0xFFFFFFFF
shared uint sBase;

void main()
{
    uint gid = gl_WorkGroupID.x;
    if (gid >= counters[0]) return;

    Node n = frontier[pc.frontierSrc][gid];
    Branch b = branches[n.branch];

    if (gl_LocalInvocationIndex < 8u) {
        sCount[gl_LocalInvocationIndex] = 0u;
        sChild[gl_LocalInvocationIndex] = 0xFFFFFFFFu;
    }
    barrier();

    // 1) Oktanten zaehlen
    vec3 center = vec3(b.minX + b.sizeX * 0.5,
                       b.minY + b.sizeY * 0.5,
                       b.minZ + b.sizeZ * 0.5);
    for (uint i = n.begin + gl_LocalInvocationIndex; i < n.end; i += 64u) {
        vec3 p = atomPos(order[pc.frontierSrc][i]);
        uint o = octant(p, center);
        atomicAdd(sCount[o], 1u);
    }
    barrier();

    // 2) Praefixsumme und Kind-Allokation (Thread 0)
    if (gl_LocalInvocationIndex == 0u) {
        uint sum = 0u, childCount = 0u;
        for (uint o = 0u; o < 8u; ++o) {
            sOffset[o] = sum;
            sum += sCount[o];
            // Ein Oktant mit genau einem Atom wird direkt zum Leaf.
            if (sCount[o] > 1u && pc.level + 1u < pc.maxDepth) ++childCount;
        }
        sBase = atomicAdd(counters[4], childCount); // zusammenhängender Block
        branches[n.branch].branchesOffset = sBase;
        branches[n.branch].childMask = 0u;
        for (uint o = 0u; o < 8u; ++o)
            branches[n.branch].atomsSize[o] = sCount[o];
    }
    barrier();

    // 3) Kind-Branches initialisieren, parallel ueber die 8 Oktanten
    if (gl_LocalInvocationIndex < 8u) {
        uint o = gl_LocalInvocationIndex;
        if (sCount[o] > 1u && pc.level + 1u < pc.maxDepth) {
            uint rank = 0u;
            for (uint k = 0u; k < o; ++k)
                if (sCount[k] > 1u) ++rank;
            uint id = sBase + rank;
            sChild[o] = id;

            Branch c;
            c.minX = b.minX + ((o & 1u) ? b.sizeX * 0.5 : 0.0);
            c.minY = b.minY + ((o & 2u) ? b.sizeY * 0.5 : 0.0);
            c.minZ = b.minZ + ((o & 4u) ? b.sizeZ * 0.5 : 0.0);
            c.sizeX = b.sizeX * 0.5; // Y/Z analog
            c.comX = 0.0; c.comY = 0.0; c.comZ = 0.0;
            c.mass = 0.0;
            c.atomsOffset = n.begin + sOffset[o];
            c.branchesOffset = 0u;
            c.childMask = 0u;
            c.parent = (o << 29) | n.branch;
            branches[id] = c;

            atomicOr(branches[n.branch].childMask, 1u << o);
        }
        sCursor[o] = sOffset[o];
    }
    barrier();

    // 4) Atome streuen (Counting-Scatter) und parent setzen
    for (uint i = n.begin + gl_LocalInvocationIndex; i < n.end; i += 64u) {
        uint atomId = order[pc.frontierSrc][i];
        vec3 p = atomPos(atomId);
        uint o = octant(p, center);
        uint slot = atomicAdd(sCursor[o], 1u);
        order[pc.frontierSrc ^ 1u][n.begin + slot] = atomId;

        uint leaf = (sChild[o] != 0xFFFFFFFFu) ? sChild[o] : n.branch;
        atoms[atomId].parent = (o << 29) | leaf;
    }
    barrier();
}
```

Wichtige Punkte:

- Der Scatter schreibt in den **anderen** `order`-Buffer. In-place wäre ein
  Race, weil Quell- und Zielbereich identisch sind.
- `sChild[o] == 0xFFFFFFFF` bedeutet: Oktant ist ein Ein-Atom-Leaf, dessen
  Parent-Branch `n.branch` ist. Atome in diesem Oktant werden nie wieder
  angefasst.
- `childMask` wird per `atomicOr` gesetzt, weil Threads parallel schreiben.
- Die Kind-Branches sind ab `sBase` zusammenhängend; die Rangberechnung
  entspricht `bitCount(childMask & ((1<<o)-1))`.
- Nach diesem Pass ist `frontier[src]` veraltet; `advance` baut `frontier[src^1]`.

### 6.3 `octreeAdvance.comp`

Schreibt die Frontier-Knoten der nächsten Ebene. Ein Thread pro
`(Knoten, Oktant)`: `gid = gl_GlobalInvocationID.x / 8`, `o = ... % 8`. Die
Dispatch-Größe ist fest `ceil(8 * F / 64)` Workgroups; überschüssige Threads
steigen über `gid >= counters[0]` aus.

```glsl
void main()
{
    uint flat = gl_GlobalInvocationID.x;
    uint gid  = flat / 8u;
    uint o    = flat % 8u;
    if (gid >= counters[0]) return;

    Node n = frontier[pc.frontierSrc][gid];
    Branch b = branches[n.branch];
    if (b.atomsSize[o] <= 1u) return;          // Leaf oder leer
    if (pc.level + 1u >= pc.maxDepth) return;  // Tiefenlimit: Multi-Atom-Leaf

    // Kind-ID ueber Bitmaske
    uint id = b.branchesOffset + bitCount(b.childMask & ((1u << o) - 1u));
    Branch c = branches[id];

    uint slot = atomicAdd(counters[3], 1u);    // nextCount
    frontier[pc.frontierSrc ^ 1u][slot] = makeNode(
        id, c.atomsOffset, c.atomsOffset + b.atomsSize[o], pc.level + 1u,
        c.minX, c.minY, c.minZ, c.sizeX, c.sizeY, c.sizeZ);
}
```

### 6.4 `octreeFinalize.comp` (ein Thread pro Ebene)

Berechnet die Branch-Range der nächsten Ebene deterministisch und schaltet die
Zähler weiter. Das ersetzt das fehleranfällige Schreiben von `levels` aus
`advance` heraus.

```glsl
void main()
{
    if (gl_GlobalInvocationID.x != 0u) return;

    uint d     = pc.level;
    uint begin = levels[d].branchBegin + levels[d].branchCount;
    uint end   = counters[4];                  // branchAlloc nach levelPass

    levels[d + 1u].branchBegin = begin;
    levels[d + 1u].branchCount = end - begin;
    levels[d + 1u].groupCountX = (end - begin + 63u) / 64u;  // Workgroups
    levels[d + 1u].groupCountY = 1u;
    levels[d + 1u].groupCountZ = 1u;
    levels[d + 1u].nodeCount   = counters[3];

    counters[0] = counters[3];                 // levelCount = nextCount
    counters[3] = 0u;
}
```

`begin` ist das Ende der Branches von Ebene `d`, also der Start der Kinder.
`end - begin` ist genau die Zahl der in `levelPass` neu allokierten Branches.

### 6.5 Der Ebenen-Loop auf dem Host

```cpp
uint32_t src = 0;
for (uint32_t d = 0; d < maxDepth; ++d) {
    push.level = d; push.frontierSrc = src;
    ctx.push(push);
    ctx.dispatchIndirect(counters, 0);        // levelPass
    ctx.indirectBarrier();

    ctx.push(push);                           // advance nutzt denselben src
    ctx.dispatch(advanceGroups);              // fest: ceil(8*F/64)
    ctx.indirectBarrier();

    ctx.push(push);
    ctx.dispatch(1, 1, 1);                    // finalize
    ctx.indirectBarrier();

    src ^= 1;
}
```

`resetCounters` ist ein 1-Thread-Dispatch oder ein kleines Compute-Shader-
Kommando; es darf nicht der Host sein, weil `counters` Device-lokal ist.
Alternativ schreibt `advance` die Werte direkt am Ende, wenn du die
Dispatch-Größe fest auf `8 * F` setzt und leere Gruppen früh aussteigen.

## 7. COM-, Kraft- und Integrations-Shader

### 7.1 Gemeinsame Helfer

```glsl
bool isChild(Branch b, uint o) {
    return (b.childMask & (1u << o)) != 0u;
}

uint childId(Branch b, uint o) {
    return b.branchesOffset + bitCount(b.childMask & ((1u << o) - 1u));
}

vec3 branchCenter(Branch b) {
    return vec3(b.minX + b.sizeX * 0.5,
                b.minY + b.sizeY * 0.5,
                b.minZ + b.sizeZ * 0.5);
}

vec3 atomPos(uint id) {
    return vec3(atoms[id].px, atoms[id].py, atoms[id].pz);
}

vec3 periodicDelta(vec3 a, vec3 b, float box) {
    vec3 x = b - a;
    float half = box * 0.5;
    if (x.x < -half) x.x += box;
    if (x.y < -half) x.y += box;
    if (x.z < -half) x.z += box;
    if (x.x >= half) x.x -= box;
    if (x.y >= half) x.y -= box;
    if (x.z >= half) x.z -= box;
    return x;
}
```

`enerGrad` wird **exakt** aus `CpuSimulator.cpp` übernommen. Nicht "verbessern",
sonst weichen die Trajektorien ab:

```glsl
vec4 enerGrad(vec3 x) {
    float r2 = dot(x, x) + 1e-10;
    float invR  = inversesqrt(r2);
    float invR3 = invR * invR * invR;
    float invR4 = invR3 * invR;
    float factor = (-2.0 * invR4 + invR3) * 4.0;
    float ePot   = (1.0 / r2 - invR) * 2.0;
    return vec4(x * factor, ePot);
}
```

### 7.2 `comPass.comp`

Ein Thread pro Branch der Ebene `pc.level`. Die Kind-Branches haben ihre COM
bereits, weil der Host die Ebenen von tief nach flach dispatcht.

```glsl
layout(local_size_x = 64) in;
layout(push_constant) uniform Push { ... uint orderIndex; ... } pc;

void main()
{
    Level lv = levels[pc.level];
    uint local = gl_GlobalInvocationID.x;
    if (local >= lv.branchCount) return;

    uint bIdx = lv.branchBegin + local;
    Branch b = branches[bIdx];

    float mass = 0.0;
    vec3  com  = vec3(0.0);
    uint  aId  = b.atomsOffset;

    for (uint o = 0u; o < 8u; ++o) {
        uint sz = b.atomsSize[o];
        if (sz == 0u) continue;

        if (sz == 1u) {
            uint id = order[pc.orderIndex][aId];
            float m = atoms[id].mass;
            mass += m;
            com  += atomPos(id) * m;
        } else if (isChild(b, o)) {
            Branch c = branches[childId(b, o)];
            mass += c.mass;
            com  += vec3(c.comX, c.comY, c.comZ) * c.mass;
        } else {
            // Multi-Atom-Leaf wegen Tiefenlimit: Atome direkt summieren.
            for (uint k = 0u; k < sz; ++k) {
                uint id = order[pc.orderIndex][aId + k];
                float m = atoms[id].mass;
                mass += m;
                com  += atomPos(id) * m;
            }
        }
        aId += sz;
    }

    if (mass > 0.0) com /= mass;
    b.mass = mass;
    b.comX = com.x; b.comY = com.y; b.comZ = com.z;
    branches[bIdx] = b;
}
```

Dispatch: `vkCmdDispatchIndirect(levels, level * sizeof(Level))`. `groupCountX`
muss `ceil(branchCount / 64)` sein (siehe `octreeFinalize`).

### 7.3 `forcePass.comp`

Ein Thread pro Atom, ein Kraft-Durchlauf. Die Traversierung ist die 1:1-
Portierung von `CpuSimulator::calculateAcceleration`: Start beim **eigenen
Leaf**, dann über die `parent`-Kette nach oben, wobei der eigene Oktant am Leaf
übersprungen wird.

```glsl
void main()
{
    uint atomId = gl_GlobalInvocationID.x;
    if (atomId >= pc.atomCount) return;

    Atom self = atoms[atomId];
    vec3 p    = atomPos(atomId);
    float m   = self.mass;
    float theta2 = pc.theta * pc.theta;

    uint leafId = self.parent & 0x1FFFFFFFu;
    uint ownOct = self.parent >> 29;
    Branch leaf = branches[leafId];

    // Bereich des eigenen Oktants (für den Multi-Atom-Fallback)
    uint ownBegin = leaf.atomsOffset;
    for (uint o = 0u; o < ownOct; ++o) ownBegin += leaf.atomsSize[o];
    uint ownCount = leaf.atomsSize[ownOct];

    vec3  acc  = vec3(0.0);
    float epot = 0.0;

    uint wIdx = leafId;
    Branch w  = leaf;
    uint oct  = 0u;
    uint offset = leaf.atomsOffset;

    while (true) {
        bool descended = false;

        for (; oct < 8u; ++oct) {
            // eigenen Oktanten am Leaf überspringen
            if (wIdx == leafId && oct == ownOct) {
                offset += w.atomsSize[oct];
                continue;
            }
            uint sz = w.atomsSize[oct];
            if (sz == 0u) continue;

            if (isChild(w, oct)) {
                Branch c = branches[childId(w, oct)];
                vec3 r = periodicDelta(p, vec3(c.comX, c.comY, c.comZ), pc.boxHalf * 2.0);
                vec3 d = vec3(c.sizeX, c.sizeY, c.sizeZ);
                float tet2 = dot(d, d) / max(dot(r, r), 1e-12);

                if (tet2 > theta2) {
                    wIdx = childId(w, oct);
                    w = c;
                    oct = 0u;
                    offset = w.atomsOffset;
                    descended = true;
                    break;
                }
                vec4 eg = enerGrad(r) * (m * c.mass);
                acc += eg.xyz; epot += eg.w;
            } else if (sz == 1u) {
                uint other = order[pc.orderIndex][offset];
                vec3 r = periodicDelta(p, atomPos(other), pc.boxHalf * 2.0);
                vec4 eg = enerGrad(r) * (m * atoms[other].mass);
                acc += eg.xyz; epot += eg.w;
            } else {
                // Multi-Atom-Leaf: paarweise gegen alle Atome
                for (uint k = 0u; k < sz; ++k) {
                    uint other = order[pc.orderIndex][offset + k];
                    vec3 r = periodicDelta(p, atomPos(other), pc.boxHalf * 2.0);
                    vec4 eg = enerGrad(r) * (m * atoms[other].mass);
                    acc += eg.xyz; epot += eg.w;
                }
            }
            offset += sz;
        }
        if (descended) continue;

        // Aufstieg über parent = (octant << 29) | branchId
        if (w.parent == 0xFFFFFFFFu) break;
        uint upOct  = w.parent >> 29;
        uint upIdx  = w.parent & 0x1FFFFFFFu;
        wIdx = upIdx;
        w    = branches[upIdx];
        oct  = upOct + 1u;
        offset = w.atomsOffset;
        for (uint o = 0u; o < oct; ++o) offset += w.atomsSize[o];
    }

    // Eigener Oktant wurde oben bewusst übersprungen. Bei einem Multi-Atom-
    // Leaf (Tiefenlimit) müssen diese Atome hier paarweise nachgeholt werden.
    if (ownCount > 1u) {
        for (uint k = 0u; k < ownCount; ++k) {
            uint other = order[pc.orderIndex][ownBegin + k];
            if (other == atomId) continue;
            vec3 r = periodicDelta(p, atomPos(other), pc.boxHalf * 2.0);
            vec4 eg = enerGrad(r) * (m * atoms[other].mass);
            acc += eg.xyz; epot += eg.w;
        }
    }

    atoms[atomId].ax = acc.x;
    atoms[atomId].ay = acc.y;
    atoms[atomId].az = acc.z;
    atoms[atomId].epot = epot;
}
```

Hinweise:

- `m * otherMass` entspricht exakt der CPU (`wait = atom.mass *
  other.mass`). Das ist streng genommen eine Kraft, keine Beschleunigung; für
  `mass == 1` ist beides identisch. Wenn du echte Massen willst, ersetze
  `m * c.mass` durch `c.mass` und ziehe die Energie separat mit
  `m * c.mass` mit.
- `tet2` nutzt die **Box-Diagonale im Quadrat**, nicht die Kantenlänge –
  genau wie `Math::dot(childBranch->box, childBranch->box)` auf der CPU.
- `theta` sollte deutlich größer als 0 sein (z. B. 0.5–1.0). Bei `theta = 0`
  wird jeder Branch aufgelöst und der Force-Pass wird O(N²).
- Der Multi-Atom-Fallback ist nur aktiv, wenn das Tiefenlimit greift oder
  `kMaxAtomsPerLeaf > 1` verwendet wird. Bei `maxDepth = 21` und 100k Atomen
  praktisch nie.

### 7.4 `integrate.comp`

Zwei kleine Shader oder ein gemeinsamer mit Push-Constant-Flag.

**Positionen (halber Kick + Drift + Wrap):**

```glsl
void main()
{
    uint i = gl_GlobalInvocationID.x;
    if (i >= pc.atomCount) return;

    Atom a = atoms[i];
    vec3 v = vec3(a.vx, a.vy, a.vz) + vec3(a.ax, a.ay, a.az) * (0.5 * pc.dt);
    vec3 x = vec3(a.px, a.py, a.pz) + v * pc.dt;

    // periodischer Wrap (identisch zu wrapPositions)
    float box = pc.boxHalf * 2.0;
    x -= box * floor(x / box + 0.5);

    a.px = x.x; a.py = x.y; a.pz = x.z;
    a.vx = v.x; a.vy = v.y; a.vz = v.z;
    atoms[i] = a;
}
```

**Geschwindigkeiten (zweiter halber Kick):**

```glsl
void main()
{
    uint i = gl_GlobalInvocationID.x;
    if (i >= pc.atomCount) return;

    Atom a = atoms[i];
    a.vx += a.ax * (0.5 * pc.dt);
    a.vy += a.ay * (0.5 * pc.dt);
    a.vz += a.az * (0.5 * pc.dt);
    atoms[i] = a;
}
```

Die Dispatch-Größe ist `ceil(N / 64)` Workgroups, fest und ohne Indirection.

## 8. Einbindung in die vorhandene Engine

### 8.1 `ComputeContext` erweitern

Die Klasse kann fast alles, was du brauchst. Es fehlen drei kleine Methoden:

```cpp
// ComputeContext.h
void dispatchIndirect(VkBuffer buffer, VkDeviceSize offset);
void indirectBarrier();   // storage write -> shader read + indirect read
void fillBuffer(VkBuffer buffer, VkDeviceSize offset,
                VkDeviceSize size, uint32_t value);
```

```cpp
// ComputeContext.cpp
void ComputeContext::dispatchIndirect(VkBuffer buffer, VkDeviceSize offset)
{
    if (!mIsRecording) return;
    vkCmdDispatchIndirect(mCommandBuffer, buffer, offset);
}

void ComputeContext::indirectBarrier()
{
    if (!mIsRecording) return;

    VkMemoryBarrier b{};
    b.sType         = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT |
                      VK_ACCESS_INDIRECT_COMMAND_READ_BIT;

    vkCmdPipelineBarrier(mCommandBuffer,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                         VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                         0, 1, &b, 0, nullptr, 0, nullptr);
}

void ComputeContext::fillBuffer(VkBuffer buffer, VkDeviceSize offset,
                                VkDeviceSize size, uint32_t value)
{
    if (!mIsRecording) return;
    vkCmdFillBuffer(mCommandBuffer, buffer, offset, size, value);
}
```

`fillBuffer` braucht auf dem Buffer
`VK_BUFFER_USAGE_TRANSFER_DST_BIT`. Ein `vkCmdFillBuffer` ist ein Transfer-
Kommando; danach ist eine Barriere von `TRANSFER_WRITE` nach
`SHADER_READ` nötig. Für 768 Byte `levels` ist das trotzdem billiger als ein
eigener Shader.

### 8.2 `GpuSimulator`: Kopfzeile

Die Klasse ersetzt den bisherigen `Simulator` nicht sofort; sie kann parallel
dazu existieren, bis der Compute-Pfad validiert ist.

```cpp
// src/Simulation/GpuSimulator.h
#pragma once

#include "Gpu/Buffer.h"
#include "Simulation/Parameter.h"

#include <array>
#include <cstdint>
#include <memory>

namespace Gpu { class VulkanEngine; class ComputeContext; }
namespace Gpu::Pipeline { class ComputePipeline; }

namespace Simulation {

class GpuSimulator
{
    using ComputePipeline = Gpu::Pipeline::ComputePipeline;

public:
    static constexpr uint32_t kLocalSize = 64;
    static constexpr uint32_t kMaxDepth  = 21;

    GpuSimulator(Parameter* param, Gpu::VulkanEngine* engine);
    ~GpuSimulator();

    GpuSimulator(const GpuSimulator&) = delete;
    GpuSimulator& operator=(const GpuSimulator&) = delete;

    bool init(uint32_t atomCount);   // Buffer + Pipelines + Upload
    bool step();                     // ein Simulationsschritt, blockierend
    bool readAtoms(std::vector<Atom>& out);  // nur fuer Tests

    const Gpu::Buffer& atomBuffer() const { return mAtoms; }

private:
    bool createBuffers();
    bool createPipelines();
    bool bindDescriptors();
    bool uploadInitialAtoms();

    void recordTree();
    void recordCom();
    void recordForces();
    void recordIntegration();

    Parameter*             mParameter{nullptr};
    Gpu::VulkanEngine*     mEngine{nullptr};
    Gpu::ComputeContext*   mCompute{nullptr};

    uint32_t mAtomCount{0};
    uint32_t mFrontierCapacity{0};

    Gpu::Buffer mAtoms{};
    Gpu::Buffer mOrder[2]{};
    Gpu::Buffer mBranches{};
    Gpu::Buffer mFrontier[2]{};
    Gpu::Buffer mCounters{};
    Gpu::Buffer mLevels{};
    Gpu::Buffer mStaging{};

    std::unique_ptr<ComputePipeline> mInit;
    std::unique_ptr<ComputePipeline> mLevel;
    std::unique_ptr<ComputePipeline> mAdvance;
    std::unique_ptr<ComputePipeline> mFinalize;
    std::unique_ptr<ComputePipeline> mCom;
    std::unique_ptr<ComputePipeline> mForce;
    std::unique_ptr<ComputePipeline> mIntegratePos;
    std::unique_ptr<ComputePipeline> mIntegrateVel;

    SimPush mPush{};
};

} // namespace Simulation
```

### 8.3 Buffer anlegen

```cpp
const VkDeviceSize atomBytes     = VkDeviceSize(mAtomCount) * sizeof(Atom);
const VkDeviceSize branchBytes   = VkDeviceSize(mAtomCount) * sizeof(Branch);
const VkDeviceSize frontierBytes = VkDeviceSize(mFrontierCapacity) * sizeof(Node);
const VkDeviceSize orderBytes    = VkDeviceSize(mAtomCount) * sizeof(uint32_t);

const VkBufferUsageFlags storage =
    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
    VK_BUFFER_USAGE_TRANSFER_DST_BIT |
    VK_BUFFER_USAGE_TRANSFER_SRC_BIT;

mAtoms    = factory.createBuffer(atomBytes, storage, true);
mOrder[0] = factory.createBuffer(orderBytes, storage, true);
mOrder[1] = factory.createBuffer(orderBytes, storage, true);
mBranches = factory.createBuffer(branchBytes, storage, true);
mFrontier[0] = factory.createBuffer(frontierBytes, storage, true);
mFrontier[1] = factory.createBuffer(frontierBytes, storage, true);
mCounters = factory.createBuffer(sizeof(Counters),
              storage | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, true);
mLevels   = factory.createBuffer(kMaxDepth * sizeof(Level),
              storage | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, true);
```

`createBuffer` aus `BufferFactory` legt bei Bedarf Speicher und Bind an; die
genaue Signatur steht in `BufferFactory.h`. Wichtig sind die Usage-Flags:
`INDIRECT_BUFFER_BIT` ist Pflicht für `vkCmdDispatchIndirect`, und
`TRANSFER_DST_BIT` für `vkCmdFillBuffer`/Upload.

Die `order`-Buffer initialisierst du einmal mit der Identität:

```cpp
std::vector<uint32_t> ident(mAtomCount);
std::iota(ident.begin(), ident.end(), 0u);
factory.copyBuffer(mOrder[0], ident.data(), orderBytes);
factory.copyBuffer(mOrder[1], ident.data(), orderBytes);
```

### 8.4 Pipelines und Descriptor-Sets

Alle Pipelines benutzen denselben Push-Constant-Block (32 Byte). Die
Bindings unterscheiden sich leicht:

| Pipeline | Bindings (Set 0) |
|---|---|
| `init` | `branches`, `frontier[0]`, `counters`, `levels` |
| `level` | `atoms`, `order[0]`, `order[1]`, `branches`, `frontier[0]`, `frontier[1]`, `counters` |
| `advance` | `frontier[0]`, `frontier[1]`, `branches`, `counters` |
| `finalize` | `counters`, `levels` |
| `com` | `atoms`, `order[0]`, `order[1]`, `branches`, `levels` |
| `force` | `atoms`, `order[0]`, `order[1]`, `branches` |
| `integratePos` / `integrateVel` | `atoms` |

Wenn dir diese Aufteilung zu fein ist: Ein einziges Set mit allen Bindings
funktioniert auch, solange jede Pipeline nur die Bindings deklariert, die sie
wirklich nutzt. Vulkan erlaubt ungenutzte Bindings im Layout, aber nicht im
Shader deklarierte Bindings ohne Layout-Eintrag.

Erzeugen:

```cpp
VkDescriptorSetLayoutBinding b{};
b.descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
b.descriptorCount = 1;
b.stageFlags      = VK_SHADER_STAGE_COMPUTE_BIT;

std::vector<VkDescriptorSetLayoutBinding> bindings(/* count */);
for (uint32_t i = 0; i < bindings.size(); ++i) {
    bindings[i] = b;
    bindings[i].binding = i;
}

mLevel = factory.createComputePipeline(shaderDir + "octreeLevel.spv",
                                       bindings.data(),
                                       uint32_t(bindings.size()),
                                       sizeof(SimPush));
```

Nach dem Erzeugen einmalig binden:

```cpp
mCompute->setStorageBuffer(*mLevel, 0, mAtoms.buffer());
mCompute->setStorageBuffer(*mLevel, 1, mOrder[0].buffer());
// ...
```

Danach nie wieder `setStorageBuffer` aufrufen. Der Ping-Pong-Index läuft über
`pc.frontierSrc` und `pc.orderIndex`.

### 8.5 Upload und Readback

Für den initialen Upload reicht ein Staging-Buffer plus
`vkCmdCopyBuffer`. `BufferFactory::copyBuffer` macht das bereits. Die
Atom-Positionen kommen aus derselben Verteilung wie im CPU-Pfad
(`Inizialiser`), damit beide Sims vergleichbar sind.

Readback für Tests:

```cpp
bool GpuSimulator::readAtoms(std::vector<Atom>& out)
{
    out.resize(mAtomCount);
    // copyBuffer: Device -> Staging, dann memcpy
    return mFactory.copyBufferToHost(mAtoms, out.data(), mAtomCount * sizeof(Atom));
}
```

Falls `BufferFactory` nur `copyBuffer` in eine Richtung hat, ergänze eine
`readBuffer`-Methode mit einem host-sichtbaren Staging-Buffer und
`vkCmdCopyBuffer` + `vkMapMemory`. Readback nur in Debug-Builds oder auf
Tastendruck, nicht pro Frame.

### 8.6 Der Schritt

```cpp
bool GpuSimulator::step()
{
    mPush.atomCount = mAtomCount;
    mPush.theta     = mParameter->theta.load(std::memory_order_relaxed);
    mPush.dt        = mParameter->dt.load(std::memory_order_relaxed);
    mPush.boxHalf   = 0.5f * mParameter->box.load(std::memory_order_relaxed);
    mPush.maxDepth  = kMaxDepth;

    if (!mCompute->begin()) return false;

    // 1) Positionen integrieren (halber Kick + Drift + Wrap)
    mCompute->bind(*mIntegratePos);
    mCompute->push(&mPush, sizeof(mPush));
    mCompute->dispatch(groups(mAtomCount));
    mCompute->computeBarrier();

    // 2) levels nullen, Baum initialisieren
    mCompute->fillBuffer(mLevels.buffer(), 0, kMaxDepth * sizeof(Level), 0);
    // Barriere TRANSFER_WRITE -> SHADER_READ/SHADER_WRITE
    mCompute->computeBarrier();

    mCompute->bind(*mInit);
    mPush.level = 0; mPush.frontierSrc = 0;
    mCompute->push(&mPush, sizeof(mPush));
    mCompute->dispatch(1);
    mCompute->indirectBarrier();

    // 3) Ebenen aufbauen
    uint32_t src = 0;
    for (uint32_t d = 0; d < kMaxDepth; ++d) {
        mPush.level = d; mPush.frontierSrc = src;
        mCompute->bind(*mLevel);
        mCompute->push(&mPush, sizeof(mPush));
        mCompute->dispatchIndirect(mCounters.buffer(), 0);
        mCompute->indirectBarrier();

        mCompute->bind(*mAdvance);
        mCompute->push(&mPush, sizeof(mPush));
        mCompute->dispatch(advanceGroups());
        mCompute->indirectBarrier();

        mCompute->bind(*mFinalize);
        mCompute->push(&mPush, sizeof(mPush));
        mCompute->dispatch(1);
        mCompute->indirectBarrier();

        src ^= 1u;
    }

    // 4) COM von tief nach flach
    for (int d = int(kMaxDepth) - 1; d >= 0; --d) {
        mPush.level = uint32_t(d);
        mCompute->bind(*mCom);
        mCompute->push(&mPush, sizeof(mPush));
        mCompute->dispatchIndirect(mLevels.buffer(), uint32_t(d) * sizeof(Level));
        mCompute->computeBarrier();
    }

    // 5) Kraft
    mPush.orderIndex = src;   // nach der letzten Ebene
    mCompute->bind(*mForce);
    mCompute->push(&mPush, sizeof(mPush));
    mCompute->dispatch(groups(mAtomCount));
    mCompute->computeBarrier();

    // 6) Geschwindigkeiten
    mCompute->bind(*mIntegrateVel);
    mCompute->push(&mPush, sizeof(mPush));
    mCompute->dispatch(groups(mAtomCount));

    return mCompute->submitAndWait();
}
```

`groups(n) = (n + kLocalSize - 1) / kLocalSize`.

Beachte: `mPush` muss **vor jedem Bind/Push vollständig** gesetzt sein, weil
`bind()` den Push-Offset zurücksetzt und der Shader den ganzen Block erwartet.
`orderIndex` gehört mit in `SimPush`; im obigen Struct aus Abschnitt 4.3 ist
noch Platz, oder du erweiterst es auf 36/40 Byte und passt die Shader an.

### 8.7 Threading und Lebensdauer

Der bestehende `Simulator` läuft auf einem eigenen Thread. Für den
`GpuSimulator` gilt dasselbe Muster:

- `start()` startet den Worker, `stop()` joint ihn.
- Der Worker besitzt den `ComputeContext` nicht; er kommt aus
  `VulkanEngine::computeContext()` und lebt länger.
- `submitAndWait()` pro Schritt ist für 60 Hz völlig ausreichend (bei 100k
  Atomen wenige Millisekunden). Wenn du mehrere Schritte pro Submit willst,
  entferne das Warten und syncce nur alle k Schritte; die Barriers zwischen
  den Pässen bleiben gleich.
- Beim Herunterfahren zuerst den Thread stoppen, dann Pipelines und Buffer
  freigeben. `ComputePipeline` gehört der `PipelineFactory`; `Gpu::Buffer`
  wird über `BufferFactory::destroyBuffer` freigegeben.

## 9. Umgesetzter Baumaufbau (`OctreeBuilder`)

Dieser Abschnitt dokumentiert den Stand, der tatsächlich läuft. Abschnitt 6
beschreibt weiterhin den Zielzustand (vier Shader, indirekte Dispatches); der
erste lauffähige Stand ist eine Teilmenge davon. Die Abweichungen stehen am
Ende des Abschnitts.

### 9.1 Dateien

| Datei | Aufgabe |
|---|---|
| `src/Simulation/shaders/octreeInit.comp` | Identitätspermutation, Root-Branch, Zähler-Reset |
| `src/Simulation/shaders/octreeLevel.comp` | ein Durchlauf für alle Branches einer Ebene |
| `src/Simulation/OctreeBuilder.h/.cpp` | Buffer, Pipelines, Ebenen-Loop, Readback |
| `src/Simulation/Structures.h` | `Node`, `Counters`, `kMaxLevels` (C++ und GLSL) |

`OctreeBuilder::build(atoms, atomCount, box)` schreibt `Atom::parent` in den
übergebenen Atom-Buffer und füllt `branches()`, `order()` und `levels()`.

### 9.2 Datenmodell

`Node` ist die Frontier-Zeile einer Ebene (36 Byte):

```cpp
struct Node
{
    uint32_t branch;    // Index in branches
    uint32_t begin;     // Start im order-Array
    uint32_t end;       // Ende im order-Array (exklusiv)
    float    minX, minY, minZ;
    float    sizeX, sizeY, sizeZ;
};
```

`begin`/`end` zeigen in `order`, nicht in `atoms`. Die Atome bleiben an ihrem
Index; nur die Reihenfolge der Indizes wird umsortiert. Das ist die zentrale
Invariante: Die Atom-Range eines Branches ist immer zusammenhängend, weil der
Scatter der vorherigen Ebene stabil ist.

`Counters` (264 Byte) enthält `branchAlloc`, `levelCount` und
`nextCount[kMaxLevels]`. Jede Ebene hat einen eigenen `nextCount`-Slot; damit
muss zwischen zwei Ebenen nichts zurückgesetzt werden.

### 9.3 Ein Workgroup pro Branch

Der Level-Pass dispatcht **eine Workgroup pro Branch** der aktuellen Ebene.
Level 0 ist kein Sonderfall: eine Workgroup bearbeitet den Root mit allen
Atomen. Die Threads laufen gestridet über die Range:

```glsl
for (uint i = begin + lid; i < end; i += 64u) { ... }
```

Damit braucht der Host keine Ranges und keine Oktanten zu kennen; er dispatcht
pro Ebene genau `nodeCount` Gruppen.

Der Ablauf in der Workgroup:

1. **Zählen:** Jede Invocation bestimmt den Oktanten ihres Atoms und zählt ihn
   per `atomicAdd` auf acht Shared-Memory-Bins. Acht Bins bei 64 Threads sind
   auf RDNA unkritisch. Parallel schreibt sie `Atom::parent`.
2. **Präfix + Kinder:** Thread 0 summiert die acht Zähler, legt die Kind-
   Branches an und schreibt die Frontier der nächsten Ebene.
3. **Scatter:** Alle Threads sortieren die Atomindizes stabil nach Oktant in
   `nextOrder`.

Die Oktantenbestimmung ist dieselbe wie auf der CPU:

```glsl
const uint o = uint(p.x >= center.x)
             | (uint(p.y >= center.y) << 1)
             | (uint(p.z >= center.z) << 2);
atomBuffer.atoms[atomId].parent = (o << 29) | branchId;
```

### 9.4 Kinder-Allokation

Pro Branch wird **ein** `atomicAdd` auf `counters.branchAlloc` gemacht:

```glsl
const uint base = atomicAdd(counterBuffer.counters.branchAlloc, childCount);
```

Die Kinder eines Parents liegen dadurch zusammenhängend bei `base + c`. Die
Reihenfolge der Parents innerhalb einer Ebene ist nicht deterministisch. Das
ist unkritisch, weil `Branch::branchIds[8]` absolute IDs speichert und der
Baum später ausschließlich über diese IDs traversiert wird.

Nebeneffekt: Die Branch-Nummerierung unterscheidet sich von Lauf zu Lauf und
von der CPU. Ein direkter Vergleich der IDs ist deshalb nicht sinnvoll; die
Struktur muss über den Oktantenpfad verglichen werden (siehe 9.6).

### 9.5 Der Ebenen-Loop

```cpp
mLevels.push_back({0u, 1u});          // Root
uint32_t nodeCount  = 1u;
uint32_t levelBegin = 1u;

while (nodeCount > 0u)
{
    // ... bind + push(nodeCount, level) + dispatch(nodeCount) + submitAndWait()

    Counters counters{};
    readCounters(counters);           // Host-Readback

    std::swap(order, nextOrder);
    std::swap(frontier, nextFrontier);

    mBranchCount = counters.branchAlloc;

    const uint32_t nextCount = counters.nextCount[level];
    if (nextCount == 0u) break;

    mLevels.push_back({levelBegin, mBranchCount});
    levelBegin = mBranchCount;
    nodeCount  = nextCount;
    ++level;
}
```

`mLevels[l] = {begin, end}` ist die Branch-Range der Ebene `l`;
`end - begin` ist die Knotenzahl dieser Ebene. `nextCount[level]` zählt die
Kinder der aktuellen Ebene, also die Knoten der nächsten Frontier.

Der Host-Readback ist bewusst der erste Schritt. `submitAndWait()` pro Ebene
ist ohnehin da, ein Map+Memcpy kostet kaum zusätzlich. Der saubere Weg wäre
`vkCmdDispatchIndirect` (Abschnitt 4.4); dafür fehlt `ComputeContext` noch
ein `dispatchIndirect`.

### 9.6 Der `size == 2`-Sonderfall

Bei genau zwei Atomen wird der Oktant relativ zum jeweils anderen Atom
bestimmt:

```glsl
const uint o     = uint(a.x >= b.x) | (uint(a.y >= b.y) << 1) | (uint(a.z >= b.z) << 2);
const uint other = (~o) & 7u;
```

Damit landen beide Atome garantiert in verschiedenen Oktanten. Ohne den Trick
können zwei Atome mit (fast) identischer Position im selben Oktanten bleiben
und der Baum splittet endlos. Der Fall wird von Thread 0 allein behandelt,
weil nur zwei Atome zu zählen und zu schreiben sind.

### 9.7 Verifikation

Getestet wurde gegen `CpuSimulator::buildTree()` mit derselben Atomverteilung.
Verglichen werden:

- Anzahl Ebenen und Branches pro Ebene,
- für jedes Atom der Oktantenpfad von Blatt bis Wurzel (die Branch-IDs dürfen
  abweichen, der Pfad nicht),
- dass `order` eine Permutation von `[0, atomCount)` ist.

Ergebnisse (AMD RX 6900 XT, RADV):

| Atome | Ebenen | Branches | Pfad-Abweichungen |
|---:|---:|---:|---:|
| 2 048 | 9–10 | ~950 | 0 |
| 100 000 | 12 | 45 351 | 0 |
| 1 000 000 | 13 | 453 070 | 0 |

Die Tiefe liegt damit sogar unter den erwarteten ~20. Der Testcode war
temporär und ist wieder entfernt; `OctreeBuilder` ist noch nicht in den
`Simulator` eingebunden.

### 9.8 Abweichungen von Abschnitt 6

- **`Node` ist 36 statt 40 Byte.** Das `depth`-Feld fehlt; die Tiefe ergibt
  sich aus dem Ebenen-Index des Loops.
- **`Counters` hat kein `VkDispatchIndirectCommand`-Layout.** Es gibt noch
  keinen indirekten Dispatch; der Host liest `nextCount` und dispatcht direkt.
- **Nur zwei Shader.** `octreeAdvance.comp` und `octreeFinalize.comp` sind
  nicht nötig, solange die Kinder-Allokation pro Branch atomic ist und der
  Host die Ebene weiterschaltet. COM- und Kraft-Pass folgen separat.
- **`Branch` ist die bestehende 112-Byte-Struktur** mit `branchIds[8]`, nicht
  die 88-Byte-Variante mit `childMask`/`branchesOffset`.

### 9.9 Nächste Schritte

1. `OctreeBuilder` in den Simulationsablauf einhängen (Renderer-Anbindung
   bleibt separat).
2. COM-Pass über `branches` (Abschnitt 7.2).
3. Kraft-Pass mit dem gepackten `Atom::parent` als Startknoten.
4. Optional: `dispatchIndirect` und ein deterministischer Scan statt
   `atomicAdd` pro Branch.

<!-- NEXT -->
