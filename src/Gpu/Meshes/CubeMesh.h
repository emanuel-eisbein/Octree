#pragma once

#include "Gpu/Meshes/Mesh.h"
#include "Gpu/Rendering/Vertices.h"

namespace Gpu::Meshes {

// Wuerfel aus sechs Vierecken (12 Dreiecke), zentriert im Ursprung mit
// Kantenlaenge 1. Die Geometrie liegt als RenderPNTCVertex vor: Position,
// Flaechennormale, Texturkoordinate und Farbe.
//
// 24 Vertices statt 8: Jede Seite braucht eigene Normalen und eigene
// Texturkoordinaten. Mit nur 8 geteilten Ecken wuerden sich die Normalen
// benachbarter Seiten mitteln, und die Textur liesse sich nicht pro Seite
// aufspannen.
class CubeMesh: public Mesh
{
    private:
    
        using VertexFormat = Rendering::VertexFormat;

    public:

        CubeMesh(VulkanEngine* engine, VertexFormat vertexFormat): Mesh(engine, vertexFormat) {}
        //--------------------------------------------------------------------------------------------------------------

        void init() override;
        //--------------------------------------------------------------------------------------------------------------

    private:

        void createVertexBuffer();
        void createIndexBuffer();
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu::Meshes ---------------------------------------------------------------------------------------------
