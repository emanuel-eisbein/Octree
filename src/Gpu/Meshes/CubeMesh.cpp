
#include "CubeMesh.h"
#include "Gpu/Meshes/Mesh.h"
#include "Gpu/Vertices.h"

#include <cstdint>
#include <iterator>
#include <stdexcept>

namespace {

// Wuerfel mit Kantenlaenge 1, Mittelpunkt im Ursprung. Je Seite vier Ecken,
// damit Normale und Texturkoordinate pro Flaeche stimmen.
//
// Die Reihenfolge innerhalb einer Seite ist so gewaehlt, dass die Dreiecke von
// aussen gegen den Uhrzeigersinn laufen (frontFace = COUNTER_CLOCKWISE). Je
// Seite gilt: Ecke 0 oben links, Ecke 1 oben rechts, Ecke 2 unten rechts,
// Ecke 3 unten links - gesehen von aussen auf die Flaeche.
//
// Die Farbe ist weiss, damit die Textur unveraendert durchkommt.
constexpr Gpu::RenderPNTCVertex kCubePNTC[] =
{
    // +X (rechts)
    { {  1.0f,  1.0f, -1.0f }, { 1.0f,  0.0f,  0.0f }, { 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  1.0f,  1.0f,  1.0f }, { 1.0f,  0.0f,  0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  1.0f, -1.0f,  1.0f }, { 1.0f,  0.0f,  0.0f }, { 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  1.0f, -1.0f, -1.0f }, { 1.0f,  0.0f,  0.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },

    // -X (links)
    { { -1.0f,  1.0f,  1.0f }, {-1.0f,  0.0f,  0.0f }, { 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { { -1.0f,  1.0f, -1.0f }, {-1.0f,  0.0f,  0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { { -1.0f, -1.0f, -1.0f }, {-1.0f,  0.0f,  0.0f }, { 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },
    { { -1.0f, -1.0f,  1.0f }, {-1.0f,  0.0f,  0.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },

    // +Y (oben)
     { { -1.0f, 1.0f,  1.0f }, { 0.0f,  1.0f,  0.0f }, { 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
     { {  1.0f, 1.0f,  1.0f }, { 0.0f,  1.0f,  0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  1.0f, 1.0f, -1.0f }, { 0.0f,  1.0f,  0.0f }, { 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },
    { { -1.0f, 1.0f, -1.0f }, { 0.0f,  1.0f,  0.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },

    // -Y (unten)
    { { -1.0f, -1.0f, -1.0f }, { 0.0f, -1.0f,  0.0f }, { 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  1.0f, -1.0f, -1.0f }, { 0.0f, -1.0f,  0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  1.0f, -1.0f,  1.0f }, { 0.0f, -1.0f,  0.0f }, { 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },
    { { -1.0f, -1.0f,  1.0f }, { 0.0f, -1.0f,  0.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },

    // +Z (vorne)
    { { -1.0f,  1.0f,  1.0f }, { 0.0f,  0.0f,  1.0f }, { 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { { -1.0f, -1.0f,  1.0f }, { 0.0f,  0.0f,  1.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  1.0f, -1.0f,  1.0f }, { 0.0f,  0.0f,  1.0f }, { 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  1.0f,  1.0f,  1.0f }, { 0.0f,  0.0f,  1.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },

    // -Z (hinten)
    { { -1.0f,  1.0f, -1.0f }, { 0.0f,  0.0f, -1.0f }, { 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  1.0f,  1.0f, -1.0f }, { 0.0f,  0.0f, -1.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f, 1.0f } },
    { {  1.0f, -1.0f, -1.0f }, { 0.0f,  0.0f, -1.0f }, { 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } },
    { { -1.0f, -1.0f, -1.0f }, { 0.0f,  0.0f, -1.0f }, { 0.0f, 1.0f }, { 1.0f, 1.0f, 1.0f } }
};
//----------------------------------------------------------------------------------------------------------------------

// Zwei Dreiecke pro Seite, jeweils aus den vier Ecken dieser Seite:
// 0-1-2 und 0-2-3.
constexpr uint16_t kCubeIndices[] =
{
     0,  1,  2,   0,  2,  3,   // +X
     4,  5,  6,   4,  6,  7,   // -X
     8,  9, 10,   8, 10, 11,   // +Y
    12, 13, 14,  12, 14, 15,   // -Y
    16, 17, 18,  16, 18, 19,   // +Z
    20, 21, 22,  20, 22, 23    // -Z
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------

using namespace Gpu::Meshes;

void CubeMesh::createVertexBuffer()
{
    // Der Wuerfel liegt bisher nur als PNTC vor. Weitere Formate koennen
    // spaeter analog zu QuadMesh ergaenzt werden.
    if (mVertexFormat != VertexFormat::RenderPNTCVertex)
    {
        throw std::runtime_error("CubeMesh: unsupported vertex format for the vertex buffer!");
    }

    uploadVertices(kCubePNTC, sizeof(kCubePNTC));
}
//----------------------------------------------------------------------------------------------------------------------

void CubeMesh::createIndexBuffer()
{
    uploadIndices(kCubeIndices, uint32_t(std::size(kCubeIndices)));
}
//----------------------------------------------------------------------------------------------------------------------

void CubeMesh::init()
{
    createVertexBuffer();
    createIndexBuffer();
    mMeshTyp = MeshTyp::CubeMesh;
}
//----------------------------------------------------------------------------------------------------------------------
