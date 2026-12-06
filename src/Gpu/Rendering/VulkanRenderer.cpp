#include "VulkanRenderer.h"

#include "Gpu/VulkanEngine.h"
#include "Graphics/Scene.h"
#include "Gui/VulkanWindow.h"
#include "Math/Math.h"

#include <QCoreApplication>
#include <QVulkanDeviceFunctions>

#include <cstdio>
#include <cstring>
#include <qlogging.h>


namespace {

// Clear-Farbe des Renderers. Sie ist linear (das Default-Swapchain-Format ist
// *_SRGB); Schwarz sieht in linearem und sRGB-Farbraum gleich aus, deshalb darf
// der Widget-Container exakt dieselbe Farbe benutzen - es blitzt nichts auf.
constexpr float kClearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
//----------------------------------------------------------------------------------------------------------------------

} // namespace

using namespace Gpu::Rendering;

VulkanRenderer::VulkanRenderer(VulkanWindow* window) : mWindow(window)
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

    // Aktuelle Lichtparameter in den gemappten Buffer kopieren. Der Buffer ist
    // host-sichtbar + coherent; die Barrier unten macht die Host-Schreibzugriffe
    // fuer den Fragment-Shader sichtbar.
    const bool hasLightData =
        (mScene != nullptr) &&
        (mScene->light != nullptr) &&
        (mLightParams != nullptr) &&
        !mLightParams->empty() &&
        (mLightSet != VK_NULL_HANDLE);

    if (hasLightData)
    {
        std::memcpy(mLightParams->data(), mScene->light, sizeof(Light));
    }

    // Instanced-Rendering: Binding 0 liefert die Mesh-Vertices, Binding 1 pro
    // Instanz einen RenderInstanceVertex aus dem Output-Buffer der Simulation.
    const bool hasInstanceData =
        (mScene != nullptr) &&
        (mScene->instanced) &&
        (mScene->instances.buffer != VK_NULL_HANDLE) &&
        (mScene->instanceCount > 0);

    // Die Compute-Queue hat den Instanz-Buffer zuletzt geschrieben. Der Host
    // hat auf vkQueueWaitIdle gewartet; diese Barrier macht die Daten
    // zusaetzlich fuer den Vertex-Input sichtbar. Sie muss VOR dem Renderpass
    // stehen: QVulkanWindows Default-Renderpass hat keine Self-Dependency,
    // deshalb sind Buffer-Barrieren innerhalb eines Subpasses nicht erlaubt.
    if (hasInstanceData)
    {
        VkBufferMemoryBarrier instanceBarrier = {};
        instanceBarrier.sType               = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
        instanceBarrier.srcAccessMask       = VK_ACCESS_SHADER_WRITE_BIT;
        instanceBarrier.dstAccessMask       = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
        instanceBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        instanceBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        instanceBarrier.buffer              = mScene->instances.buffer;
        instanceBarrier.offset              = 0;
        instanceBarrier.size                = VK_WHOLE_SIZE;

        mDeviceFunctions->vkCmdPipelineBarrier
        (
            commandBuffer,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
            0,
            0,
            nullptr,
            1,
            &instanceBarrier,
            0,
            nullptr
        );
    }

    // Die Lichtparameter wurden vom Host in den gemappten Buffer geschrieben.
    // Die Barrier macht sie fuer den Fragment-Shader sichtbar. Sie steht wie
    // die Instanz-Barrier vor dem Renderpass.
    if (hasLightData)
    {
        VkBufferMemoryBarrier lightBarrier = {};
        lightBarrier.sType               = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
        lightBarrier.srcAccessMask       = VK_ACCESS_HOST_WRITE_BIT;
        lightBarrier.dstAccessMask       = VK_ACCESS_SHADER_READ_BIT;
        lightBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        lightBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        lightBarrier.buffer              = mLightParams->buffer();
        lightBarrier.offset              = 0;
        lightBarrier.size                = VK_WHOLE_SIZE;

        mDeviceFunctions->vkCmdPipelineBarrier
        (
            commandBuffer,
            VK_PIPELINE_STAGE_HOST_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            0,
            0,
            nullptr,
            1,
            &lightBarrier,
            0,
            nullptr
        );
    }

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

    if (mScene != nullptr && !mScene->objects.empty() && mScene->pipeline != nullptr)
    {
        // Vorerst wird nur das erste Objekt gezeichnet.
        const auto& object = mScene->objects[0];

        if (object != nullptr && object->isValid())
        {
            const bool textured = object->hasTexture();
            const auto pipeline = mScene->pipeline.get();

            // Die Modellmatrix enthaelt die Rotation aus dem Controller.
            const Math::mat4  model = object->objectMatrix();
            const Math::mat4& pvMat = mScene->perspectivView;

            mDeviceFunctions->vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->pipeline());

            // Viewport und Scissor sind dynamisch, deshalb werden sie pro Frame
            // gesetzt (Fenstergroesse kann sich aendern).
            VkViewport viewport = { 0, 0, float(size.width()), float(size.height()), 0.0f, 1.0f };
            VkRect2D   scissor  = { { 0, 0 }, { uint32_t(size.width()), uint32_t(size.height()) } };
            mDeviceFunctions->vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
            mDeviceFunctions->vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

            // Push-Constants: pv (0), model (64), scale (128). Die
            // Lichtparameter kommen aus dem Storage-Buffer (Set 0).
            const uint32_t matrixSize  = sizeof(Math::mat4);
            const uint32_t scaleOffset = matrixSize * 2;   // 128
            const float    scale       = mScene->instanceScale;

            mDeviceFunctions->vkCmdPushConstants
            (
                commandBuffer,
                pipeline->layout(),
                VK_SHADER_STAGE_VERTEX_BIT,
                0,
                matrixSize,
                &pvMat
            );

            mDeviceFunctions->vkCmdPushConstants
            (
                commandBuffer,
                pipeline->layout(),
                VK_SHADER_STAGE_VERTEX_BIT,
                matrixSize,
                matrixSize,
                &model
            );

            mDeviceFunctions->vkCmdPushConstants
            (
                commandBuffer,
                pipeline->layout(),
                VK_SHADER_STAGE_VERTEX_BIT,
                scaleOffset,
                sizeof(scale),
                &scale
            );

            // Licht-Buffer binden. Nur die PN-Pipeline besitzt das Set; die
            // texturierte Variante nutzt Set 0 weiterhin fuer den Sampler.
            if (hasLightData && !textured)
            {
                mDeviceFunctions->vkCmdBindDescriptorSets
                (
                    commandBuffer,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    pipeline->layout(),
                    0,
                    1,
                    &mLightSet,
                    0,
                    nullptr
                );
            }

            if (textured && object->texture() != nullptr)
            {
                VkDescriptorSet descriptorSet = object->texture()->descriptorSet();
                mDeviceFunctions->vkCmdBindDescriptorSets
                (
                    commandBuffer,
                    VK_PIPELINE_BIND_POINT_GRAPHICS,
                    pipeline->layout(),
                    0,
                    1,
                    &descriptorSet,
                    0,
                    nullptr
                );
            }

            if (mScene->instanced)
            {
                // Eine Kugel pro Atom. Ohne gueltige Instanzdaten wird nichts
                // gezeichnet - die Pipeline erwartet Binding 1.
                if (hasInstanceData)
                {
                    VkBuffer vertexBuffers[2] =
                    {
                        *object->mesh()->vertexBuffer(),
                        mScene->instances.buffer
                    };

                    VkDeviceSize offsets[2] = { 0, 0 };

                    mDeviceFunctions->vkCmdBindVertexBuffers
                    (
                        commandBuffer,
                        0,
                        2,
                        vertexBuffers,
                        offsets
                    );

                    mDeviceFunctions->vkCmdBindIndexBuffer
                    (
                        commandBuffer,
                        object->mesh()->indexBuffer(),
                        0,
                        VK_INDEX_TYPE_UINT16
                    );

                    mDeviceFunctions->vkCmdDrawIndexed
                    (
                        commandBuffer,
                        object->mesh()->indexCount(),
                        mScene->instanceCount,
                        0,
                        0,
                        0
                    );
                }
            }
            else
            {
                // Default-Szene: eine einzelne Kugel ohne Instanz-Buffer.
                VkBuffer     vertexBuffer = *object->mesh()->vertexBuffer();
                VkDeviceSize offset       = 0;

                mDeviceFunctions->vkCmdBindVertexBuffers
                (
                    commandBuffer,
                    0,
                    1,
                    &vertexBuffer,
                    &offset
                );

                mDeviceFunctions->vkCmdBindIndexBuffer
                (
                    commandBuffer,
                    object->mesh()->indexBuffer(),
                    0,
                    VK_INDEX_TYPE_UINT16
                );

                mDeviceFunctions->vkCmdDrawIndexed
                (
                    commandBuffer,
                    object->mesh()->indexCount(),
                    1,
                    0,
                    0,
                    0
                );
            }
        }
    }

    mDeviceFunctions->vkCmdEndRenderPass(commandBuffer);

    std::lock_guard<std::mutex> lock(mWindow->graphicsQueueMutex());

    mWindow->frameReady();

    // waite until complite
    mDeviceFunctions->vkQueueWaitIdle(mWindow->graphicsQueue());
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::initResources()
{
    if (mWindow == nullptr) return;

    mDevice = mWindow->device();
    if (mDevice == VK_NULL_HANDLE) {qFatal("VulkanRenderer: no logical device");}

    mDeviceFunctions = mWindow->vulkanInstance()->deviceFunctions(mDevice);
    if (mDeviceFunctions == nullptr) {qFatal("VulkanRenderer: no device functions");}

    if (!mWindow->initEngine()) {qFatal("Could not init the vulkanEngine!");}

    // Lichtparameter: host-sichtbarer, gemappter Storage-Buffer. GpuArray legt
    // den Speicher bereits HOST_VISIBLE|HOST_COHERENT an; die Defaults passen.
    const Gpu::VulkanEngine* engine = mWindow->engine();

    if (engine == nullptr || engine->bufferFactory() == nullptr)
    {
        qFatal("VulkanRenderer: no engine for the light buffer");
    }

    // Das C++-Struct muss exakt zum std430-Block in renderPN.frag passen.
    static_assert(sizeof(Light) == 120, "LightParameter must match renderPN.frag");

    mLightParams = std::make_unique<Gpu::GpuArray<Light>>(engine->bufferFactory());

    if (!mLightParams->allocate(1))
    {
        qFatal("VulkanRenderer: could not allocate the light buffer");
    }

    VkDescriptorSetLayout lightLayout = engine->lightSetLayout();

    VkDescriptorPoolSize poolSize = {};
    poolSize.type            = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSize.descriptorCount = 1;

    VkDescriptorPoolCreateInfo poolInfo = {};
    poolInfo.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets       = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes    = &poolSize;

    if (mDeviceFunctions->vkCreateDescriptorPool(mDevice, &poolInfo, nullptr, &mLightPool) != VK_SUCCESS)
    {
        qFatal("VulkanRenderer: could not create the light descriptor pool");
    }

    VkDescriptorSetAllocateInfo setInfo = {};
    setInfo.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    setInfo.descriptorPool     = mLightPool;
    setInfo.descriptorSetCount = 1;
    setInfo.pSetLayouts        = &lightLayout;

    if (mDeviceFunctions->vkAllocateDescriptorSets(mDevice, &setInfo, &mLightSet) != VK_SUCCESS)
    {
        qFatal("VulkanRenderer: could not allocate the light descriptor set");
    }

    VkDescriptorBufferInfo bufferInfo = {};
    bufferInfo.buffer = mLightParams->buffer();
    bufferInfo.offset = 0;
    bufferInfo.range  = VK_WHOLE_SIZE;

    VkWriteDescriptorSet write = {};
    write.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet          = mLightSet;
    write.dstBinding      = 0;
    write.descriptorCount = 1;
    write.descriptorType  = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    write.pBufferInfo     = &bufferInfo;

    mDeviceFunctions->vkUpdateDescriptorSets(mDevice, 1, &write, 0, nullptr);
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::releaseResources()
{
    // Bewusst kein assert: Qt darf releaseResources() auch dann aufrufen, wenn
    // initResources() nie gelaufen ist (Fenster vor dem ersten Frame
    // geschlossen). Die Pruefungen in createPipeline()/createTexture() decken
    // diesen Fall ab.
    //
    // Reihenfolge: Szenen/Simulation, Engine, Device. Die Szenen und der
    // Simulator halten Buffer und Pipelines, die ueber die Engine-Factories
    // freigegeben werden. Wuerde die Engine zuerst sterben, liefe die
    // Freigabe gegen ein bereits zerstoertes Device.
    // Licht-Buffer und Descriptor-Pool gehoeren ebenfalls zur Engine/Device
    // und muessen vor releaseEngine() freigegeben werden.
    if (mDevice != VK_NULL_HANDLE && mLightPool != VK_NULL_HANDLE)
    {
        mDeviceFunctions->vkDestroyDescriptorPool(mDevice, mLightPool, nullptr);
    }

    mLightPool = VK_NULL_HANDLE;
    mLightSet  = VK_NULL_HANDLE;
    mLightParams.reset(nullptr);

    if (mWindow != nullptr)
    {
        mWindow->prepareForDeviceRelease();
        mScene = nullptr;
        mWindow->releaseEngine();
    }

    mDeviceFunctions = nullptr;
    mDevice          = VK_NULL_HANDLE;
}
//----------------------------------------------------------------------------------------------------------------------
