#pragma once

#include "Gpu/Buffer.h"
#include "Gpu/BufferFactory.h"
#include "Gpu/Vertices.h"

#include <memory>
#include <vulkan/vulkan_core.h>

namespace Gpu {

// Basisklasse fuer hochgeladene Geometrie (Vertex- und Index-Buffer).
//
// Die Klasse besitzt ihre Buffer selbst: Sie legt sich eine eigene
// BufferFactory an und gibt die Buffer im Destruktor wieder frei. Der
// Konstruktor merkt sich nur Device, Command-Pool und Queue; die Daten laedt
// die abgeleitete Klasse in init(). init() wird bewusst nicht vom Konstruktor
// aufgerufen, weil dort der vtable der Ableitung noch nicht steht.
//
// mVertexFormat sagt, wie die Vertex-Daten im Buffer liegen. Renderer und
// PipelineFactory benutzen denselben Wert, damit Layout und Daten zusammen
// passen.
class Mesh
{
    using BufferFactoryPtr  = std::unique_ptr<BufferFactory>;

    public:

        enum class MeshTyp
        {
            NoType       = 0,
            TriangleMesh = 1,
            QuadMesh     = 2,
            CubeMesh     = 3
        };
        //--------------------------------------------------------------------------------------------------------------

        explicit Mesh
        (
            VkDevice device, 
            VkPhysicalDevice physicalDevice,
            VkCommandPool commandPool,
            VkQueue queue,
            VertexFormat vertexFormat
        );
        //--------------------------------------------------------------------------------------------------------------

        // Virtuell, weil ueber die Basisklasse geloescht werden darf (Mesh ist
        // polymorph). Ohne virtual waere das undefiniertes Verhalten.
        virtual ~Mesh();
        //--------------------------------------------------------------------------------------------------------------

        Mesh(const Mesh&) = delete;
        Mesh(Mesh&&) = delete;
        Mesh& operator =(const Mesh&) = delete;
        Mesh& operator =(Mesh&&) = delete;
        //--------------------------------------------------------------------------------------------------------------

        // Laedt die Geometrie in den Device-Speicher. Muss nach dem
        // Konstruieren genau einmal aufgerufen werden. Schlaegt das fehl,
        // wirft die Ableitung std::runtime_error.
        virtual void init() = 0;
        //--------------------------------------------------------------------------------------------------------------

        // Zeiger auf das Handle, weil vkCmdBindVertexBuffers ein Array von
        // VkBuffer erwartet (const VkBuffer*).
        const VkBuffer* vertexBuffer() const {return &mVertices.buffer;}
        //--------------------------------------------------------------------------------------------------------------

        VkBuffer indexBuffer()          const {return mIndices.buffer;}
        //--------------------------------------------------------------------------------------------------------------

        // Anzahl der Indizes fuer vkCmdDrawIndexed.
        uint32_t indexCount()           const {return mIndexCount;}
        //--------------------------------------------------------------------------------------------------------------

        MeshTyp typ()                   const {return mMeshTyp;}
        //--------------------------------------------------------------------------------------------------------------

        VertexFormat vertexFormat()     const {return mVertexFormat;}
        //--------------------------------------------------------------------------------------------------------------
    
    protected:

        BufferFactoryPtr mBufferFactory{nullptr};
        VkCommandPool    mCommandPool{VK_NULL_HANDLE};
        VkQueue          mQueue{VK_NULL_HANDLE};
        MeshTyp          mMeshTyp{MeshTyp::NoType};
        VertexFormat     mVertexFormat{VertexFormat::NoVertex};
        Gpu::Buffer      mVertices{};
        Gpu::Buffer      mIndices{};
        uint32_t         mIndexCount{0};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
