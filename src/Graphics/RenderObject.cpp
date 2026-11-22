
#include "RenderObject.h"

#include "Gpu/Meshes/Mesh.h"
#include "Gpu/VulkanEngine.h"
#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/Pipeline/RenderPipeline.h"
#include "Gpu/Meshes/CubeMesh.h"
#include "Gpu/Meshes/QuadMesh.h"
#include "Gpu/Rendering/Texture.h"
#include "Math/Math.h"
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

namespace Graphics {

RenderObject::RenderObject(const VulkanEngine* engine, const Descriptor& descriptor) : mEngine(engine)
{
    if (mEngine == nullptr || !mEngine->isValid()) 
    {
        mEngine  = nullptr;
        mIsValid = false;
        return;
    }

    auto meshType = descriptor.meshType;
    auto vertexType = descriptor.vertexType;
    auto texture = descriptor.texturePath;

    createMesh(meshType, vertexType);
    createPipeline(vertexType);

    mIsValid = mPipeline->pipeline() != VK_NULL_HANDLE;

    mHasTexture = (unsigned(vertexType) & unsigned(VertexFormat::TextureBit));
    if(mHasTexture) createTexture(texture.c_str());
}
//----------------------------------------------------------------------------------------------------------------------

RenderObject::~RenderObject()
{
    assert(mEngine != nullptr && mEngine->isValid());

    // Reihenfolge: erst die Descriptor-Sets (stecken in der Textur), dann das
    // Layout, dann das Mesh. Alles muss das Device ueberleben.
    mTexture.reset(nullptr);

    mPipeline.reset(nullptr);

    mMesh.reset(nullptr);
    
    mEngine = nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

void RenderObject::createMesh(Descriptor::MeshTyp meshType, VertexFormat vertexType)
{
    switch (meshType) 
    {
        case Descriptor::MeshTyp::QuadMesh:
        {
            mMesh = (std::make_unique<Gpu::Meshes::QuadMesh>(mEngine, vertexType));
            break;
        }

        case Descriptor::MeshTyp::CubeMesh:
        {
            mMesh = (std::make_unique<Gpu::Meshes::CubeMesh>(mEngine, vertexType));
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
        vertexType,
        sizeof(Math::mat4)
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

    mTexture = std::make_unique<Texture>(mEngine);

    if (!mTexture->create
    (
        pixels.get(),
        uint32_t(width),
        uint32_t(height),
        mEngine->textureSetLayout()
    ))
    {
        mTexture.reset(nullptr);
        throw std::runtime_error(std::string("Could not create the texture: ") + path);
    }
}
//----------------------------------------------------------------------------------------------------------------------
}