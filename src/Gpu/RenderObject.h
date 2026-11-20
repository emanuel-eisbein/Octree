#pragma once

#include <vulkan/vulkan_core.h>
#include <glm/glm.hpp>

#include <memory>

namespace Gpu 
{

namespace Pipeline
{
    class RenderPipeline;
}

namespace Meshes 
{
    class Mesh;
}

class Texture;
class VulkanEngine;


class RenderObject
{
    public:

        using MeshPtr     = std::unique_ptr<Meshes::Mesh>;
        using TexturePtr  = std::unique_ptr<Texture>;
        using PipelinePtr = std::unique_ptr<Pipeline::RenderPipeline>;
        //--------------------------------------------------------------------------------------------------------------

        RenderObject
        (
            VulkanEngine* engine,
            const char* texturePath = nullptr
        );
        
        ~RenderObject();
        //--------------------------------------------------------------------------------------------------------------

        // Objektmatrix: beschreibt, wo und wie das Objekt in der Welt liegt
        // (Verschiebung, Drehung, Skalierung). Sie wird beim Zeichnen als
        // erste Matrix an den Vertex-Shader gegeben - Position und Normale
        // werden damit aus dem Modell- in den Weltraum gebracht.
        const glm::mat4& objectMatrix() const {return mObjectMatrix;}
        void setObjectMatrix(const glm::mat4& matrix) {mObjectMatrix = matrix;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        void createMesh();
        //void createPipeline();
        void createTexture(const char* path);

        // Legt das Set-Layout fuer den Combined-Image-Sampler an. Es passt zum
        // Layout, das PipelineFactory fuer texturierte Pipelines erzeugt.
        void createTextureDescriptorSetLayout();
        //--------------------------------------------------------------------------------------------------------------

        VulkanEngine*      mEngine{nullptr};
        MeshPtr            mMesh{nullptr};
        TexturePtr         mTexture{nullptr};
        // Einheitsmatrix: das Objekt steht unveraendert im Ursprung.
        glm::mat4          mObjectMatrix{1.0f};
        VkDescriptorSetLayout mTextureSetLayout{VK_NULL_HANDLE};
        bool               mHasTexture{false};
        //PipelinePtr mPipeline{nullptr};
        //--------------------------------------------------------------------------------------------------------------

};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------