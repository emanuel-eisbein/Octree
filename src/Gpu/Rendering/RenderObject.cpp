
#include "RenderObject.h"

#include "Gpu/Meshes/Mesh.h"
#include "Gpu/VulkanEngine.h"
#include "Gpu/Rendering/Vertices.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/Pipeline/RenderPipeline.h"
#include "Gpu/Meshes/CubeMesh.h"
#include "Gpu/Meshes/QuadMesh.h"
#include "Gpu/Rendering/Texture.h"
#include <cassert>

// stb_image ist ein reiner C-Header (public domain) und wird hier genau einmal
// mit Implementierung eingebunden. Er dekodiert PNG/JPEG/... nach RGBA8 und
// braucht weder Qt noch eine zusaetzliche Bibliothek.
#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>

namespace 
{

// Besitzt die von stb_image gelieferten Pixel und gibt sie am Ende des Blocks
// wieder frei - auch wenn danach eine Exception geworfen wird.
using StbiPixels = std::unique_ptr<stbi_uc, decltype(&stbi_image_free)>;
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------

using namespace Gpu::Rendering;

RenderObject::RenderObject
(
    VulkanEngine* engine, 
    Mesh::MeshTyp meshType, 
    VertexFormat vertexType, 
    const char* texturePath
) : mEngine(engine)
{
    if (mEngine == nullptr || !mEngine->isValid()) 
    {
        mEngine  = nullptr;
        mIsValid = false;
        return;
    }

    createMesh(meshType, vertexType);
    createPipeline(vertexType);

    mIsValid = mPipeline->pipeline() != VK_NULL_HANDLE;

    mHasTexture = (unsigned(vertexType) & unsigned(VertexFormat::TextureBit));
    if(mHasTexture) createTexture(texturePath);
    
    
}
//----------------------------------------------------------------------------------------------------------------------

RenderObject::~RenderObject()
{
    assert(mEngine != nullptr && mEngine->isValid());

    // Reihenfolge: erst die Descriptor-Sets (stecken in der Textur), dann das
    // Layout, dann das Mesh. Alles muss das Device ueberleben.
    mTexture.reset(nullptr);

    if (mTextureSetLayout != VK_NULL_HANDLE)
    {
        vkDestroyDescriptorSetLayout(mEngine->device(), mTextureSetLayout, nullptr);
    }
    mTextureSetLayout = VK_NULL_HANDLE;

    mPipeline.reset(nullptr);

    mMesh.reset(nullptr);
    
    mEngine = nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

void RenderObject::createMesh(Mesh::MeshTyp meshType, VertexFormat vertexType)
{

    switch (meshType) 
    {
        case Meshes::Mesh::MeshTyp::QuadMesh:
        {
            mMesh = (std::make_unique<Meshes::QuadMesh>(mEngine, vertexType));
            break;
        }

        case Meshes::Mesh::MeshTyp::CubeMesh:
        {
            mMesh = (std::make_unique<Meshes::CubeMesh>(mEngine, vertexType));
            break;
        }

        default:
        {
            throw std::runtime_error(std::string("The mesh: %d is not implemented!\n", unsigned(meshType)));
        }
    }
    
    try
    {
        mMesh->init();
    }
    catch (const std::exception& error)
    {
        mMesh.reset(nullptr);
        throw std::runtime_error(std::string("Could not initialize the mesh: ") + error.what());
    }
}
//----------------------------------------------------------------------------------------------------------------------

void RenderObject::createPipeline(VertexFormat vertexType)
{
    auto* factory = mEngine->pipelineFactory();

    mPipeline = factory->createRenderPipeline
    (
        mEngine->renderShaderDir(),
        mEngine->renderPass(),
        mEngine->sampleCountFlagBits(),
        vertexType
    );

    if (!mPipeline)
    {
        throw std::runtime_error
        (
            std::string("Could not create the render pipeline for vertex format %d", int(vertexType))
        );
    }
}
//----------------------------------------------------------------------------------------------------------------------

void RenderObject::createTexture(const char* path)
{
    if (mEngine == nullptr || !mEngine->isValid())
    {
        throw std::runtime_error("RenderObject: cannot create a texture without a valid engine");
    }

    if (path == nullptr || path[0] == '\0')
    {
        throw std::runtime_error("RenderObject: no texture path given");
    }

    // Gewuenscht sind immer vier Kanaele (RGBA), egal ob die Datei RGB, Graustufen
    // oder bereits RGBA enthaelt. stb_image liefert die erste Bildzeile zuerst;
    // die Texturkoordinaten im QuadMesh gehen ebenfalls von oben aus.
    int width  = 0;
    int height = 0;

    stbi_uc* rawPixels = stbi_load(path, &width, &height, nullptr, STBI_rgb_alpha);

    if (rawPixels == nullptr)
    {
        const char* reason = stbi_failure_reason();

        std::string message = std::string("Could not load the texture: ") + path;
        if (reason != nullptr && reason[0] != '\0')
        {
            message += " (";
            message += reason;
            message += ")";
        }

        throw std::runtime_error(message);
    }

    StbiPixels pixels(rawPixels, &stbi_image_free);

    if (width <= 0 || height <= 0)
    {
        throw std::runtime_error(std::string("The texture has an invalid size: ") + path);
    }

    createTextureDescriptorSetLayout();

    mTexture = std::make_unique<Texture>(mEngine);

    if (!mTexture->create
    (
        pixels.get(),
        uint32_t(width),
        uint32_t(height),
        mTextureSetLayout
    ))
    {
        mTexture.reset(nullptr);
        throw std::runtime_error(std::string("Could not create the texture: ") + path);
    }
}
//----------------------------------------------------------------------------------------------------------------------

void RenderObject::createTextureDescriptorSetLayout()
{
    if (mTextureSetLayout != VK_NULL_HANDLE)
    {
        return;
    }

    if (mEngine == nullptr || !mEngine->isValid())
    {
        throw std::runtime_error("RenderObject: cannot create a descriptor set layout without a valid engine");
    }

    // Identisch zum Layout, das PipelineFactory fuer texturierte Pipelines
    // anlegt: ein Combined-Image-Sampler in Set 0, Binding 0. Zwei identisch
    // definierte Layouts sind in Vulkan kompatibel, der Descriptor-Set kann
    // also spaeter an die Pipeline gebunden werden.
    VkDescriptorSetLayoutBinding binding = {};
    binding.binding         = 0;
    binding.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = 1;
    binding.stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 1;
    layoutInfo.pBindings    = &binding;

    const VkResult result = vkCreateDescriptorSetLayout
    (
        mEngine->device(),
        &layoutInfo,
        nullptr,
        &mTextureSetLayout
    );

    if (result != VK_SUCCESS)
    {
        mTextureSetLayout = VK_NULL_HANDLE;

        throw std::runtime_error
        (
            "Could not create the texture descriptor set layout (VkResult "
            + std::to_string(int(result)) + ")"
        );
    }
}
//----------------------------------------------------------------------------------------------------------------------
