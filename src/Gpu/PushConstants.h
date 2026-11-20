#pragma once

#include <glm/glm.hpp>

namespace Gpu {

// Daten, die pro Draw als Push-Constants an den Vertex-Shader gehen.
//
// Warum Push-Constants und kein Uniform-Buffer: Es sind nur zwei Matrizen,
// also 128 Byte - genau das Minimum, das Vulkan fuer Push-Constants
// garantiert. Damit braucht es keinen zusaetzlichen Buffer, kein
// Descriptor-Set und kein Update pro Frame.
//
// Die Reihenfolge und Groesse muessen exakt zum push_constant-Block in
// renderPNTC.vert passen (std140: mat4 = 64 Byte, keine Luecken).
struct PushConstants
{
    glm::mat4 model;           // Offset  0: Objektmatrix (Modell -> Welt)
    glm::mat4 viewProjection;  // Offset 64: Projektion * View (Welt -> Clip)
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
