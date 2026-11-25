#include "VulkanRenderer.h"

#include "Graphics/Scene.h"
#include "Gui/VulkanWindow.h"
#include "Math/Math.h"

#include <QCoreApplication>
#include <QVulkanDeviceFunctions>

#include <cstdio>
#include <glm/gtc/matrix_transform.hpp>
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

    if (mScene != nullptr && mScene->objects.size() > 0) 
    {
        // only object 0 at the moment
        const auto& object = mScene->objects[0];

        if (object->isValid() )
        {
            const bool textured = object->hasTexture();
            const auto pipeline = mScene->pipeline.get();

            const Math::mat4& pvMat = mScene->perspectivView;// * object->objectMatrix();

            mDeviceFunctions->vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->pipeline());

            VkDeviceSize offset     = 0;
            uint         pushOffset = 0;
            uint         pushSize   = 0;
 
            // Viewport und Scissor sind dynamisch, deshalb werden sie pro Frame
            // gesetzt (Fenstergroesse kann sich aendern).
            VkViewport viewport = { 0, 0, float(size.width()), float(size.height()), 0.0f, 1.0f };
            VkRect2D   scissor  = { { 0, 0 }, { uint32_t(size.width()), uint32_t(size.height()) } };
            mDeviceFunctions->vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
            mDeviceFunctions->vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

            pushSize = sizeof(Math::mat4);
            mDeviceFunctions->vkCmdPushConstants
            (
                commandBuffer,
                pipeline->layout(),
                VK_SHADER_STAGE_VERTEX_BIT,
                pushOffset,
                pushSize,
                &pvMat 
            );
            pushOffset += pushSize;

            mDeviceFunctions->vkCmdPushConstants
            (
                commandBuffer,
                pipeline->layout(),
                VK_SHADER_STAGE_VERTEX_BIT,
                pushOffset,
                pushSize,
                &object->objectMatrix()
            );
            pushOffset += pushSize;

            pushSize = sizeof(mScene->light);
            mDeviceFunctions->vkCmdPushConstants
            (
                commandBuffer,
                pipeline->layout(),
                VK_SHADER_STAGE_FRAGMENT_BIT,
                pushOffset,
                pushSize,
                &mScene->light
            );

            if (textured)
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

            // Indiziert: Der Index-Buffer bestimmt, welche Vertices die Dreiecke
            // des Wuerfels bilden. Er wird vor dem Draw gebunden.
            mDeviceFunctions->vkCmdBindVertexBuffers
            (
                commandBuffer, 
                0, 
                1, 
                object->mesh()->vertexBuffer(), 
                &offset
            );
 
            mDeviceFunctions->vkCmdBindIndexBuffer
            (
                commandBuffer, 
                object->mesh()->indexBuffer(), 
                0, 
                VK_INDEX_TYPE_UINT16
            );
 
            // Index-Anzahl und Topologie kommen ebenfalls vom Mesh, 1 Instanz,
            // erster Index 0, Vertex-Offset 0, erste Instanz 0.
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

    mDeviceFunctions->vkCmdEndRenderPass(commandBuffer);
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

    mWindow->releaseEngine();

    mDeviceFunctions = nullptr;
    mDevice          = VK_NULL_HANDLE;
}
//----------------------------------------------------------------------------------------------------------------------
