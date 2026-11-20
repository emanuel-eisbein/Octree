#include "VulkanRenderer.h"

#include "Gpu/Pipeline/PipelineFactory.h"
#include "Gpu/Pipeline/RenderPipeline.h"
#include "Gpu/Meshes/CubeMesh.h"
#include "Gpu/PushConstants.h"
#include "Gpu/Texture.h"
#include "Gpu/Vertices.h"
#include "Gpu/VulkanEngine.h"

#include <QCoreApplication>
#include <QImage>
#include <QSize>
#include <QString>
#include <QtGlobal>
#include <QVulkanDeviceFunctions>
#include <QVulkanFunctions>
#include <QVulkanInstance>

#include <cstdint>
#include <exception>
#include <glm/gtc/matrix_transform.hpp>
#include <memory>
#include <qlogging.h>
#include <string>

namespace {

// Clear-Farbe des Renderers. Sie ist linear (das Default-Swapchain-Format ist
// *_SRGB); Schwarz sieht in linearem und sRGB-Farbraum gleich aus, deshalb darf
// der Widget-Container exakt dieselbe Farbe benutzen - es blitzt nichts auf.
constexpr float kClearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
//----------------------------------------------------------------------------------------------------------------------

using Vertex = Gpu::RenderPCVertex;
//----------------------------------------------------------------------------------------------------------------------

// Bleibt als Referenz im Code, wird aber derzeit nicht hochgeladen oder
// gezeichnet. [[maybe_unused]] verhindert nur die Compiler-Warnung.
[[maybe_unused]] constexpr Vertex kTriangle[] = 
{
    { {  0.0f, -0.5f, 0.0f }, { 1.0f, 0.0f, 0.0f } },
    { {  0.5f,  0.5f, 0.0f }, { 0.0f, 1.0f, 0.0f } },
    { { -0.5f,  0.5f, 0.0f }, { 0.0f, 0.0f, 1.0f } }
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace

using namespace Gpu;

VulkanRenderer::VulkanRenderer(QVulkanWindow* window) : mWindow(window)
{
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::startNextFrame()
{
    if (mWindow == nullptr || mDeviceFunctions == nullptr)
    {
        return;
    }

    const QSize size = mWindow->swapChainImageSize();

    // Qt hat den Command Buffer bereits im Recording-Zustand; submitted und
    // presented wird er, sobald frameReady() aufgerufen wurde.
    VkCommandBuffer commandBuffer = mWindow->currentCommandBuffer();

    // Der Default-Renderpass hat zwei Attachments (Farbe + Depth/Stencil),
    // bei Multisampling drei.
    VkClearValue clearValues[3] = {};
    clearValues[0].color = {{ kClearColor[0], kClearColor[1], kClearColor[2], kClearColor[3] }};
    clearValues[1].depthStencil = { 1.0f, 0 };

    // Informationen für den Beginn des Renderpasses zusammenstellen.
    VkRenderPassBeginInfo beginInfo = {};

    // Typ der Vulkan-Struktur festlegen.
    beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;

    // Renderpass verwenden, den QVulkanWindow bereitstellt.
    beginInfo.renderPass = mWindow->defaultRenderPass();

    // Framebuffer des aktuell zu bearbeitenden Swapchain-Images abrufen.
    beginInfo.framebuffer = mWindow->currentFramebuffer();

    // Ursprung der Renderfläche (linke obere Ecke).
    beginInfo.renderArea.offset = { 0, 0 };

    // Größe der Renderfläche entsprechend der Swapchain festlegen.
    beginInfo.renderArea.extent = { uint32_t(size.width()), uint32_t(size.height()) };

    // Der Default-Renderpass hat MSAA: Farbe + Resolve + Tiefe = 3 Anhänge,
    // ohne MSAA nur Farbe + Tiefe = 2.

    // Anzahl der übergebenen Clear-Werte.
    // Achtung: Die Anzahl muss zur Anzahl der Attachments passen,
    // für die im Renderpass VK_ATTACHMENT_LOAD_OP_CLEAR verwendet wird.
    beginInfo.clearValueCount = mWindow->sampleCountFlagBits() > VK_SAMPLE_COUNT_1_BIT ? 3 : 2;

    // Zeiger auf die zuvor definierten Clear-Werte.
    beginInfo.pClearValues = clearValues;

    // Renderpass oeffnen: Ab hier landen alle Zeichenbefehle im
    // Default-Renderpass von QVulkanWindow. INLINE bedeutet, dass die Befehle
    // direkt in diesem Command-Buffer stehen (keine Secondary-Buffer).
    mDeviceFunctions->vkCmdBeginRenderPass(commandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);

    // Eine texturierte Pipeline ohne gebundene Textur wuerde die Validierung
    // anschlagen lassen. In dem Fall bleibt es beim Clear.
    const bool textured   = mPipeline && (unsigned(mPipeline->type()) & unsigned(VertexFormat::TextureBit));
    const bool hasTexture = !textured || (mTexture && mTexture->descriptorSet() != VK_NULL_HANDLE);

    // Ohne gueltige Pipeline (z. B. Shader fehlt) nur clearen. vkCmdBindPipeline
    // mit VK_NULL_HANDLE laesst manche Treiber abstuerzen. Ohne Mesh gibt es
    // nichts zu zeichnen.
    if (mPipeline && mPipeline->pipeline() != VK_NULL_HANDLE && mMesh && hasTexture)
    {
        mDeviceFunctions->vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, mPipeline->pipeline());

        VkDeviceSize offset = 0;

        // Viewport und Scissor sind dynamisch, deshalb werden sie pro Frame
        // gesetzt (Fenstergroesse kann sich aendern).
        VkViewport viewport = { 0, 0, float(size.width()), float(size.height()), 0.0f, 1.0f };
        VkRect2D   scissor  = { { 0, 0 }, { uint32_t(size.width()), uint32_t(size.height()) } };
        mDeviceFunctions->vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
        mDeviceFunctions->vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

        // --- Matrizen -------------------------------------------------------
        // Die Projektion haengt vom Fenster ab und entsteht deshalb pro Frame.
        // perspectiveRH_ZO liefert die Vulkan-Tiefe in [0,1]; die OpenGL-
        // Variante waere [-1,1] und wuerde mit dem Depth-Test nicht passen.
        // Die Y-Spiegelung gleicht aus, dass Vulkan das NDC im Gegensatz zu
        // OpenGL nach unten zaehlen laesst.
        const float aspect = (size.height() > 0)
                           ? float(size.width()) / float(size.height())
                           : 1.0f;

        glm::mat4 projection = glm::perspectiveRH_ZO(glm::radians(60.0f), aspect, 0.1f, 100.0f);
        projection[1][1] *= -1.0f;

        // Objekt- und View-Matrix gehen als Push-Constants an den Shader.
        // Die Objektmatrix gehoert in RenderObject; der Renderer haelt sein
        // Mesh noch selbst und benutzt deshalb die Einheitsmatrix.
        PushConstants pushConstants{};
        pushConstants.model          = glm::mat4(1.0f);
        pushConstants.viewProjection = projection * mViewMatrix;

        mDeviceFunctions->vkCmdPushConstants
        (
            commandBuffer,
            mPipeline->layout(),
            VK_SHADER_STAGE_VERTEX_BIT,
            0,
            sizeof(pushConstants),
            &pushConstants
        );

        // Bei der texturierten Variante gehoert der Sampler zu Set 0,
        // Binding 0 - genau so, wie ihn PipelineFactory angelegt hat.
        if (textured)
        {
            VkDescriptorSet descriptorSet = mTexture->descriptorSet();
            mDeviceFunctions->vkCmdBindDescriptorSets
            (
                commandBuffer,
                VK_PIPELINE_BIND_POINT_GRAPHICS,
                mPipeline->layout(),
                0,
                1,
                &descriptorSet,
                0,
                nullptr
            );
        }

        // Indiziert: Der Index-Buffer bestimmt, welche Vertices die Dreiecke
        // des Wuerfels bilden. Er wird vor dem Draw gebunden.
        mDeviceFunctions->vkCmdBindVertexBuffers(commandBuffer, 0, 1, mMesh->vertexBuffer(), &offset);
        mDeviceFunctions->vkCmdBindIndexBuffer(commandBuffer, mMesh->indexBuffer(), 0, VK_INDEX_TYPE_UINT16);

        // Index-Anzahl und Topologie kommen ebenfalls vom Mesh, 1 Instanz,
        // erster Index 0, Vertex-Offset 0, erste Instanz 0.
        mDeviceFunctions->vkCmdDrawIndexed
        (
            commandBuffer,
            mMesh->indexCount(),
            1,
            0,
            0,
            0
        );
    }

    mDeviceFunctions->vkCmdEndRenderPass(commandBuffer);

    mWindow->frameReady();
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::initResources()
{
    if (mWindow == nullptr) return;

    mDevice = mWindow->device();

    if (mDevice == VK_NULL_HANDLE)
    {
        qFatal("VulkanRenderer: no logical device");
    }

    mDeviceFunctions = mWindow->vulkanInstance()->deviceFunctions(mDevice);

    if (mDeviceFunctions == nullptr)
    {
        qFatal("VulkanRenderer: no device functions");
    }

    // Die Engine besitzt die Factories und muss deshalb
    // vor Factory angelegt werden.
    mEngine = std::make_unique<VulkanEngine>
    (
        mWindow->device(),
        mWindow->physicalDevice(),
        mWindow->graphicsCommandPool(),
        mWindow->graphicsQueue()
    );

    if (!mEngine->isValid()) 
    {
        mEngine.reset(nullptr);
        qFatal("Could not create a valid vulkanEngine!");
    }

    // Die Factory besitzt die Vulkan-Handles der Pipeline und muss deshalb
    // vor mPipeline angelegt werden.
    mFactory = std::make_unique<PipelineFactory>(mDevice);

    if (!mFactory->isValid())
    {
        mFactory.reset(nullptr);
        qFatal("Could not create a valid PipelineFactory");
    }

    // Die Geometrie steckt in CubeMesh. Die Klasse holt sich die BufferFactory
    // der Engine und laedt die Daten ueber einen Staging-Buffer hoch. Das
    // VertexFormat muss zum Pipeline-Format passen.
    mMesh = std::make_unique<Mesh>
    (
        mEngine.get(),
        kVertexFormat
    );

    // init() laedt Vertex- und Index-Buffer. Fehler meldet CubeMesh als
    // std::runtime_error; ohne Geometrie ergibt das Zeichnen keinen Sinn,
    // deshalb ist qFatal hier richtig.
    try
    {
        mMesh->init();
    }
    catch (const std::exception& error)
    {
        qFatal("Could not initialize the mesh: %s", error.what());
    }

    // View-Matrix: Die Kamera steht schraeg vor dem Wuerfel und blickt auf den
    // Ursprung. lookAt rechnet die Welt in das Kamerakoordinatensystem um,
    // ist also genau die inverse Kameratransformation.
    const glm::vec3 eye   (1.6f, 1.4f, 2.2f);
    const glm::vec3 center(0.0f, 0.0f, 0.0f);
    const glm::vec3 up    (0.0f, 1.0f, 0.0f);

    mViewMatrix = glm::lookAt(eye, center, up);

    createPipeline();

    // Nur die texturierte Variante braucht Bilddaten und Descriptor-Set.
    if (unsigned(mPipeline->type()) & unsigned(VertexFormat::TextureBit))
    {
        createTexture();
    }
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::releaseResources()
{
    // Bewusst kein assert: Qt darf releaseResources() auch dann aufrufen, wenn
    // initResources() nie gelaufen ist (Fenster vor dem ersten Frame
    // geschlossen). Die Pruefungen in createPipeline()/createTexture() decken
    // diesen Fall ab.
    //
    // Reihenfolge: Textur, Pipeline, Factory, Mesh. Die Factory muss die
    // Pipeline ueberleben, weil RenderPipeline::~RenderPipeline() dort ihre
    // Handles freigibt. Alles muss vor dem Device-Teardown passieren.
    mTexture.reset(nullptr);
    mPipeline.reset(nullptr);
    mFactory.reset(nullptr);
    mMesh.reset(nullptr);

    mEngine.reset(nullptr);

    mDeviceFunctions = nullptr;
    mDevice          = VK_NULL_HANDLE;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createPipeline()
{
    if (mFactory == nullptr)
    {
        return;
    }

    // Die SPIR-V-Dateien liegen neben der Binary in <build>/shaders (das
    // erledigt CMake). Der Pfad wird hier absolut gebaut, damit er nicht vom
    // aktuellen Arbeitsverzeichnis abhaengt; gelesen wird in PipelineFactory.
    const std::string shaderDir = QCoreApplication::applicationDirPath().toStdString() + "/shaders/";

    mPipeline = mFactory->createRenderPipeline
    (
        shaderDir,
        mWindow->defaultRenderPass(),
        mWindow->sampleCountFlagBits(),
        kVertexFormat
    );

    if (!mPipeline)
    {
        qFatal("Could not create the render pipeline for vertex format %d", int(kVertexFormat));
    }
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createTexture()
{
    //if (mPipeline == nullptr || mPipeline->descriptorSetLayout() == VK_NULL_HANDLE)
    if (mEngine == nullptr || !mEngine->isValid()) 
    {
        qFatal("The textured pipeline has no descriptor set layout");
    }

    // Bilddatei laden und in das Format bringen, das Gpu::Texture erwartet:
    // RGBA8, Zeile fuer Zeile ohne Luecken. Bei Format_RGBA8888 ist
    // bytesPerLine bereits width * 4, die Pixel liegen also zusammenhaengend.
    const QString path = QCoreApplication::applicationDirPath() + QStringLiteral("/resources/checker.png");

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
