#pragma once

#include <vulkan/vulkan_core.h>

#include <cstddef>
#include <cstdint>

namespace Gpu {

// Fasst Grafik-Pipeline und Pipeline-Layout zusammen.
//
// Die Klasse benutzt ausschliesslich Vulkan und den C++-Standard, keine
// Qt-Klassen oder -Funktionen. Shader-Code und Fehlermeldungen kommen von
// aussen: Der Aufrufer uebergibt bereits geladenen SPIR-V-Code und bekommt
// Fehler ueber den Rueckgabewert von create().
//
// Anders als BufferFactory besitzt die Klasse ihre Vulkan-Handles selbst:
// destroy() gibt Pipeline und Layout wieder frei und wird auch vom Destruktor
// aufgerufen. Wichtig: destroy() muss laufen, solange das Device noch lebt;
// in Qt passiert das in QVulkanWindowRenderer::releaseResources().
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

        // SPIR-V-Code eines Shaders. Die Pipeline kopiert den Code beim
        // Erzeugen; der Speicher muss also nur bis zum Ende von create()
        // gueltig bleiben (die Shader-Module werden dort direkt wieder
        // zerstoert).
        struct ShaderCode
        {
            const uint32_t* code     = nullptr;  // SPIR-V ist ein Strom aus 32-Bit-Woertern
            size_t          byteSize = 0;        // Groesse in Bytes, Vielfaches von 4
        };
        //--------------------------------------------------------------------------------------------------------------

        Pipeline(VkDevice device) noexcept;
        ~Pipeline();
        //--------------------------------------------------------------------------------------------------------------

        // true, wenn ein Device vorhanden ist. Das sagt noch nichts darueber
        // aus, ob create() geklappt hat - dafuer sind der Rueckgabewert von
        // create() und pipeline() zustaendig.
        bool isValid() const {return mIsValid;}
        //--------------------------------------------------------------------------------------------------------------

        // Baut Layout und Pipeline. Eine bereits vorhandene Pipeline wird
        // vorher freigegeben, damit create() z. B. nach einem Renderpass-
        // Neuaufbau erneut aufgerufen werden kann. Schlaegt ein Schritt fehl,
        // werden Shader-Module bzw. Layout wieder freigegeben; es bleiben
        // keine Teilressourcen zurueck und die Funktion liefert false.
        bool create
        (
            const ShaderCode& vertexShader,
            const ShaderCode& fragmentShader,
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

        // Erzeugt aus dem SPIR-V-Code ein Shader-Modul. which ("vertex" oder
        // "fragment") landet nur in der Fehlermeldung.
        bool createShaderModule
        (
            const ShaderCode& shader, 
            const char* which, 
            VkShaderModule* out
        );
        //--------------------------------------------------------------------------------------------------------------

        VkDevice         mDevice{VK_NULL_HANDLE};
        VkPipelineLayout mPipelineLayout{VK_NULL_HANDLE};
        VkPipeline       mPipeline{VK_NULL_HANDLE};
        bool             mIsValid{false};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
