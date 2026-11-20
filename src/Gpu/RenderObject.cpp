
#include "RenderObject.h"

#include "Gpu/VulkanEngine.h"
#include "Gpu/Vertices.h"
#include "Gpu/Meshes/QuadMesh.h"
#include "Gpu/Texture.h"

#include <memory>
#include <stdexcept>

namespace 
{

const Gpu::VertexFormat kVertexFormat = Gpu::VertexFormat::RenderPCVertex;
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------

using namespace Gpu;

RenderObject::RenderObject(VulkanEngine* engine, const char* texturePath) : mEngine(engine)
{
    if (mEngine == nullptr || !mEngine->isValid()) 
    {
        mEngine = nullptr;
        return;
    }

    createMesh();

    mHasTexture = (unsigned(kVertexFormat) & unsigned(VertexFormat::TextureBit));
    if(mHasTexture) createTexture(texturePath);   
}
//----------------------------------------------------------------------------------------------------------------------

RenderObject::~RenderObject()
{
    mMesh.reset(nullptr);
}
//----------------------------------------------------------------------------------------------------------------------

void RenderObject::createMesh()
{
    mMesh = (std::make_unique<Meshes::QuadMesh>(mEngine, kVertexFormat));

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

void RenderObject::createTexture(const char* path)
{
    // Bilddatei laden und in das Format bringen, das Gpu::Texture erwartet:
    // RGBA8, Zeile fuer Zeile ohne Luecken. Bei Format_RGBA8888 ist
    // bytesPerLine bereits width * 4, die Pixel liegen also zusammenhaengend.
    //const QString path = QCoreApplication::applicationDirPath() + QStringLiteral("/resources/checker.png");

    QImage image(path);
    if (image.isNull())
    {
        qFatal("Could not load the texture: %s", qPrintable(path));
    }

    image = image.convertToFormat(QImage::Format_RGBA8888);
    if (image.isNull())
    {
        qFatal("Could not convert the texture to RGBA8: %s", qPrintable(path));
    }

    mTexture = std::make_unique<Texture>
    (
        //mDevice,
        //mWindow->physicalDevice(),
        //mWindow->graphicsCommandPool(),
        //mWindow->graphicsQueue()
        mEngine.get()
    );

    if (!mTexture->create
    (
        image.constBits(),
        uint32_t(image.width()),
        uint32_t(image.height()),
        mPipeline->descriptorSetLayout()
    ))
    {
        mTexture.reset();
        qFatal("Could not create the texture: %s", qPrintable(path));
    }
}
//----------------------------------------------------------------------------------------------------------------------
