#pragma once

#include <vulkan/vulkan_core.h>

#include <QString>

class QVulkanDeviceFunctions;

namespace Gpu {

// Fasst Grafik-Pipeline und Pipeline-Layout zusammen.
//
// Die Klasse merkt sich Device und DeviceFunctions (von
// QVulkanInstance::deviceFunctions()); beide muessen die Pipeline ueberleben.
// Die Shader-Module werden nur waehrend create() gebraucht und danach sofort
// wieder zerstoert - die Pipeline behaelt ihren Code selbst.
//
// Anders als BufferFactory besitzt die Klasse ihre Vulkan-Handles selbst:
// destroy() gibt Pipeline und Layout wieder frei und wird auch vom Destruktor
// aufgerufen. Wichtig: destroy() muss laufen, solange das Device noch lebt;
// Qt zerstoert das Device nach releaseResources().
class Pipeline
{
    public:

        // Beschreibt, wie die Vertices im Vertex-Buffer liegen. Alle Attribute
        // beziehen sich auf Binding 0, dessen Abstand zwischen zwei Vertices
        // vertexStride ist. Die Zeiger muessen nur waehrend create() gueltig
        // sein - die Werte werden in die Pipeline kopiert.
        struct VertexInput
        {
            VkDeviceSize vertexStride = 0;

            // location entspricht layout(location = N) im Vertex-Shader,
            // format der Typ des Feldes, offset seine Position in der
            // Vertex-Struktur.
            const VkVertexInputAttributeDescription* attributes = nullptr;
            uint32_t                                 attributeCount = 0;
        };
        //--------------------------------------------------------------------------------------------------------------

        Pipeline(VkDevice device, QVulkanDeviceFunctions* deviceFunctions) noexcept;
        ~Pipeline();
        //--------------------------------------------------------------------------------------------------------------

        // true, wenn Device und DeviceFunctions vorhanden sind. Das sagt noch
        // nichts darueber aus, ob create() geklappt hat - dafuer sind der
        // Rueckgabewert von create() und pipeline() zustaendig.
        bool isValid() const {return mIsValid;}
        //--------------------------------------------------------------------------------------------------------------

        // Baut Layout und Pipeline. Eine bereits vorhandene Pipeline wird
        // vorher freigegeben, damit create() z. B. nach einem Renderpass-
        // Neuaufbau erneut aufgerufen werden kann. Schlaegt ein Schritt fehl,
        // werden Shader-Module bzw. Layout wieder freigegeben; es bleiben
        // keine Teilressourcen zurueck und die Funktion liefert false.
        bool create
        (
            const QString& vertexShaderPath,
            const QString& fragmentShaderPath,
            VkRenderPass renderPass,
            VkSampleCountFlagBits samples,
            const VertexInput& vertexInput
        );
        //--------------------------------------------------------------------------------------------------------------

        // Gibt Pipeline und Layout frei. Mehrfaches Aufrufen ist erlaubt.
        void destroy();
        //--------------------------------------------------------------------------------------------------------------

        VkPipeline       pipeline() const {return mPipeline;}
        VkPipelineLayout layout()   const {return mPipelineLayout;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        VkShaderModule createShaderModule(const QString& path);
        //--------------------------------------------------------------------------------------------------------------

        VkDevice                mDevice{VK_NULL_HANDLE};
        QVulkanDeviceFunctions* mDeviceFunctions{nullptr};
        VkPipelineLayout        mPipelineLayout{VK_NULL_HANDLE};
        VkPipeline              mPipeline{VK_NULL_HANDLE};
        bool                    mIsValid{false};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
