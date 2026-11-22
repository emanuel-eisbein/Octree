#pragma once

#include "Gpu/Pipeline/RenderPipeline.h"
#include "Gpu/Pipeline/ComputePipeline.h"
#include "Graphics/Vertices.h"

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <memory>
#include <string>

namespace Gpu 
{
    class VulkanEngine;
}

namespace Gpu::Pipeline {

// Baut Grafik-Pipelines (Pipeline-Layout, Shader-Module, optional das
// Descriptor-Set-Layout fuer eine Textur).
//
// Die Klasse benutzt ausschliesslich Vulkan und den C++-Standard, keine
// Qt-Klassen oder -Funktionen. Die Shader werden als SPIR-V-Dateien von der
// Platte gelesen (std::ifstream), Fehler gehen ueber fprintf nach stderr.
//
// Die erzeugten RenderPipeline-Objekte halten einen Zeiger auf diese Factory
// und werden von ihr wieder freigegeben. Die Factory muss daher laenger leben
// als ihre Pipelines; in Qt ist das bis releaseResources() der Fall.
class PipelineFactory
{
    private:
    
        using VertexFormat = ::Graphics::VertexFormat;
        using VulkanEngine = ::Gpu::VulkanEngine;

    public:

        using Pipeline    = Gpu::Pipeline::RenderPipeline;
        using ComputePipeline = Gpu::Pipeline::ComputePipeline;
        using PipelinePtr = std::unique_ptr<Pipeline>;
        using ComputePipelinePtr = std::unique_ptr<ComputePipeline>;
        //--------------------------------------------------------------------------------------------------------------

        PipelineFactory(VulkanEngine* engine) noexcept;
        ~PipelineFactory();
        //--------------------------------------------------------------------------------------------------------------

        PipelineFactory(const PipelineFactory&) = delete;
        PipelineFactory(PipelineFactory&&) = delete;
        PipelineFactory& operator =(const PipelineFactory&) = delete;
        PipelineFactory& operator =(PipelineFactory&&) = delete;
        //--------------------------------------------------------------------------------------------------------------

        // true, wenn ein Device vorhanden ist. Das sagt noch nichts darueber
        // aus, ob createRenderPipeline() geklappt hat.
        bool isValid() const {return mIsValid;}
        //--------------------------------------------------------------------------------------------------------------

        // Baut Layout und Pipeline fuer das Vertex-Format.
        //
        //   RenderPCVertx  -> triangle.vert/frag (Position + Farbe)
        //   RenderPTCVertex -> textured.vert/frag (Position + Textur + Farbe,
        //                      mit Descriptor-Set fuer den Sampler)
        //   RenderPNTCVertex -> renderPNTC.vert/frag (Position + Normale +
        //                      Textur + Farbe, Descriptor-Set und
        //                      Push-Constants fuer Objekt-/View-Matrix)
        //
        // shaderDir ist das Verzeichnis mit den .spv-Dateien und endet mit
        // einem '/'. Bei einem Fehler bleibt nichts zurueck; der Rueckgabewert
        // ist dann nullptr.
        PipelinePtr createRenderPipeline
        (
            const std::string& shaderDir,
            VkRenderPass renderPass,
            VkSampleCountFlagBits samples,
            VertexFormat format,
            uint32_t sizePushConstants
        );
        //--------------------------------------------------------------------------------------------------------------

        ComputePipelinePtr createComputePipeline
        (
            /*weiß nicht, was mann alles braucht, min phad zum compute shader*/
        );
        //--------------------------------------------------------------------------------------------------------------

        // Gibt Pipeline, Layout und Descriptor-Set-Layout frei. Wird vom
        // Destruktor der RenderPipeline aufgerufen; mehrfaches Aufrufen ist
        // erlaubt.
        void destroy(Pipeline* pipeline);
        void destroy(ComputePipeline* pipeline);
        //--------------------------------------------------------------------------------------------------------------

    private:

        // Beschreibt, wie die Vertices im Vertex-Buffer liegen. Alle Attribute
        // beziehen sich auf Binding 0.
        struct VertexInput
        {
            VkDeviceSize                             vertexStride = 0;
            const VkVertexInputAttributeDescription* attributes = nullptr;
            uint32_t                                 attributeCount = 0;
            VertexFormat                             format = VertexFormat::NoVertex;
            bool                                     withTexture = false;
            // PNTC nutzt Push-Constants fuer Objekt- und View-Matrix; dann
            // muss das Pipeline-Layout den passenden Range deklarieren.
            uint32_t                                 sizePushConstants = 0;
        };
        //--------------------------------------------------------------------------------------------------------------

        // Gemeinsamer Bau: Shader laden, Layout (und bei withTexture das
        // Descriptor-Set-Layout) erzeugen, Pipeline anlegen.
        PipelinePtr create
        (
            const std::string& vertexShaderPath,
            const std::string& fragmentShaderPath,
            VkRenderPass renderPass,
            VkSampleCountFlagBits samples,
            const VertexInput& vertexInput
        );
        //--------------------------------------------------------------------------------------------------------------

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

        bool            mIsValid{false};
        VulkanEngine*   mEngine{nullptr};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
