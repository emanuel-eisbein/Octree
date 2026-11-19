#include "VulkanRenderer.h"

#include "Gpu/Pipeline.h"
#include "Gpu/QuadMesh.h"

#include <QCoreApplication>
#include <QSize>
#include <QString>
#include <QVulkanDeviceFunctions>
#include <QVulkanFunctions>
#include <QVulkanInstance>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <qlogging.h>
#include <stdexcept>
#include <string>

namespace {

// Clear-Farbe des Renderers. Sie ist linear (das Default-Swapchain-Format ist
// *_SRGB); Schwarz sieht in linearem und sRGB-Farbraum gleich aus, deshalb darf
// der Widget-Container exakt dieselbe Farbe benutzen - es blitzt nichts auf.
constexpr float kClearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
//----------------------------------------------------------------------------------------------------------------------

struct Vertex
{
    // Offset  0
    float position[3];

    // Offset 12
    float color[3];   
    
    // Offset 24
    //float texCoord[2];
};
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
    assert(mWindow          != nullptr);
    assert(mDeviceFunctions != nullptr);

    const QSize size = mWindow->swapChainImageSize();

    // Qt hat den Command Buffer bereits im Recording-Zustand; submitted und
    // presented wird er, sobald frameReady() aufgerufen wurde.
    VkCommandBuffer commandBuffer = mWindow->currentCommandBuffer();

    // Der Default-Renderpass hat zwei Attachments (Farbe + Depth/Stencil),
    // bei Multisampling drei.
    VkClearValue clearValues[2] = {};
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

    // Ohne gueltige Pipeline (z. B. Shader fehlt) nur clearen. vkCmdBindPipeline
    // mit VK_NULL_HANDLE laesst manche Treiber abstuerzen. Ohne Mesh gibt es
    // nichts zu zeichnen.
    if (mPipeline && mPipeline->pipeline() != VK_NULL_HANDLE && mMesh)
    {
        mDeviceFunctions->vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, mPipeline->pipeline());

        VkDeviceSize offset = 0;

        // indiziert. Der Index-Buffer bestimmt, welche Vertices die
        // beiden Dreiecke des Quads bilden. Er wird vor dem Draw gebunden.
        VkViewport viewport = { 0, 0, float(size.width()), float(size.height()), 0.0f, 1.0f };
        VkRect2D   scissor  = { { 0, 0 }, { uint32_t(size.width()), uint32_t(size.height()) } };
        mDeviceFunctions->vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
        mDeviceFunctions->vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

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

    if (mDevice != VK_NULL_HANDLE)
    {
        mDeviceFunctions = mWindow->vulkanInstance()->deviceFunctions(mDevice);
    }

    // Die Geometrie steckt in QuadMesh. Sie bringt ihre eigene BufferFactory
    // mit und bekommt zusaetzlich Command-Pool und Queue fuer den Upload ueber
    // einen Staging-Buffer.
    mMesh = std::make_unique<QuadMesh>
    (
        mDevice,
        mWindow->physicalDevice(),
        mWindow->graphicsCommandPool(),
        mWindow->graphicsQueue()
    );

    // init() laedt Vertex- und Index-Buffer. Fehler meldet QuadMesh als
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

    // Pipeline und Layout stecken in dieser Klasse. Sie merkt sich das Device,
    // damit sie beides in releaseResources() wieder freigeben kann, solange
    // das Device noch existiert.
    mPipeline = std::make_unique<Pipeline>(mDevice);

    if (!mPipeline->isValid())
    {
        mPipeline.reset();
        qFatal("Could not create a valid Pipeline");
    }

    createPipeline();
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::releaseResources()
{
    // Bewusst kein assert: Qt darf releaseResources() auch dann aufrufen, wenn
    // initResources() nie gelaufen ist (Fenster vor dem ersten Frame
    // geschlossen). Die Pruefungen unten decken diesen Fall ab.
    //
    // Die Pipeline muss hier weg, nicht erst im Destruktor des Renderers: Qt
    // zerstoert das Device direkt nach diesem Aufruf.
    mPipeline.reset();

    // Das Mesh besitzt seine Buffer selbst und gibt sie im Destruktor frei.
    // Auch das muss vor dem Device-Teardown passieren.
    mMesh.reset();

    mDeviceFunctions = nullptr;
    mDevice          = VK_NULL_HANDLE;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createPipeline()
{
    if (!mPipeline) return;

    // Die SPIR-V-Dateien liegen neben der Binary in <build>/shaders (das
    // erledigt CMake). Der Pfad wird hier absolut gebaut, damit er nicht vom
    // aktuellen Arbeitsverzeichnis abhaengt; gelesen wird in Gpu::Pipeline.
    const std::string shaderDir = QCoreApplication::applicationDirPath().toStdString() + "/shaders/";
    const std::string vertexShaderPath   = shaderDir + "triangle.vert.spv";
    const std::string fragmentShaderPath = shaderDir + "triangle.frag.spv";

    // Zwei Attribute: Position und Farbe. Location, Binding und Offset muessen
    // zur Shader-Deklaration und zur Vertex-Struktur passen:
    // location 0 = layout(location = 0), offset = Offset des Feldes in Vertex.
    // Der stride (sizeof(Vertex)) sorgt dafuer, dass die GPU zum naechsten
    // Vertex springt.
    VkVertexInputAttributeDescription attributes[2] = {};
    attributes[0].location = 0;                                  // entspricht layout(location = 0) im Shader
    attributes[0].binding  = 0;
    attributes[0].format   = VK_FORMAT_R32G32B32_SFLOAT;
    attributes[0].offset   = offsetof(Vertex, position);

    attributes[1].location = 1;                                 // layout(location = 1)
    attributes[1].binding  = 0;
    attributes[1].format   = VK_FORMAT_R32G32B32_SFLOAT;        // 3 × float
    attributes[1].offset   = offsetof(Vertex, color);

    Pipeline::VertexInput vertexInput;
    vertexInput.vertexStride   = sizeof(Vertex);
    vertexInput.attributes     = attributes;
    vertexInput.attributeCount = uint32_t(std::size(attributes));

    if (!mPipeline->create
    (
        vertexShaderPath,
        fragmentShaderPath,
        mWindow->defaultRenderPass(),
        mWindow->sampleCountFlagBits(),
        vertexInput
    ))
    {
        // Die genaue Ursache hat Pipeline::create() bereits gemeldet.
        qWarning("Could not create the graphics pipeline - nothing will be drawn");
    }
}
//----------------------------------------------------------------------------------------------------------------------
