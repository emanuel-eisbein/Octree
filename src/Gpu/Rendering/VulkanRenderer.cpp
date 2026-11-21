#include "VulkanRenderer.h"

#include "Gpu/Meshes/Mesh.h"
//#include "Gpu/Rendering/PushConstants.h"
#include "Gpu/Rendering/Texture.h"
#include "Gpu/VulkanEngine.h"
#include "Gpu/Rendering/RenderObject.h"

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
    const bool textured   = mRenderObject->hasTexture();//mPipeline && (unsigned(mPipeline->type()) & unsigned(VertexFormat::TextureBit));

    const auto pipeline = mRenderObject->pipeline();

    // Ohne gueltige Pipeline (z. B. Shader fehlt) nur clearen. vkCmdBindPipeline
    // mit VK_NULL_HANDLE laesst manche Treiber abstuerzen. Ohne Mesh gibt es
    // nichts zu zeichnen.
    if (mRenderObject->isValid() )//&& hasTexture)
    {
        mDeviceFunctions->vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->pipeline());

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
        mTransformController.setPerspective(glm::radians(60.0f), aspect, 0.1, 100.f);

        //glm::mat4 projection = glm::perspectiveRH_ZO(glm::radians(60.0f), aspect, 0.1f, 100.0f);
        //projection[1][1] *= -1.0f;

        // Objekt- und View-Matrix gehen als Push-Constants an den Shader.
        // Die Objektmatrix gehoert in RenderObject; der Renderer haelt sein
        // Mesh noch selbst und benutzt deshalb die Einheitsmatrix.
        //PushConstants pushConstants{};
        //pushConstants.pvm = mTransformController.pvmMatrix();
        //pushConstants.rot = mTransformController.rotMatrix();

        mDeviceFunctions->vkCmdPushConstants
        (
            commandBuffer,
            pipeline->layout(),
            VK_SHADER_STAGE_VERTEX_BIT,
            0,
            sizeof(PushConstants),
            mTransformController.pushConstants()
        );

        // Bei der texturierten Variante gehoert der Sampler zu Set 0,
        // Binding 0 - genau so, wie ihn PipelineFactory angelegt hat.
        if (textured)
        {
            VkDescriptorSet descriptorSet = mRenderObject->texture()->descriptorSet();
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
            mRenderObject->mesh()->vertexBuffer(), 
            &offset
        );

        mDeviceFunctions->vkCmdBindIndexBuffer
        (
            commandBuffer, 
            mRenderObject->mesh()->indexBuffer(), 
            0, 
            VK_INDEX_TYPE_UINT16
        );

        // Index-Anzahl und Topologie kommen ebenfalls vom Mesh, 1 Instanz,
        // erster Index 0, Vertex-Offset 0, erste Instanz 0.
        mDeviceFunctions->vkCmdDrawIndexed
        (
            commandBuffer,
            mRenderObject->mesh()->indexCount(),
            1,
            0,
            0,
            0
        );
    }

    // TEMPORAER: Dauerrotation ueber denselben Redraw-Pfad wie der Drag.
    mTransformController.rotY(0.05f);
    mNeedsRedraw = true;

    mDeviceFunctions->vkCmdEndRenderPass(commandBuffer);

    mWindow->frameReady();

    // Erst nach frameReady() ist der Frame abgeschlossen und Qt bereit fuer
    // den naechsten. Waehrend des Drags kommen laufend Maus-Events; der
    // Flag fasst sie zu genau einer Update-Anforderung pro Frame zusammen.
    if (mNeedsRedraw)
    {
        mNeedsRedraw = false;
        mWindow->requestUpdate();
    }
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
    const std::string shaderDir = QCoreApplication::applicationDirPath().toStdString() + "/shaders/";
    mEngine = std::make_unique<VulkanEngine>
    (
        mWindow->device(),
        mWindow->physicalDevice(),
        mWindow->graphicsCommandPool(),
        mWindow->graphicsQueue(),
        mWindow->defaultRenderPass(),
        mWindow->sampleCountFlagBits(),
        shaderDir
    );

    if (!mEngine->isValid()) 
    {
        mEngine.reset(nullptr);
        qFatal("Could not create a valid vulkanEngine!");
    }

    // View-Matrix: Die Kamera steht schraeg vor dem Wuerfel und blickt auf den
    // Ursprung. lookAt rechnet die Welt in das Kamerakoordinatensystem um,
    // ist also genau die inverse Kameratransformation.
    const glm::vec3 eye   (1.6f, 1.4f, 2.2f);
    const glm::vec3 center(0.0f, 0.0f, 0.0f);
    const glm::vec3 up    (0.0f, 1.0f, 0.0f);

    mViewMatrix = glm::lookAt(eye, center, up);

    const auto texturePath = QCoreApplication::applicationDirPath() + QStringLiteral("/resources/checker.png");
    mRenderObject = mEngine->createRenderObject
    (
        Meshes::Mesh::MeshTyp::CubeMesh, 
        VertexFormat::RenderPNTCVertex, 
        texturePath.toStdString().c_str()
    );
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

    mRenderObject.reset(nullptr);

    mEngine.reset(nullptr);

    mDeviceFunctions = nullptr;
    mDevice          = VK_NULL_HANDLE;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanRenderer::mouseDragged(float dx, float dy, bool controlPressed)
{
   
    if (controlPressed)
    {
        mTransformController.rotZ(dx * 0.05f / M_PI);
        mTransformController.zoom(-dy * 0.02f);
    }
    else
    {
        mTransformController.rotY(dx * 0.02f / M_PI);
        mTransformController.rotX(dy * 0.02f / M_PI);
    }

    // Die Matrizen sind jetzt aktuell, aber noch nicht gezeichnet. Den
    // Redraw stoesst startNextFrame() nach frameReady() an.
    mNeedsRedraw = true;

    //qDebug() << mTransformController.pushConstants()->pvm[0][0];
}
//----------------------------------------------------------------------------------------------------------------------
