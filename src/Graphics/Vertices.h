#pragma once

namespace Graphics {

/// @brief Defines how vertex memory is interpreted by the pipeline.
/// @details
/// This is the single source of truth for vertex layouts in the engine.
enum class VertexFormat 
{
    NoVertex         = 0b0000,
    RenderPVertex    = 0b0001,
    RenderPNVertex   = 0b0011,
    RenderPCVertex   = 0b0101,
    RenderPNTVertex  = 0b1011,
    RenderPTCVertex  = 0b1101,
    RenderPNTCVertex = 0b1111,
    TextureBit       = 0b1000
};
//----------------------------------------------------------------------------------------------------------------------

struct RenderPVertex
{
    // Offset  0
    float position[3];
};
//----------------------------------------------------------------------------------------------------------------------

struct RenderPNVertex
{
    // Offset  0
    float position[3];

    // Offset 12
    float normal[3];
};
//----------------------------------------------------------------------------------------------------------------------

struct RenderPCVertex
{
    // Offset  0
    float position[3];

    // Offset 12
    float color[3]; 
};
//----------------------------------------------------------------------------------------------------------------------

struct RenderPNTVertex
{
    // Offset  0
    float position[3];

    // Offset 12
    float normal[3];

    // Offset 24
    float texture[2];
};
// ---------------------------------------------------------------------------------------------------------------------

struct RenderPTCVertex
{
    // Offset  0
    float position[3];

    // Offset 12
    float texture[2];

    // Offset 20
    float color[3]; 
};
// ---------------------------------------------------------------------------------------------------------------------

struct RenderPNTCVertex
{
    // Offset  0
    float position[3];

    // Offset 12
    float normal[3];

    // Offset 24
    float texture[2];

    // Offset 32
    float color[3]; 
};
// ---------------------------------------------------------------------------------------------------------------------

// Ein Eintrag im Instanz-Buffer. Die Simulation schreibt ihn auf der GPU
// (publish.comp) aus Simulation::Output; der Renderer liest ihn als zweiten
// Vertex-Buffer mit VK_VERTEX_INPUT_RATE_INSTANCE.
//
// Achtung: Die Felder muessen exakt zu Simulation::Output passen (drei dicht
// gepackte vec3 = 36 Byte). Die Offsets stehen hier als Konstanten, damit
// PipelineFactory und Shader dieselbe Annahme benutzen.
struct RenderInstanceVertex
{
    // Offset  0
    float position[3];

    // Offset 12
    float velocity[3];

    // Offset 24
    float acceleration[3];
};
// ---------------------------------------------------------------------------------------------------------------------

} // namespace Gpu::Graphics -------------------------------------------------------------------------------------------