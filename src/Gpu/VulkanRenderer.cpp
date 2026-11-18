#include "VulkanRenderer.h"

#include <QFile>
#include <QSize>
#include <QVulkanDeviceFunctions>
#include <QVulkanFunctions>
#include <QVulkanInstance>

#include <cstdint>
#include <cstring>
#include <iterator>
#include <vector>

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
    { { -0.7f, -0.7f, 0.0f }, {1.0f, 0.0f, 0.0f} },
    { {  0.7f, -0.7f, 0.0f }, {0.0f, 1.0f, 0.0f} },
    { {  0.7f,  0.7f, 0.0f }, {0.0f, 0.0f, 1.0f} },
    { { -0.7f,  0.7f, 0.0f }, {1.0f, 1.0f, 0.0f} }
};
//----------------------------------------------------------------------------------------------------------------------

// Ein Quad aus zwei Dreiecken: 0-1-2 und 0-2-3.
constexpr uint16_t kQuadIndices[] = 
{
    0, 1, 2, 
    2, 3, 0 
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
    if (mPipeline != VK_NULL_HANDLE)
    {
        mDeviceFunctions->vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, mPipeline);

        VkDeviceSize offset = 0;

        // Beide Objekte benutzen dieselbe Pipeline. Getrennt werden sie nur
        // durch Viewport und Scissor: links das Dreieck, rechts das Quad.
        //
        // Breite UND Hoehe werden halbiert, damit das Seitenverhaeltnis
        // erhalten bleibt. Nur die Breite zu halbieren wuerde die Formen
        // horizontal stauchen. Die Viewports liegen vertikal mittig.
        //const uint32_t width  = uint32_t(size.width());
        //const uint32_t height = uint32_t(size.height());
        //const float halfWidth  = float(width) * 0.5f;
        //const float halfHeight = float(height) * 0.5f;
        //const float halfTop    = halfHeight * 0.5f;

        //VkViewport leftViewport = { 0.0f, halfTop, halfWidth, halfHeight, 0.0f, 1.0f };
        //VkRect2D   leftScissor  = { { 0, 0 }, { width / 2, height } };
        //mDeviceFunctions->vkCmdSetViewport(commandBuffer, 0, 1, &leftViewport);
        //mDeviceFunctions->vkCmdSetScissor(commandBuffer, 0, 1, &leftScissor);

        // Links: nicht indiziert. vkCmdDraw nimmt die ersten drei Vertices aus
        // dem gebundenen Vertex-Buffer - genau unser Dreieck.
        //VkDeviceSize offset = 0;
        //const VkBuffer triangleBuffer = mTriangleBuffer.buffer;
        //mDeviceFunctions->vkCmdBindVertexBuffers(commandBuffer, 0, 1, &triangleBuffer, &offset);
        //mDeviceFunctions->vkCmdDraw(commandBuffer, 3, 1, 0, 0);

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
    mDevice = mWindow->device();
    mDeviceFunctions = mWindow->vulkanInstance()->deviceFunctions(mDevice);

    queryMemoryProperties();
    createVertexBuffer();
    createIndexBuffer();
    createPipeline();
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::releaseResources()
{
    if (mDeviceFunctions && mDevice != VK_NULL_HANDLE)
    {
        if (mPipeline != VK_NULL_HANDLE)
        {
            mDeviceFunctions->vkDestroyPipeline(mDevice, mPipeline, nullptr);
        }

        if (mPipelineLayout != VK_NULL_HANDLE)
        {
            mDeviceFunctions->vkDestroyPipelineLayout(mDevice, mPipelineLayout, nullptr);
        }

        destroyBuffer(&mVertexBuffer);
        destroyBuffer(&mIndexBuffer);
    }

    mPipeline = VK_NULL_HANDLE;
    mPipelineLayout = VK_NULL_HANDLE;

    mVertexBuffer    = {};
    mIndexBuffer     = {};
    mDeviceFunctions = nullptr;
    mDevice          = VK_NULL_HANDLE;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::queryMemoryProperties()
{
    if (mMemoryPropertiesQueried) return;

    // QVulkanWindow gibt das verwendete VkPhysicalDevice nicht heraus. Wir
    // holen es uns deshalb direkt von der Instance. Standardmäßig nimmt
    // QVulkanWindow das erste Gerät (siehe setPhysicalDeviceIndex()); wer dort
    // einen anderen Index setzt, muss hier denselben nehmen - sonst passen die
    // abgefragten Speichertypen nicht zu dem Gerät, auf dem wir allokieren.
    QVulkanInstance* instance = mWindow->vulkanInstance();
    QVulkanFunctions* instanceFunctions = instance->functions();

    // Zwei Aufrufe: der erste liefert nur die Anzahl, der zweite die Handles.
    // Das ist das übliche Muster für Vulkan-Enumerationen.
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    uint32_t deviceCount = 0;
    if 
    (
        instanceFunctions->vkEnumeratePhysicalDevices
        (
            instance->vkInstance(), 
            &deviceCount, 
            nullptr
        ) == VK_SUCCESS
        && deviceCount > 0
    )
    {
        std::vector<VkPhysicalDevice> devices(deviceCount);
        if (instanceFunctions->vkEnumeratePhysicalDevices(instance->vkInstance(), &deviceCount, devices.data()) == VK_SUCCESS)
            physicalDevice = devices.front();
    }

    if (physicalDevice != VK_NULL_HANDLE)
    {
        instanceFunctions->vkGetPhysicalDeviceMemoryProperties(physicalDevice, &mMemoryProperties);
    }    
    else
    {
        qWarning("No physical device found - memory types are left empty");
    }
        
    mMemoryPropertiesQueried = true;
}
//----------------------------------------------------------------------------------------------------------------------

std::optional<uint32_t> VulkanRenderer::findMemoryType
(
    uint32_t typeBits, 
    VkMemoryPropertyFlags required,
    VkMemoryPropertyFlags forbidden
)
{
    // typeBits sagt, welche Speichertypen für diese Ressource überhaupt in
    // Frage kommen. Daraus nehmen wir den ersten, der alle gewünschten
    // Property-Flags hat und keines der unerwünschten.
    for (uint32_t i = 0; i < mMemoryProperties.memoryTypeCount; ++i)
    {
        const VkMemoryPropertyFlags flags = mMemoryProperties.memoryTypes[i].propertyFlags;
        if 
        (
            (typeBits & (1u << i)) != 0
            && (flags & required)  == required
            && (flags & forbidden) == 0
        )
        {
            return i;
        }
    }

    // Kein stiller Fallback auf Index 0: Der waere nicht zwangslaeufig in
    // typeBits enthalten und damit unzulaessig. std::nullopt zwingt den
    // Aufrufer, den Fehler zu behandeln (der Compiler laesst die direkte
    // Zuweisung an einen uint32_t nicht zu).
    return std::nullopt;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createBuffer
(
    VkDeviceSize size, 
    VkBufferUsageFlags usage,
    VkMemoryPropertyFlags memoryProperties, 
    Buffer* out,
    const void* data, VkDeviceSize dataSize
){
    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    mDeviceFunctions->vkCreateBuffer(mDevice, &bufferInfo, nullptr, &out->buffer);

    VkMemoryRequirements requirements = {};
    mDeviceFunctions->vkGetBufferMemoryRequirements(mDevice, out->buffer, &requirements);

    // VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD ausschließen: ohne das
    // deviceCoherentMemory-Feature darf so ein Speichertyp nicht verwendet
    // werden. Die Vulkan-Validierung meckert sonst (auf AMD/RADV der Fall).
    const std::optional<uint32_t> memoryIndex = findMemoryType(requirements.memoryTypeBits,
                                                               memoryProperties,
                                                               VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD);
    if (!memoryIndex.has_value())
    {
        // Ohne passenden Speichertyp laesst sich der Buffer nicht anlegen.
        // Ein Abbruch mit klarer Meldung ist besser als ein unzulaessiger
        // Index 0, den vkAllocateMemory erst spaeter als Fehler meldet.
        qFatal("No matching memory type (typeBits=0x%x, required=0x%x)",
               requirements.memoryTypeBits, unsigned(memoryProperties));
    }

    VkMemoryAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.allocationSize = requirements.size;
    allocateInfo.memoryTypeIndex = *memoryIndex;
    mDeviceFunctions->vkAllocateMemory(mDevice, &allocateInfo, nullptr, &out->memory);
    mDeviceFunctions->vkBindBufferMemory(mDevice, out->buffer, out->memory, 0);

    // Nur host-sichtbarer Speicher laesst sich mappen. Fuer DEVICE_LOCAL
    // (VRAM) bleibt data deshalb nullptr - die Daten kommen dort per
    // copyBuffer() aus einem Staging-Buffer.
    if (data != nullptr)
    {
        void* mapped = nullptr;

        mDeviceFunctions->vkMapMemory(mDevice, out->memory, 0, dataSize, 0, &mapped);
        std::memcpy(mapped, data, size_t(dataSize));
        mDeviceFunctions->vkUnmapMemory(mDevice, out->memory);
    }
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::copyBuffer(VkBuffer source, VkBuffer destination, VkDeviceSize size)
{
    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = mWindow->graphicsCommandPool();
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    mDeviceFunctions->vkAllocateCommandBuffers(mDevice, &allocInfo, &commandBuffer);

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    mDeviceFunctions->vkBeginCommandBuffer(commandBuffer, &beginInfo);

    VkBufferCopy region = {};
    region.size = size;
    mDeviceFunctions->vkCmdCopyBuffer(commandBuffer, source, destination, 1, &region);

    // Kopie -> Vertex-Fetch: Verfügbarkeit + Sichtbarkeit sicherstellen.
    VkBufferMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = destination;
    barrier.offset = 0;
    barrier.size = size;
    mDeviceFunctions->vkCmdPipelineBarrier(commandBuffer,
                                            VK_PIPELINE_STAGE_TRANSFER_BIT,
                                            VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                                            0, 0, nullptr, 1, &barrier, 0, nullptr);

    mDeviceFunctions->vkEndCommandBuffer(commandBuffer);

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    mDeviceFunctions->vkQueueSubmit(mWindow->graphicsQueue(), 1, &submitInfo, VK_NULL_HANDLE);
    mDeviceFunctions->vkQueueWaitIdle(mWindow->graphicsQueue());

    mDeviceFunctions->vkFreeCommandBuffers(mDevice, mWindow->graphicsCommandPool(), 1, &commandBuffer);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::destroyBuffer(Buffer* buffer)
{
    if (buffer->buffer != VK_NULL_HANDLE)
    {
        mDeviceFunctions->vkDestroyBuffer(mDevice, buffer->buffer, nullptr);
    }

    if (buffer->memory != VK_NULL_HANDLE)
    {
        mDeviceFunctions->vkFreeMemory(mDevice, buffer->memory, nullptr);
    }

    *buffer = {};
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createVertexBuffer()
{
    // 1. Staging-Buffer: host-sichtbar, nur als Zwischenstation.
    Buffer staging;

    createBuffer
    (
        sizeof(kQuad), 
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &staging, 
        kQuad, 
        sizeof(kQuad)
    );

    // 2. Ziel: schneller Device-Speicher (VRAM).
    mVertexBuffer = {};
    createBuffer
    (
        sizeof(kQuad),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mVertexBuffer
    );

    // 3. Kopieren und Staging wieder freigeben.
    copyBuffer(staging.buffer, mVertexBuffer.buffer, sizeof(kQuad));
    destroyBuffer(&staging);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createIndexBuffer()
{
    // 1. Staging-Buffer: host-sichtbar, nur als Zwischenstation.
    Buffer staging;

    createBuffer
    (
        sizeof(kQuadIndices), 
        // Staging ist die Quelle der Kopie, deshalb TRANSFER_SRC (nicht
        // INDEX_BUFFER: das Flag gehoert an den Ziel-Buffer).
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &staging, 
        kQuadIndices, 
        sizeof(kQuadIndices)
    );

    // 2. Ziel: schneller Device-Speicher (VRAM).
    mIndexBuffer = {};
    createBuffer
    (
        sizeof(kQuadIndices),
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 
        &mIndexBuffer
    );

    // 3. Kopieren und Staging wieder freigeben.
    copyBuffer(staging.buffer, mIndexBuffer.buffer, sizeof(kQuadIndices));
    destroyBuffer(&staging);
}
//----------------------------------------------------------------------------------------------------------------------

VkShaderModule VulkanRenderer::createShaderModule(const QString& path)
{
    // Der Pfad ist ein Qt-Ressourcenpfad (:/shaders/...). qt_add_resources hat
    // die SPIR-V-Dateien in die Binary eingebettet; QFile liest sie wie eine
    // normale Datei. Zur Laufzeit muss also keine .spv-Datei auf der Platte
    // liegen - das ist wichtig, wenn das Programm spaeter installiert wird.
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        qWarning("Could not load shader %s", qPrintable(path));
        return VK_NULL_HANDLE;
    }

    // SPIR-V ist ein Byte-Strom aus 32-Bit-Woertern. codeSize ist die Groesse
    // in Bytes, pCode zeigt auf die Wortfolge - daher der Cast.
    const QByteArray blob = file.readAll();

    VkShaderModuleCreateInfo shaderInfo = {};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = size_t(blob.size());
    shaderInfo.pCode = reinterpret_cast<const uint32_t*>(blob.constData());

    // Das Modul ist nur ein Container fuer den SPIR-V-Code. Ob der Code
    // gueltig ist, prueft der Treiber erst beim Erzeugen der Pipeline.
    VkShaderModule module = VK_NULL_HANDLE;
    mDeviceFunctions->vkCreateShaderModule(mDevice, &shaderInfo, nullptr, &module);
    return module;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::createPipeline()
{
    const VkShaderModule vertexModule = createShaderModule(QStringLiteral(":/shaders/triangle.vert.spv"));
    const VkShaderModule fragmentModule = createShaderModule(QStringLiteral(":/shaders/triangle.frag.spv"));

    // Ohne beide Module laesst sich keine Pipeline bauen. Wuerden wir trotzdem
    // weiterlaufen, bekaeme vkCreateGraphicsPipelines einen Null-Handle und
    // der Treiber stuerzt ab. startNextFrame() cleart dann nur noch das Bild.
    if (vertexModule == VK_NULL_HANDLE || fragmentModule == VK_NULL_HANDLE)
    {
        qWarning("Could not create the shader modules - nothing will be drawn");
        return;
    }

    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertexModule;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragmentModule;
    stages[1].pName = "main";

    // Vertex-Layout: Binding 0 ist der Vertex-Buffer, stride der Abstand
    // zwischen zwei Vertices. "per Vertex" heisst: die GPU rueckt nach jedem
    // Vertex um stride Bytes weiter.
    VkVertexInputBindingDescription binding = {};
    binding.binding = 0;
    binding.stride = sizeof(Vertex);
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    // Zwei Attribute: Position und Farbe. Location, Binding und Offset muessen
    // zur Shader-Deklaration und zur Vertex-Struktur passen:
    // location 0 = layout(location = 0), offset = Offset des Feldes in Vertex.
    // Der stride oben sorgt dafuer, dass die GPU zum naechsten Vertex springt.
    VkVertexInputAttributeDescription attributes[2] = {};
    attributes[0].location = 0;                                  // entspricht layout(location = 0) im Shader
    attributes[0].binding = 0;
    attributes[0].format = VK_FORMAT_R32G32B32_SFLOAT;
    attributes[0].offset = offsetof(Vertex, position);

    attributes[1].location = 1;                                 // layout(location = 1)
    attributes[1].binding  = 0;
    attributes[1].format   = VK_FORMAT_R32G32B32_SFLOAT;        // 3 × float
    attributes[1].offset   = offsetof(Vertex, color);

    VkPipelineVertexInputStateCreateInfo vertexInput = {};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &binding;          // stride = sizeof(Vertex)
    vertexInput.vertexAttributeDescriptionCount = 2;
    vertexInput.pVertexAttributeDescriptions = attributes;

    VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewportState = {};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterizer = {};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.cullMode = VK_CULL_MODE_NONE;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampling = {};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = mWindow->sampleCountFlagBits();

    // Der Default-Renderpass von QVulkanWindow hat einen Depth-Stencil-
    // Anhang. Auch wenn hier noch kein Tiefentest nötig ist, muss der State
    // deshalb gesetzt werden - sonst schlägt die Validierung an.
    VkPipelineDepthStencilStateCreateInfo depthStencil = {};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_FALSE;
    depthStencil.depthWriteEnable = VK_FALSE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_ALWAYS;

    VkPipelineColorBlendAttachmentState blendAttachment = {};
    blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | 
                                     VK_COLOR_COMPONENT_G_BIT | 
                                     VK_COLOR_COMPONENT_B_BIT | 
                                     VK_COLOR_COMPONENT_A_BIT;

    blendAttachment.blendEnable = VK_FALSE;

    VkPipelineColorBlendStateCreateInfo colorBlend = {};
    colorBlend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlend.attachmentCount = 1;
    colorBlend.pAttachments = &blendAttachment;

    const VkDynamicState dynamicStates[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dynamicState = {};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = 2;
    dynamicState.pDynamicStates = dynamicStates;

    // Die Shader benutzen keine Descriptors (noch keine Textur) - also auch
    // kein Descriptor-Set-Layout. Ein VK_NULL_HANDLE in pSetLayouts waere ein
    // Validierungsfehler.
    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    mDeviceFunctions->vkCreatePipelineLayout(mDevice, &layoutInfo, nullptr, &mPipelineLayout);

    VkGraphicsPipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 2;
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &colorBlend;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = mPipelineLayout;
    pipelineInfo.renderPass = mWindow->defaultRenderPass();
    pipelineInfo.subpass = 0;

    const VkResult result = mDeviceFunctions->vkCreateGraphicsPipelines
    (
        mDevice, 
        VK_NULL_HANDLE, 
        1, 
        &pipelineInfo, 
        nullptr, 
        &mPipeline
    );

    if (result != VK_SUCCESS)
    {
        qWarning("vkCreateGraphicsPipelines failed: %d", int(result));
    }

    mDeviceFunctions->vkDestroyShaderModule(mDevice, vertexModule, nullptr);
    mDeviceFunctions->vkDestroyShaderModule(mDevice, fragmentModule, nullptr);
}
//----------------------------------------------------------------------------------------------------------------------
