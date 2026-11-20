#pragma once

#include "Gpu/Pipeline/RenderPipeline.h"
#include "Gpu/Meshes/Mesh.h"
#include "Gpu/Rendering/Vertices.h"

#include <vulkan/vulkan_core.h>
#include <glm/glm.hpp>

#include <memory>

namespace Gpu 
{
    class VulkanEngine;
}

namespace Gpu::Rendering {

class Texture;

class RenderObject
{
    private:
    
        //using VertexFormat = Verte::VertexFormat;

    public:

        using Mesh        = Meshes::Mesh;
        using Pipeline    = Pipeline::RenderPipeline;

        using MeshPtr     = std::unique_ptr<Meshes::Mesh>;
        using TexturePtr  = std::unique_ptr<Texture>;
        using PipelinePtr = std::unique_ptr<Pipeline>;
        //--------------------------------------------------------------------------------------------------------------

        RenderObject(VulkanEngine* engine, Mesh::MeshTyp meshType, VertexFormat vertexType, const char* texturePath = nullptr);
        //--------------------------------------------------------------------------------------------------------------

        RenderObject(const RenderObject&) = delete;
        RenderObject(RenderObject&&) = delete;
        RenderObject& operator =(const RenderObject&) = delete;
        RenderObject& operator =(RenderObject&&) = delete;
        //--------------------------------------------------------------------------------------------------------------
 
        ~RenderObject();
        //--------------------------------------------------------------------------------------------------------------

        //const VulkanEngine* mEngine{nullptr};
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
        const glm::mat4& objectMatrix()                const {return mObjectMatrix;}
        void setObjectMatrix(const glm::mat4& matrix)        {mObjectMatrix = matrix;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        void createMesh(Mesh::MeshTyp meshType, VertexFormat vertexType);
        void createPipeline(VertexFormat vertexType);
        void createTexture(const char* path);
        //--------------------------------------------------------------------------------------------------------------

        // Legt das Set-Layout fuer den Combined-Image-Sampler an. Es passt zum
        // Layout, das PipelineFactory fuer texturierte Pipelines erzeugt.
        void createTextureDescriptorSetLayout();
        //--------------------------------------------------------------------------------------------------------------

        bool mIsValid{false};
        //--------------------------------------------------------------------------------------------------------------

        VulkanEngine*      mEngine{nullptr};
        MeshPtr            mMesh{nullptr};
        bool               mHasTexture{false};
        TexturePtr         mTexture{nullptr};
        //--------------------------------------------------------------------------------------------------------------
        
        // Einheitsmatrix: das Objekt steht unveraendert im Ursprung.
        glm::mat4          mObjectMatrix{1.0f};
        //--------------------------------------------------------------------------------------------------------------
        
        VkDescriptorSetLayout mTextureSetLayout{VK_NULL_HANDLE};
        PipelinePtr mPipeline{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------