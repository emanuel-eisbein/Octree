#include "VulkanRenderer.h"

#include "Gpu/BufferFactory.h"
#include "Gpu/Pipeline.h"

#include <QByteArray>
#include <QFile>
#include <QSize>
#include <QString>
#include <QVulkanDeviceFunctions>
#include <QVulkanFunctions>
#include <QVulkanInstance>

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <qlogging.h>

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

constexpr Vertex kTriangle[] = 
{
    { {  0.0f, -0.5f, 0.0f }, {1.0f, 0.0f, 0.0f} },
    { {  0.5f,  0.5f, 0.0f }, {0.0f, 1.0f, 0.0f} },
    { { -0.5f,  0.5f, 0.0f }, {0.0f, 0.0f, 1.0f} }
};
//----------------------------------------------------------------------------------------------------------------------

constexpr Vertex kQuad[] = 
{
    { { -0.9f, -0.9f, 0.0f }, {1.0f, 0.0f, 0.0f} },
    { { -0.9f, 0.9f,  0.0f }, {0.0f, 1.0f, 0.0f} },
    { { 0.9f,  0.9f,  0.0f }, {1.0f, 0.0f, 0.0f} },
    { { 0.9f,  -0.9f, 0.0f }, {0.0f, 0.0f, 1.0f} }
};
//----------------------------------------------------------------------------------------------------------------------

// Ein Quad aus zwei Dreiecken: 0-1-2 und 0-2-3.
constexpr uint16_t kQuadIndices[] = 
{
    0, 1, 2, 
    2, 3, 0 
};
//----------------------------------------------------------------------------------------------------------------------

// Laedt SPIR-V aus einem Qt-Ressourcenpfad (:/shaders/...). qt_add_resources
// hat die Dateien in die Binary eingebettet, QFile liest sie wie eine normale
// Datei - zur Laufzeit muss also keine .spv-Datei auf der Platte liegen.
//
// Das Laden bleibt bewusst hier im Renderer: QFile ist eine Qt-Klasse, und
// Gpu::Pipeline soll ohne Qt auskommen. Sie bekommt nur den fertigen
// Byte-Strom.
bool loadShaderFile(const QString& path, QByteArray* out)
{
    if (out == nullptr) return false;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        qWarning("Could not load shader %s", qPrintable(path));
        return false;
    }

    *out = file.readAll();
    return !out->isEmpty();
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace

using namespace Gpu;

VulkanRenderer::VulkanRenderer(QVulkanWindow* window) : mWindow(window)
{
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::startNextFrame()
{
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
    // mit VK_NULL_HANDLE laesst manche Treiber abstuerzen.
    if (mPipeline && mPipeline->pipeline() != VK_NULL_HANDLE)
    {
        mDeviceFunctions->vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, mPipeline->pipeline());

        VkDeviceSize offset = 0;

        // indiziert. Der Index-Buffer bestimmt, welche Vertices die
        // beiden Dreiecke des Quads bilden. Er wird vor dem Draw gebunden.
        VkViewport viewport = { 0, 0, float(size.width()), float(size.height()), 0.0f, 1.0f };
        VkRect2D   scissor  = { { 0, 0 }, { uint32_t(size.width()), uint32_t(size.height()) } };
        mDeviceFunctions->vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
        mDeviceFunctions->vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

        const VkBuffer quadBuffer = mVertexBuffer.buffer;
        mDeviceFunctions->vkCmdBindVertexBuffers(commandBuffer, 0, 1, &quadBuffer, &offset);
        mDeviceFunctions->vkCmdBindIndexBuffer(commandBuffer, mIndexBuffer.buffer, 0, VK_INDEX_TYPE_UINT16);

        // 6 Indizes (zwei Dreiecke), 1 Instanz, erster Index 0,
        // Vertex-Offset 0, erste Instanz 0.
        mDeviceFunctions->vkCmdDrawIndexed
        (
            commandBuffer,
            uint32_t(std::size(kQuadIndices)),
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

    // Physical Device und Device kommen vom Fenster. Das Physical Device wird
    // fuer die Speichertypen gebraucht und muss dasselbe sein, auf dem das
    // Device laeuft - deshalb nicht selbst enumerieren.
    mBufferFactory = std::make_unique<BufferFactory>(mDevice, mWindow->physicalDevice());

    if (!mBufferFactory->isValid())
    {
        // Ohne gueltige Factory koennen wir keine Buffer anlegen. make_unique
        // wirft bei fehlendem Hauptspeicher; hier ist "ungueltig" ein
        // Vulkan-Problem (z. B. kein Device oder kein Physical Device).
        mBufferFactory.reset();
        qFatal("Could not create a valid BufferFactory");
    }

    // Pipeline und Layout stecken in dieser Klasse. Sie merkt sich Device und
    // DeviceFunctions, damit sie beides in releaseResources() wieder freigeben
    // kann, solange das Device noch existiert.
    mPipeline = std::make_unique<Pipeline>(mDevice);

    if (!mPipeline->isValid())
    {
        mPipeline.reset();
        qFatal("Could not create a valid Pipeline");
    }

    createVertexBuffer();
    createIndexBuffer();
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

    // Die Factory raeumt die Buffer ab und wird danach freigegeben. destroyBuffer()
    // setzt die Handles selbst zurueck; ein zusaetzliches mVertexBuffer = {}
    // waere nur Wiederholung.
    if (mBufferFactory)
    {
        mBufferFactory->destroyBuffer(&mVertexBuffer);
        mBufferFactory->destroyBuffer(&mIndexBuffer);

        mBufferFactory.reset();
    }
   
    mDeviceFunctions = nullptr;
    mDevice          = VK_NULL_HANDLE;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createVertexBuffer()
{
    if (!mBufferFactory) return;

    // 1. Staging-Buffer: host-sichtbar, nur als Zwischenstation.
    Buffer staging;
    if (!mBufferFactory->createBuffer
    (
        sizeof(kQuad), 
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &staging, 
        kQuad, 
        sizeof(kQuad)
    ))
    {
        // Ohne Staging laesst sich nichts hochladen. Ein Abbruch mit klarer
        // Meldung ist besser als spaeter Null-Handles im Draw-Befehl.
        qFatal("Could not create the vertex staging buffer");
    }

    // 2. Ziel: schneller Device-Speicher (VRAM).
    if (!mBufferFactory->createBuffer
    (
        sizeof(kQuad),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mVertexBuffer
    ))
    {
        mBufferFactory->destroyBuffer(&staging);
        qFatal("Could not create the vertex buffer");
    }

    // 3. Kopieren und Staging wieder freigeben. Der Vertex-Shader liest die
    //    Daten im Vertex-Fetch, deshalb VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT.
    if (!mBufferFactory->copyBuffer
    (
        staging.buffer, 
        mVertexBuffer.buffer, 
        sizeof(kQuad),
        mWindow->graphicsCommandPool(),
        mWindow->graphicsQueue(),
        VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT
    ))
    {
        mBufferFactory->destroyBuffer(&staging);
        qFatal("Could not copy the vertex data into device memory");
    }

    mBufferFactory->destroyBuffer(&staging);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createIndexBuffer()
{   
    if (!mBufferFactory) return;

    // 1. Staging-Buffer: host-sichtbar, nur als Zwischenstation.
    Buffer staging;
    if (!mBufferFactory->createBuffer
    (
        sizeof(kQuadIndices), 
        // Staging ist die Quelle der Kopie, deshalb TRANSFER_SRC (nicht
        // INDEX_BUFFER: das Flag gehoert an den Ziel-Buffer).
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &staging, 
        kQuadIndices, 
        sizeof(kQuadIndices)
    ))
    {
        qFatal("Could not create the index staging buffer");
    }

    // 2. Ziel: schneller Device-Speicher (VRAM).
    if (!mBufferFactory->createBuffer
    (
        sizeof(kQuadIndices),
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mIndexBuffer
    ))
    {
        mBufferFactory->destroyBuffer(&staging);
        qFatal("Could not create the index buffer");
    }

    // 3. Kopieren und Staging wieder freigeben. Der Index-Buffer wird im
    //    Index-Fetch gelesen - also INDEX_READ, nicht VERTEX_ATTRIBUTE_READ.
    if (!mBufferFactory->copyBuffer
    (
        staging.buffer, 
        mIndexBuffer.buffer, 
        sizeof(kQuadIndices),
        mWindow->graphicsCommandPool(),
        mWindow->graphicsQueue(),
        VK_ACCESS_INDEX_READ_BIT
    ))
    {
        mBufferFactory->destroyBuffer(&staging);
        qFatal("Could not copy the index data into device memory");
    }

    mBufferFactory->destroyBuffer(&staging);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createPipeline()
{
    if (!mPipeline) return;

    // SPIR-V laden, bevor die Pipeline gebaut wird. Die QByteArrays muessen
    // bis zum Ende von create() leben, weil Pipeline::ShaderCode nur auf die
    // Daten zeigt (und vkCreateShaderModule sie dort kopiert).
    QByteArray vertexBlob;
    QByteArray fragmentBlob;

    if
    (
        !loadShaderFile(QStringLiteral(":/shaders/triangle.vert.spv"), &vertexBlob)
        || !loadShaderFile(QStringLiteral(":/shaders/triangle.frag.spv"), &fragmentBlob)
    )
    {
        qWarning("Could not load the shader files - nothing will be drawn");
        return;
    }

    Pipeline::ShaderCode vertexShader;
    vertexShader.code     = reinterpret_cast<const uint32_t*>(vertexBlob.constData());
    vertexShader.byteSize = size_t(vertexBlob.size());

    Pipeline::ShaderCode fragmentShader;
    fragmentShader.code     = reinterpret_cast<const uint32_t*>(fragmentBlob.constData());
    fragmentShader.byteSize = size_t(fragmentBlob.size());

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
        vertexShader,
        fragmentShader,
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
