#pragma once

#include "Gpu/RenderPipeline.h"
#include <vulkan/vulkan_core.h>
#include <cstdint>
#include <string>
#include <memory>

namespace Gpu {

// Fasst Grafik-PipelineFactory und Pipeline-Layout zusammen.
//
// Die Klasse benutzt ausschliesslich Vulkan und den C++-Standard, keine
// Qt-Klassen oder -Funktionen. Die Shader werden als SPIR-V-Dateien von der
// Platte gelesen (std::ifstream), Fehler gehen ueber fprintf nach stderr.
//
// Anders als BufferFactory besitzt die Klasse ihre Vulkan-Handles selbst:
// destroy() gibt PipelineFactory und Layout wieder frei und wird auch vom Destruktor
// aufgerufen. Wichtig: destroy() muss laufen, solange das Device noch lebt;
// in Qt passiert das in QVulkanWindowRenderer::releaseResources().
class PipelineFactory
{
    public:

        // Beschreibt, wie die Vertices im Vertex-Buffer liegen. Alle Attribute
        // beziehen sich auf Binding 0, dessen Abstand zwischen zwei Vertices
        // vertexStride ist. Die Zeiger muessen nur waehrend create() gueltig
        // sein - die Werte werden in die PipelineFactory kopiert.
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

        using Pipeline    = Gpu::RenderPipeline;
        using PipelinePtr = std::unique_ptr<Pipeline>;
        //--------------------------------------------------------------------------------------------------------------

        PipelineFactory(VkDevice device) noexcept;
        ~PipelineFactory();
        PipelineFactory(const PipelineFactory&) = delete;
        PipelineFactory(PipelineFactory&&) = delete;
        PipelineFactory& operator =(const PipelineFactory&) = delete;
        PipelineFactory& operator =(PipelineFactory&&) = delete;
        //--------------------------------------------------------------------------------------------------------------

        // true, wenn ein Device vorhanden ist. Das sagt noch nichts darueber
        // aus, ob create() geklappt hat - dafuer sind der Rueckgabewert von
        // create() und pipeline() zustaendig.
        bool isValid() const {return mIsValid;}
        //--------------------------------------------------------------------------------------------------------------

        // Gibt PipelineFactory und Layout frei. Mehrfaches Aufrufen ist erlaubt.
        void destroy(Pipeline* pipline);
        //--------------------------------------------------------------------------------------------------------------

        // Baut Layout und PipelineFactory. Eine bereits vorhandene Pipeline wird
        // vorher freigegeben, damit create() z. B. nach einem Renderpass-
        // Neuaufbau erneut aufgerufen werden kann. Die Shader-Pfade zeigen auf
        // SPIR-V-Dateien (triangle.vert.spv/triangle.frag.spv); gelesen wird
        // mit std::ifstream, relative Pfade gelten ab dem Arbeitsverzeichnis.
        // Schlaegt ein Schritt fehl, werden Shader-Module bzw. Layout wieder
        // freigegeben; es bleiben keine Teilressourcen zurueck und die
        // Funktion liefert false.
        PipelinePtr create
        (
            const std::string& vertexShaderPath,
            const std::string& fragmentShaderPath,
            VkRenderPass renderPass,
            VkSampleCountFlagBits samples,
            const VertexInput& vertexInput,
            Pipeline::Type type
        );
        //--------------------------------------------------------------------------------------------------------------

        PipelinePtr createRenderPCpipeline
        (
            const std::string &shaderDir, 
            VkRenderPass renderPass, 
            VkSampleCountFlagBits samples
        );
        //--------------------------------------------------------------------------------------------------------------

        //VkPipeline       pipeline() const {return mPipeline;}
        //VkPipelineLayout layout()   const {return mPipelineLayout;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        

        // Liest den SPIR-V-Code aus der Datei und erzeugt daraus ein
        // Shader-Modul. which ("vertex" oder "fragment") landet nur in der
        // Fehlermeldung.
        bool createShaderModule
        (
            const std::string& path, 
            const char* which, 
            VkShaderModule* out
        );
        //--------------------------------------------------------------------------------------------------------------

        VkDevice         mDevice{VK_NULL_HANDLE};
        //VkPipelineLayout mPipelineLayout{VK_NULL_HANDLE};
        //VkPipeline       mPipeline{VK_NULL_HANDLE};
        bool             mIsValid{false};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
