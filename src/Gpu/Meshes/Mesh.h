#pragma once

#include "Gpu/Buffer.h"
#include "Graphics/Vertices.h"

#include <vulkan/vulkan_core.h>

namespace Gpu 
{
    class VulkanEngine;
}

namespace Gpu::Meshes {

// Basisklasse fuer hochgeladene Geometrie (Vertex- und Index-Buffer).
//
// Die Klasse besitzt ihre Buffer selbst: Sie leiht sich die BufferFactory der
// Engine und gibt die Buffer im Destruktor wieder frei. Der Konstruktor merkt
// sich nur Engine und VertexFormat; die Daten laedt die abgeleitete Klasse in
// init(). init() wird bewusst nicht vom Konstruktor aufgerufen, weil dort der
// vtable der Ableitung noch nicht steht.
//
// mVertexFormat sagt, wie die Vertex-Daten im Buffer liegen. Renderer und
// PipelineFactory benutzen denselben Wert, damit Layout und Daten zusammen
// passen.
class Mesh
{
    protected:

        using VertexFormat = Graphics::VertexFormat;
        //--------------------------------------------------------------------------------------------------------------

    public:

        enum class MeshTyp
        {
            NoType       = 0,
            //TriangleMesh = 1,
            QuadMesh     = 2,
            CubeMesh     = 3
        };
        //--------------------------------------------------------------------------------------------------------------

        explicit Mesh(const VulkanEngine* engine, VertexFormat vertexFormat);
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

        // Gemeinsamer Upload-Weg fuer alle Meshes: Staging-Buffer anlegen,
        // Device-Buffer anlegen, kopieren, Staging freigeben. Genau diese
        // Schritte waren in QuadMesh und CubeMesh doppelt vorhanden.
        //
        // usage und dstAccess kommen vom Aufrufer (Vertex- oder Index-Buffer),
        // TRANSFER_DST setzt die Funktion selbst dazu. Fehler werden als
        // std::runtime_error gemeldet.
        void uploadBuffer
        (
            const void*       data,
            VkDeviceSize      size,
            VkBufferUsageFlags usage,
            VkAccessFlags     dstAccess,
            Buffer*           target
        );
        //--------------------------------------------------------------------------------------------------------------

        // Laedt Vertex-Daten hoch. size ist die Groesse in Bytes.
        void uploadVertices(const void* data, VkDeviceSize size);
        //--------------------------------------------------------------------------------------------------------------

        // Laedt Index-Daten hoch und merkt sich die Index-Anzahl. Die Indizes
        // sind uint16_t, passend zu VK_INDEX_TYPE_UINT16 im Renderer.
        void uploadIndices(const void* data, uint32_t count);
        //--------------------------------------------------------------------------------------------------------------

        const VulkanEngine* mEngine{nullptr};
        MeshTyp             mMeshTyp{MeshTyp::NoType};
        VertexFormat        mVertexFormat{VertexFormat::NoVertex};
        Buffer              mVertices{};
        Buffer              mIndices{};
        uint32_t            mIndexCount{0};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu::Meshes ---------------------------------------------------------------------------------------------
