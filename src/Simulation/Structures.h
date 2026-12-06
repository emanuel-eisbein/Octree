// Klassischer Include-Guard statt #pragma once: glslc/glslangValidator
// unterstuetzen #pragma once nicht und warnen bei jedem Shader-Build.
#ifndef SIMULATION_STRUCTURES_H
#define SIMULATION_STRUCTURES_H

// Gemeinsames Datenlayout fuer C++ und GLSL.
//
// Der C++-Zweig benutzt Math::vec3 (glm::vec3). glm ist ohne
// GLM_FORCE_DEFAULT_ALIGNED_GENTYPES dicht gepackt, ein vec3 belegt also
// 12 Byte. GLSL richtet vec3 im std430-Layout dagegen auf 16 Byte aus und
// vergroessert damit auch den Stride in Arrays. Wuerde der Shader die
// C++-Struktur direkt mit vec3 nachbauen, laegen die Felder an anderen
// Offsets.
//
// Deshalb definiert der GLSL-Zweig dieselben Strukturen ausschliesslich mit
// skalaren float/uint-Mitgliedern. Das ist dicht gepackt und exakt
// vorhersagbar. Die static_asserts am Ende des C++-Zweigs nageln Groesse und
// Offsets fest: Wer ein Feld hinzufuegt oder umsortiert, muss beide Zweige
// anpassen, sonst bricht der Build.
//
// Shader binden die Datei per
//
//   #include "Simulation/Structures.h"
//
// ein. Dafuer muss der Include-Pfad auf src/ zeigen; CMakeLists.txt haengt
// -I${SOURCE_DIR} an den Shader-Compiler.

#ifdef __cplusplus
// =====================================================================================================================
// C++-Zweig
// =====================================================================================================================

#include "Math/Math.h"

namespace Simulation { //-----------------------------------------------------------------------------------------------


static constexpr const uint32_t OctantOffsetBitNumber = 8 * sizeof(uint32_t) - 3;
static constexpr const uint32_t OctantMask = 0b111 << OctantOffsetBitNumber;
static constexpr const uint32_t IndexMask = ~OctantMask; 
static constexpr const uint32_t MaxLevels = 32; 
static constexpr const uint32_t WorkGroubSize = 256;
//---------------------------------------------------------------------------------------------------------------------- 

struct Atom
{
    Math::vec3 pos{0};
    Math::vec3 vel{0};
    Math::vec3 acc{0};
    float      mass{1.f};
    float      epot{0.f};
    uint32_t   parent{0};
};
//----------------------------------------------------------------------------------------------------------------------

// Kompakter Branch der CPU-Referenz. Der GPU-Baum benutzt ein anderes,
// flacheres Layout (GpuBranch) und wird deshalb getrennt gehalten.
struct Branch
{
    Math::vec3 boxOffset{1.0};
    Math::vec3 box{1.0};
    Math::vec3 com{0};
    uint32_t   atomsOffset{0};
    uint32_t   atomsSize[8]{};
    uint32_t   branchIds[8]{};
    uint32_t   parent{0};
    float      mass{0};
};
//----------------------------------------------------------------------------------------------------------------------

// Layout von Branch im GLSL-Zweig. Der Shader arbeitet mit acht Oktanten und
// speichert den Beginn der Kind-Range sowie eine Oktanten-Maske.
//
// octantMask enthaelt in den unteren 8 Bit die Branch-Oktanten (Groesse > 1,
// haben einen Kind-Branch) und in den naechsten 8 Bit die Leaf-Oktanten
// (Groesse == 1). Ein leerer Oktant hat in beiden Masken kein Bit. Der
// Atom-Offset eines Oktanten wird beim Durchlaufen der Oktanten aus
// atomsOffset plus den Groessen der vorherigen Oktanten aufsummiert; damit
// braucht der Branch keine acht Offsets mehr.
//
// branchOffset ist der erste Kind-Branch; die Kinder eines Branches liegen
// zusammenhaengend in Oktant-Reihenfolge. Kinder werden nach ihren Parents
// allokiert, haben also immer groessere Indizes. Ein Schwerpunkt-Pass kann
// den Baum deshalb einfach von hinten nach vorne durchlaufen.
struct GpuBranch
{
    float    px{0.f};
    float    py{0.f};
    float    pz{0.f};
    float    mass{0.f};
    float    boxLength{0.f};
    uint32_t atomsOffset{0};
    uint32_t atomsSize{0};
    uint32_t branchOffset{0};
    uint32_t octantMask{0};   // Bits 0-7: Branch-Oktanten, Bits 8-15: Leaf-Oktanten
    uint32_t parent{0};
};
//----------------------------------------------------------------------------------------------------------------------

// Parameter, die der Host vor jedem Compute-Pass setzt. currendLevel zeigt
// auf die Ebene, die find/count gerade bearbeiten.
struct Controls
{
    uint32_t nAtoms{0};
    uint32_t currendLevel{0};
    uint32_t currendOrder{0};
    float    boxX{0.f};
    float    boxY{0.f};
    float    boxZ{0.f};
};
//----------------------------------------------------------------------------------------------------------------------

// Zaehler eines Branches fuer den counting-Pass.
struct GpuCounters
{
    uint32_t offsetBranches{0};
    uint32_t sizeBranches{0};
    uint32_t sizeAtoms[8]{};
    uint32_t offsetAtoms[8]{};
};
//----------------------------------------------------------------------------------------------------------------------

struct Level
{
    uint32_t begin{0};
    uint32_t end{0};
};
//----------------------------------------------------------------------------------------------------------------------

// Ein Knoten der aktuellen Baumebene. Der Builder legt pro Ebene eine Liste
// dieser Records in einer Frontier an; der naechste Durchlauf bearbeitet sie.
//
// begin/end zeigen in das order-Array, nicht in atoms: Die Atome bleiben an
// ihrem Index, nur die Reihenfolge der Indizes wird umsortiert.
struct Node
{
    uint32_t branch{0};      // Index in branches
    uint32_t begin{0};       // Start im order-Array (inklusive)
    uint32_t end{0};         // Ende im order-Array (exklusiv)
    float    minX{0.f};      // minimale Ecke der Knotenbox
    float    minY{0.f};
    float    minZ{0.f};
    float    sizeX{0.f};     // Kantenlaengen der Knotenbox
    float    sizeY{0.f};
    float    sizeZ{0.f};
};
//----------------------------------------------------------------------------------------------------------------------

// Tiefenlimit. Bei 10^6 Atomen liegt die Tiefe praktisch bei ~20; 64 ist
// reichlich Reserve und macht das Counters-Layout statisch.
inline constexpr uint32_t kMaxLevels = 32;
//----------------------------------------------------------------------------------------------------------------------

// Globale Zaehler des Baumaufbaus.
//
// branchAlloc ist der naechste freie Branch-Index (startet bei 1, weil 0 der
// Root ist). nextCount[level] zaehlt die Knoten der naechsten Frontier; jeder
// Level hat einen eigenen Slot, damit zwischen zwei Ebenen nichts
// zurueckgesetzt werden muss.
struct Counters
{
    uint32_t branchAlloc{0};
    uint32_t levelCount{0};
    uint32_t nextCount[kMaxLevels]{};
};
//----------------------------------------------------------------------------------------------------------------------

struct Output
{
    Math::vec3 pos{};
    Math::vec3 vel{};
    Math::vec3 acc{};
};
//----------------------------------------------------------------------------------------------------------------------

// Die GPU-Shader (publish.comp, atoms2Octant.comp, ...) und
// Graphics::RenderInstanceVertex benutzen dasselbe Speicherlayout.
// Alle Mitglieder sind Skalare, deshalb sind die Groessen fest.
static_assert(sizeof(Atom) == 48, "Simulation::Atom must match the GLSL layout (48 bytes)");
static_assert(offsetof(Atom, vel)    == 12, "Simulation::Atom.vel offset");
static_assert(offsetof(Atom, acc)    == 24, "Simulation::Atom.acc offset");
static_assert(offsetof(Atom, mass)   == 36, "Simulation::Atom.mass offset");
static_assert(offsetof(Atom, epot)   == 40, "Simulation::Atom.epot offset");
static_assert(offsetof(Atom, parent) == 44, "Simulation::Atom.parent offset");

static_assert(sizeof(Branch) == 112, "Simulation::Branch must match the GLSL layout (112 bytes)");
static_assert(offsetof(Branch, box)          == 12, "Simulation::Branch.box offset");
static_assert(offsetof(Branch, com)          == 24, "Simulation::Branch.com offset");
static_assert(offsetof(Branch, atomsOffset)  == 36, "Simulation::Branch.atomsOffset offset");
static_assert(offsetof(Branch, atomsSize)    == 40, "Simulation::Branch.atomsSize offset");
static_assert(offsetof(Branch, branchIds)    == 72, "Simulation::Branch.branchIds offset");
static_assert(offsetof(Branch, parent)       == 104, "Simulation::Branch.parent offset");
static_assert(offsetof(Branch, mass)         == 108, "Simulation::Branch.mass offset");

static_assert(sizeof(GpuBranch) == 40, "Simulation::GpuBranch must match the GLSL Branch layout (40 bytes)");
static_assert(offsetof(GpuBranch, mass)         == 12, "Simulation::GpuBranch.mass offset");
static_assert(offsetof(GpuBranch, boxLength)    == 16, "Simulation::GpuBranch.boxLength offset");
static_assert(offsetof(GpuBranch, atomsOffset)  == 20, "Simulation::GpuBranch.atomsOffset offset");
static_assert(offsetof(GpuBranch, atomsSize)    == 24, "Simulation::GpuBranch.atomsSize offset");
static_assert(offsetof(GpuBranch, branchOffset) == 28, "Simulation::GpuBranch.branchOffset offset");
static_assert(offsetof(GpuBranch, octantMask)   == 32, "Simulation::GpuBranch.octantMask offset");
static_assert(offsetof(GpuBranch, parent)       == 36, "Simulation::GpuBranch.parent offset");

static_assert(sizeof(Controls) == 24, "Simulation::Controls must match the GLSL layout (24 bytes)");
static_assert(sizeof(GpuCounters) == 72, "Simulation::GpuCounters must match the GLSL Counters layout (72 bytes)");

static_assert(sizeof(Level) == 8, "Simulation::Level must match the GLSL layout");
static_assert(sizeof(Output) == 36, "Simulation::Output must match RenderInstanceVertex (36 bytes)");
static_assert(sizeof(Node) == 36, "Simulation::Node must match the GLSL layout (36 bytes)");
static_assert(offsetof(Node, sizeX) == 24, "Simulation::Node.sizeX offset");
static_assert(sizeof(Counters) == 8 + 4 * kMaxLevels, "Simulation::Counters must match the GLSL layout");
//----------------------------------------------------------------------------------------------------------------------

} // namespace Simulation ----------------------------------------------------------------------------------------------

#else
// =====================================================================================================================
// GLSL-Zweig (wird von glslc/glslangValidator gesehen)
// =====================================================================================================================


const uint OctantOffsetBitNumber = 32u - 3u;
const uint OctantMask = 0x7u << OctantOffsetBitNumber;
const uint IndexMask = ~OctantMask;
const uint WorkGroubSize = 256; 
//---------------------------------------------------------------------------------------------------------------------- 

// 48 Byte: 3x vec3 (je 12 Byte dicht) + mass + epot + parent.
struct Atom
{
    float px, py, pz;
    float vx, vy, vz;
    float ax, ay, az;
    float mass;
    float epot;
    uint  parent;
};

// 40 Byte. Entspricht GpuBranch im C++-Zweig. octantMask traegt in den
// unteren 8 Bit die Branch-Oktanten (Groesse > 1) und in den naechsten 8 Bit
// die Leaf-Oktanten (Groesse == 1).
struct Branch
{
    float px, py, pz;
    float mass;
    float boxLength;
    uint  atomsOffset;
    uint  atomsSize;
    uint  branchOffset;
    uint  octantMask;
    uint  parent;
};

struct Level
{
    uint begin;
    uint end;
};

// Muss exakt zu Simulation::Counters passen (8 + 4 * kMaxLevels Byte).
struct Counters
{
    uint offsetBranches;
    uint sizeBranches;
    uint sizeAtoms[8];
    uint offsetAtoms[8];
};

struct Controls
{
    uint nAtoms;
    uint currendLevel;
    uint currendOrder;
    float boxX, boxY, boxZ;
};

struct Output
{
    float px;
    float py;
    float pz;

    float vx;
    float vy;
    float vz;

    float ax;
    float ay;
    float az;
};

#endif // GLSL-Zweig

#endif // SIMULATION_STRUCTURES_H
