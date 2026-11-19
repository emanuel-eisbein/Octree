#pragma once

namespace Gpu {

/// @brief Defines how vertex memory is interpreted by the pipeline.
/// @details
/// This is the single source of truth for vertex layouts in the engine.
enum class VertexFormat 
{
    NoVertex         = 0,
    RenderPVertex    = 1,
    RenderPNVertex   = 2,
    RenderPCVertex   = 3,
    RenderPNTVertex  = 4,
    RenderPTCVertex  = 5,
    RenderPNTCVertex = 6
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

} // namespace Gpu -----------------------------------------------------------------------------------------------------