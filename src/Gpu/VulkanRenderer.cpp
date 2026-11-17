#include "VulkanRenderer.h"

#include <QSize>
#include <QVulkanDeviceFunctions>
#include <QVulkanInstance>

#include <cstdint>

namespace {

// Clear-Farbe des Renderers. Sie ist linear (das Default-Swapchain-Format ist
// *_SRGB); Schwarz sieht in linearem und sRGB-Farbraum gleich aus, deshalb darf
// der Widget-Container exakt dieselbe Farbe benutzen - es blitzt nichts auf.
constexpr float kClearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
//----------------------------------------------------------------------------------------------------------------------

} // namespace

using namespace Gpu;

VulkanRenderer::VulkanRenderer(QVulkanWindow* window) : m_window(window)
{
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::startNextFrame()
{
    QVulkanWindow* window = m_window;

    // Qt hat den Command Buffer bereits im Recording-Zustand; submitted und
    // presented wird er, sobald frameReady() aufgerufen wurde.
    VkCommandBuffer commandBuffer = window->currentCommandBuffer();

    // Der Default-Renderpass hat zwei Attachments (Farbe + Depth/Stencil),
    // bei Multisampling drei.
    VkClearValue clearValues[2] = {};
    clearValues[0].color = {{ kClearColor[0], kClearColor[1], kClearColor[2], kClearColor[3] }};
    clearValues[1].depthStencil = { 1.0f, 0 };

    const QSize size = window->swapChainImageSize();

    VkRenderPassBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    beginInfo.renderPass = window->defaultRenderPass();
    beginInfo.framebuffer = window->currentFramebuffer();
    beginInfo.renderArea.offset = { 0, 0 };
    beginInfo.renderArea.extent = { uint32_t(size.width()), uint32_t(size.height()) };
    beginInfo.clearValueCount = 2;
    beginInfo.pClearValues = clearValues;

    QVulkanDeviceFunctions* functions = window->vulkanInstance()->deviceFunctions(window->device());
    functions->vkCmdBeginRenderPass(commandBuffer, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);
    functions->vkCmdEndRenderPass(commandBuffer);

    window->frameReady();
}
//----------------------------------------------------------------------------------------------------------------------
