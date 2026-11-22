#pragma once

#include "Gpu/Pipeline/RenderPipeline.h"
#include "Gpu/Meshes/Mesh.h"
#include "Graphics/Vertices.h"
#include "Math/Math.h"
#include "Graphics/Geometry/GeometryDiscriptor.h"

#include <vulkan/vulkan_core.h>


#include <memory>

namespace Gpu 
{
    class VulkanEngine;
}

namespace Gpu::Rendering 
{
    class Texture;
}

namespace Graphics {

class RenderObject
{
    private:

        using Mesh        = Gpu::Meshes::Mesh;
        using Pipeline    = Gpu::Pipeline::RenderPipeline;
        using Texture     = Gpu::Rendering::Texture;
        using VulkanEngine= Gpu::VulkanEngine;
        using VertexFormat= VertexFormat;
        using Descriptor  = Graphics::Geometry::GeometryDiscriptor;

        using MeshPtr     = std::unique_ptr<Mesh>;
        using TexturePtr  = std::unique_ptr<Texture>;
        using PipelinePtr = std::unique_ptr<Pipeline>;
        //--------------------------------------------------------------------------------------------------------------

    public:

        RenderObject(const VulkanEngine* engine, const Descriptor& descriptor);
        //--------------------------------------------------------------------------------------------------------------

        RenderObject(const RenderObject&) = delete;
        RenderObject(RenderObject&&) = delete;
        RenderObject& operator =(const RenderObject&) = delete;
        RenderObject& operator =(RenderObject&&) = delete;
        //--------------------------------------------------------------------------------------------------------------
 
        ~RenderObject();
        //--------------------------------------------------------------------------------------------------------------

        bool            isValid()    const {return mIsValid;}
        const Mesh*     mesh()       const {return mMesh.get();}
        bool            hasTexture() const {return mHasTexture;}
        const Texture*  texture()    const {return mTexture.get();}
        const Pipeline* pipeline()   const {return mPipeline.get();}
        //--------------------------------------------------------------------------------------------------------------

        // Objektmatrix: beschreibt, wo und wie das Objekt in der Welt liegt
        // (Verschiebung, Drehung, Skalierung). Sie wird beim Zeichnen als
        // erste Matrix an den Vertex-Shader gegeben - Position und Normale
        // werden damit aus dem Modell- in den Weltraum gebracht.
        const Math::mat4& objectMatrix()                const {return mObjectMatrix;}
        void setObjectMatrix(const Math::mat4& matrix)        {mObjectMatrix = matrix;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        void createMesh(Descriptor::MeshTyp meshType, VertexFormat vertexType);
        void createPipeline(VertexFormat vertexType);
        void createTexture(const char* path);
        //--------------------------------------------------------------------------------------------------------------

        bool mIsValid{false};
        //--------------------------------------------------------------------------------------------------------------

        const VulkanEngine* mEngine{nullptr};
        MeshPtr             mMesh{nullptr};
        bool                mHasTexture{false};
        TexturePtr          mTexture{nullptr};
        //--------------------------------------------------------------------------------------------------------------
        
        // Einheitsmatrix: das Objekt steht unveraendert im Ursprung.
        Math::mat4          mObjectMatrix{Math::identity()};
        //--------------------------------------------------------------------------------------------------------------
        
        PipelinePtr mPipeline{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------