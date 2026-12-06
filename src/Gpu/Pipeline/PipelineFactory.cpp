#include "PipelineFactory.h"
#include "Gpu/VulkanEngine.h"

#include <cstddef>
#include <cstdio>
#include <fstream>
#include <vector>
#include <vulkan/vulkan_core.h>

using namespace Gpu::Pipeline;

namespace {

using VertexFormat = Graphics::VertexFormat;
//----------------------------------------------------------------------------------------------------------------------

// Ein Attribut fuer das Vertex-Layout anlegen. binding sagt, aus welchem
// Vertex-Buffer das Attribut kommt: 0 = Mesh (pro Vertex), 1 = Instanzen.
VkVertexInputAttributeDescription makeAttribute
(
    uint32_t location,
    VkFormat format,
    size_t offset,
    uint32_t binding = 0
){
    VkVertexInputAttributeDescription attribute = {};
    attribute.location = location;
    attribute.binding  = binding;
    attribute.format   = format;
    attribute.offset   = uint32_t(offset);
    return attribute;
}
//----------------------------------------------------------------------------------------------------------------------

} // namespace ---------------------------------------------------------------------------------------------------------

PipelineFactory::PipelineFactory(VulkanEngine* engine) noexcept: mEngine(engine)
{
    mIsValid = mEngine != nullptr && mEngine->isValid();
}
//----------------------------------------------------------------------------------------------------------------------

PipelineFactory::~PipelineFactory()
{
    mEngine  = nullptr;
    mIsValid = false;
}
//----------------------------------------------------------------------------------------------------------------------

PipelineFactory::RenderPipelinePtr PipelineFactory::createRenderPipeline
(
    const std::string& shaderDir,
    VkRenderPass renderPass,
    VkSampleCountFlagBits samples,
    VertexFormat format,
    uint32_t sizePushConstants[2],
    bool instanced,
    uint32_t fragmentOffset
){
    if (!isValid())
    {
        fprintf(stderr, "PipelineFactory: no device - nothing will be drawn\n");
        return nullptr;
    }

    // Renderpass und Sample-Anzahl muessen vorhanden sein. Ohne diese Angaben
    // waere die Pipeline unvollstaendig und die Validierung wuerde erst beim
    // Draw ansetzen.
    if (renderPass == VK_NULL_HANDLE || uint32_t(samples) == 0)
    {
        fprintf(stderr, "PipelineFactory: invalid render pass or sample count\n");
        return nullptr;
    }

    // Platz fuer Mesh-Attribute plus die drei Instanz-Attribute.
    VkVertexInputAttributeDescription attributes[8] = {};
    VertexInput vertexInput;

    vertexInput.sizePushConstants[0] = sizePushConstants[0];
    vertexInput.sizePushConstants[1] = sizePushConstants[1];
    vertexInput.fragmentOffset       = fragmentOffset;

    // Je Format passende Shader und Attribut-Beschreibung waehlen. Die
    // Offsets kommen aus den Vertex-Strukturen in Vertices.h, damit Layout
    // und Daten nicht auseinanderlaufen koennen.
    switch (format)
    {
        case VertexFormat::RenderPNVertex:
        {
            using Vertex   = Graphics::RenderPNVertex;
            using Instance = Graphics::RenderInstanceVertex;

            attributes[0] = makeAttribute(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position));
            attributes[1] = makeAttribute(1, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal));

            vertexInput.vertexStride   = sizeof(Vertex);
            vertexInput.attributes     = attributes;
            vertexInput.attributeCount = 2;
            vertexInput.format         = VertexFormat::RenderPNVertex;
            vertexInput.withTexture    = false;
            // renderPN.frag liest die Lichtparameter aus einem Storage-Buffer
            // (Set 0, Binding 0) statt aus Push-Constants.
            vertexInput.withLight      = true;
            vertexInput.instanced      = false;

            if (instanced)
            {
                // Binding 1: ein RenderInstanceVertex pro Instanz. Der Shader
                // liest vorerst nur die Position (Location 3); Geschwindigkeit
                // und Beschleunigung stehen im Buffer fuer spaetere Auswertung
                // bereit, werden aber nicht als Attribut deklariert - sonst
                // meldet die Validierung ungenutzte Attribute.
                attributes[2] = makeAttribute(2, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Instance, position), 1);
                attributes[3] = makeAttribute(3, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Instance, velocity), 1);

                vertexInput.attributeCount = 4;
                vertexInput.instanced      = true;
                vertexInput.instanceStride = sizeof(Instance);
            }

            return create
            (
                shaderDir + (instanced ? "renderInstance.vert.spv" : "renderPN.vert.spv"),
                shaderDir + "renderPN.frag.spv",
                renderPass,
                samples,
                vertexInput
            );
        }

        case VertexFormat::RenderPCVertex:
        {
            using Vertex = Graphics::RenderPCVertex;

            attributes[0] = makeAttribute(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position));
            attributes[1] = makeAttribute(1, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, color));

            vertexInput.vertexStride   = sizeof(Vertex);
            vertexInput.attributes     = attributes;
            vertexInput.attributeCount = 2;
            vertexInput.format         = VertexFormat::RenderPCVertex;
            vertexInput.withTexture    = false;

            return create
            (
                shaderDir + "renderPC.vert.spv",
                shaderDir + "renderPC.frag.spv",
                renderPass,
                samples,
                vertexInput
            );
        }

        case VertexFormat::RenderPTCVertex:
        {
            using Vertex = Graphics::RenderPTCVertex;

            attributes[0] = makeAttribute(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position));
            attributes[1] = makeAttribute(1, VK_FORMAT_R32G32_SFLOAT,    offsetof(Vertex, texture));
            attributes[2] = makeAttribute(2, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, color));

            vertexInput.vertexStride   = sizeof(Vertex);
            vertexInput.attributes     = attributes;
            vertexInput.attributeCount = 3;
            vertexInput.format         = VertexFormat::RenderPTCVertex;
            vertexInput.withTexture    = true;

            return create
            (
                shaderDir + "renderPTC.vert.spv",
                shaderDir + "renderPTC.frag.spv",
                renderPass,
                samples,
                vertexInput
            );
        }

        case VertexFormat::RenderPNTCVertex:
        {
            using Vertex = Graphics::RenderPNTCVertex;

            attributes[0] = makeAttribute(0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position));
            attributes[1] = makeAttribute(1, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal));
            attributes[2] = makeAttribute(2, VK_FORMAT_R32G32_SFLOAT,    offsetof(Vertex, texture));
            attributes[3] = makeAttribute(3, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, color));

            vertexInput.vertexStride   = sizeof(Vertex);
            vertexInput.attributes     = attributes;
            vertexInput.attributeCount = 4;
            vertexInput.format         = VertexFormat::RenderPNTCVertex;
            vertexInput.withTexture    = true;

            return create
            (
                shaderDir + "renderPNTC.vert.spv",
                shaderDir + "renderPNTC.frag.spv",
                renderPass,
                samples,
                vertexInput
            );
        }

        default:
        {
            fprintf(stderr, "PipelineFactory: unsupported vertex format %d\n", int(format));
            return nullptr;
        }
    }
}
//----------------------------------------------------------------------------------------------------------------------

PipelineFactory::ComputePipelinePtr PipelineFactory::createComputePipeline
(
    const std::string&                  shaderPath,
    const VkDescriptorSetLayoutBinding* bindings,
    uint32_t                            bindingCount,
    uint32_t                            sizePushConstants
){
    if (!isValid())
    {
        fprintf(stderr, "PipelineFactory: no device - no compute pipeline\n");
        return nullptr;
    }

    // Ein Compute-Shader ist nur ein Shader-Modul; es gibt keine getrennten
    // Vertex-/Fragment-Stufen wie bei der Grafik-Pipeline.
    VkShaderModule module = VK_NULL_HANDLE;

    if (!createShaderModule(shaderPath, "compute", &module))
    {
        return nullptr;
    }

    // Ab hier gehoert die Pipeline der Factory. Schlaegt ein Schritt fehl,
    // raeumt der Destruktor des Objekts die bereits erzeugten Handles ab.
    // Die ComputePipeline legt ihr Descriptor-Set-Layout, den Pool und das Set
    // selbst an.
    ComputePipelinePtr pipeline = std::make_unique<ComputePipeline>(this, mEngine, bindings, bindingCount);

    if (!pipeline->isValid())
    {
        fprintf(stderr, "PipelineFactory: compute pipeline has no descriptor set\n");
        vkDestroyShaderModule(mEngine->device(), module, nullptr);
        return nullptr;
    }

    // Push-Constants gelten bei Compute nur fuer die COMPUTE-Stage. Wie bei
    // den Grafik-Pipelines wird der Range nur deklariert, wenn der Shader
    // wirklich einen Block erwartet.
    VkPushConstantRange pushRange = {};
    pushRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pushRange.offset     = 0;
    pushRange.size       = sizePushConstants;

    // Das Pipeline-Layout benutzt das Descriptor-Set-Layout, das die
    // ComputePipeline fuer ihren Shader angelegt hat.
    const VkDescriptorSetLayout setLayout = pipeline->descriptorSetLayout();

    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType          = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = (setLayout != VK_NULL_HANDLE) ? 1u : 0u;
    layoutInfo.pSetLayouts    = (setLayout != VK_NULL_HANDLE) ? &setLayout : nullptr;

    if (pushRange.size > 0)
    {
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges    = &pushRange;
    }

    VkResult result = vkCreatePipelineLayout
    (
        mEngine->device(),
        &layoutInfo,
        nullptr,
        &pipeline->mLayout
    );

    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkCreatePipelineLayout failed: %d\n", int(result));

        pipeline->mLayout = VK_NULL_HANDLE;
        vkDestroyShaderModule(mEngine->device(), module, nullptr);
        return nullptr;
    }

    // Die Compute-Stage benutzt - anders als Vertex/Fragment - keinen
    // Vertex-Input und keinen Renderpass. Alles Noetige steht in dieser
    // einen Struktur.
    VkPipelineShaderStageCreateInfo stage = {};
    stage.sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stage.stage  = VK_SHADER_STAGE_COMPUTE_BIT;
    stage.module = module;
    stage.pName  = "main";

    VkComputePipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType  = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipelineInfo.stage  = stage;
    pipelineInfo.layout = pipeline->mLayout;

    result = vkCreateComputePipelines
    (
        mEngine->device(),
        VK_NULL_HANDLE,     // kein Pipeline-Cache
        1,
        &pipelineInfo,
        nullptr,
        &pipeline->mPipeline
    );

    // Das Shader-Modul wird nur bis vkCreateComputePipelines gebraucht; der
    // Code steckt danach im Pipeline-Objekt.
    vkDestroyShaderModule(mEngine->device(), module, nullptr);

    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkCreateComputePipelines failed: %d\n", int(result));

        // Pipeline-Handle ist bei einem Fehler undefiniert - auf keinen Fall
        // spaeter zerstoeren. Das Layout raeumt der Destruktor.
        pipeline->mPipeline = VK_NULL_HANDLE;
        return nullptr;
    }

    return pipeline;
}
//----------------------------------------------------------------------------------------------------------------------

PipelineFactory::RenderPipelinePtr PipelineFactory::create
(
    const std::string& vertexShaderPath,
    const std::string& fragmentShaderPath,
    VkRenderPass renderPass,
    VkSampleCountFlagBits samples,
    const VertexInput& vertexInput
){
    VkShaderModule vertexModule   = VK_NULL_HANDLE;
    VkShaderModule fragmentModule = VK_NULL_HANDLE;

    // Gibt die Shader-Module auf allen Fehlerpfaden wieder frei. Die Pipeline
    // braucht sie nur bis vkCreateGraphicsPipelines; danach sind sie
    // entbehrlich (der Code steckt dann im Pipeline-Objekt).
    auto destroyModules = [this, &vertexModule, &fragmentModule]()
    {
        if (vertexModule != VK_NULL_HANDLE)
        {
            vkDestroyShaderModule(mEngine->device(), vertexModule, nullptr);
            vertexModule = VK_NULL_HANDLE;
        }

        if (fragmentModule != VK_NULL_HANDLE)
        {
            vkDestroyShaderModule(mEngine->device(), fragmentModule, nullptr);
            fragmentModule = VK_NULL_HANDLE;
        }
    };

    if (!createShaderModule(vertexShaderPath, "vertex", &vertexModule))
    {
        destroyModules();
        return nullptr;
    }

    if (!createShaderModule(fragmentShaderPath, "fragment", &fragmentModule))
    {
        destroyModules();
        return nullptr;
    }

    // Ab hier gehoert die Pipeline der Factory. Schlaegt ein Schritt fehl,
    // raeumt der Destruktor des Objekts die bereits erzeugten Handles ab.
    RenderPipelinePtr pipeline = std::make_unique<RenderPipeline>(this, vertexInput.sizePushConstants);

    VkPipelineShaderStageCreateInfo stages[2] = {};
    stages[0].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage  = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertexModule;
    stages[0].pName  = "main";
    stages[1].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage  = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragmentModule;
    stages[1].pName  = "main";

    // Vertex-Layout: Binding 0 ist der Vertex-Buffer, stride der Abstand
    // zwischen zwei Vertices. "per Vertex" heisst: die GPU rueckt nach jedem
    // Vertex um stride Bytes weiter. Beim Instanced-Rendering kommt Binding 1
    // hinzu: Es rueckt erst nach einer kompletten Instanz weiter, alle
    // Vertices einer Instanz sehen also denselben Instanz-Datensatz.
    VkVertexInputBindingDescription bindings[2] = {};
    bindings[0].binding   = 0;
    bindings[0].stride    = vertexInput.vertexStride;
    bindings[0].inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    uint32_t bindingCount = 1;

    if (vertexInput.instanced)
    {
        bindings[1].binding   = 1;
        bindings[1].stride    = vertexInput.instanceStride;
        bindings[1].inputRate = VK_VERTEX_INPUT_RATE_INSTANCE;
        bindingCount = 2;
    }

    VkPipelineVertexInputStateCreateInfo vertexInputState = {};
    vertexInputState.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInputState.vertexBindingDescriptionCount   = bindingCount;
    vertexInputState.pVertexBindingDescriptions      = bindings;
    vertexInputState.vertexAttributeDescriptionCount = vertexInput.attributeCount;
    vertexInputState.pVertexAttributeDescriptions    = vertexInput.attributes;

    VkPipelineInputAssemblyStateCreateInfo inputAssembly = {};
    inputAssembly.sType    = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewportState = {};
    viewportState.sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount  = 1;

    VkPipelineRasterizationStateCreateInfo rasterizer = {};
    rasterizer.sType       = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.cullMode    = VK_CULL_MODE_BACK_BIT;
    rasterizer.frontFace   = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.lineWidth   = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampling = {};
    multisampling.sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = samples;

    // Der Default-Renderpass von QVulkanWindow hat einen Depth-Stencil-
    // Anhang. Seit der Wuerfel in 3D gezeichnet wird, ist der Tiefentest
    // aktiv: naehere Fragmente gewinnen, weiter hinten liegende Flaechen
    // werden verdeckt. Der Clear-Wert im Renderer ist 1.0 (hinten).
    VkPipelineDepthStencilStateCreateInfo depthStencil = {};
    depthStencil.sType            = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable  = VK_TRUE;
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp   = VK_COMPARE_OP_LESS;

    VkPipelineColorBlendAttachmentState blendAttachment = {};
    blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | 
                                     VK_COLOR_COMPONENT_G_BIT | 
                                     VK_COLOR_COMPONENT_B_BIT | 
                                     VK_COLOR_COMPONENT_A_BIT;
    blendAttachment.blendEnable    = VK_FALSE;

    VkPipelineColorBlendStateCreateInfo colorBlend = {};
    colorBlend.sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlend.attachmentCount = 1;
    colorBlend.pAttachments    = &blendAttachment;

    const VkDynamicState dynamicStates[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dynamicState = {};
    dynamicState.sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = 2;
    dynamicState.pDynamicStates    = dynamicStates;

    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;

    // Der Vertex-Shader bekommt Matrizen und Scale als Push-Constants. Die
    // Lichtparameter liegen im Storage-Buffer (Set 0), deshalb gibt es keinen
    // Fragment-Push-Range mehr. Ranges mit Groesse 0 werden weggelassen, sonst
    // lehnt die Validierung das Layout ab.
    VkPushConstantRange pushRanges[2]{};
    uint32_t            pushRangeCount = 0;

    if (vertexInput.sizePushConstants[0] > 0u)
    {
        pushRanges[pushRangeCount].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        pushRanges[pushRangeCount].offset     = 0;
        pushRanges[pushRangeCount].size       = vertexInput.sizePushConstants[0];
        ++pushRangeCount;
    }

    if (vertexInput.sizePushConstants[1] > 0u)
    {
        // Ohne expliziten Offset beginnt der Fragment-Block direkt hinter dem
        // Vertex-Block (bisheriges Verhalten).
        const uint32_t fragmentOffset = vertexInput.fragmentOffset > 0
            ? vertexInput.fragmentOffset
            : vertexInput.sizePushConstants[0];

        pushRanges[pushRangeCount].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        pushRanges[pushRangeCount].offset     = fragmentOffset;
        pushRanges[pushRangeCount].size       = vertexInput.sizePushConstants[1];
        ++pushRangeCount;
    }

    if (pushRangeCount > 0u)
    {
        layoutInfo.pushConstantRangeCount = pushRangeCount;
        layoutInfo.pPushConstantRanges    = pushRanges;
    }

    // Descriptor-Sets: PN-Pipelines lesen den Licht-Buffer (Set 0), die
    // texturierten Varianten den Sampler (Set 0). Beide zusammen wuerden
    // Light auf Set 0 und Textur auf Set 1 legen; aktuell tritt nur jeweils
    // eine Variante auf.
    VkDescriptorSetLayout setLayouts[2] = {};
    uint32_t              setLayoutCount = 0;

    if (vertexInput.withLight)
    {
        setLayouts[setLayoutCount++] = mEngine->lightSetLayout();
    }

    if (vertexInput.withTexture)
    {
        setLayouts[setLayoutCount++] = mEngine->textureSetLayout();
    }

    if (setLayoutCount > 0u)
    {
        layoutInfo.setLayoutCount = setLayoutCount;
        layoutInfo.pSetLayouts    = setLayouts;
    }

    VkResult result = vkCreatePipelineLayout
    (
        mEngine->device(), 
        &layoutInfo, 
        nullptr, 
        &pipeline->mLayout
    );

    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkCreatePipelineLayout failed: %d\n", int(result));

        pipeline->mLayout = VK_NULL_HANDLE;
        destroyModules();
        return nullptr;
    }

    VkGraphicsPipelineCreateInfo pipelineInfo = {};
    pipelineInfo.sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount          = 2;
    pipelineInfo.pStages             = stages;
    pipelineInfo.pVertexInputState   = &vertexInputState;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState      = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState   = &multisampling;
    pipelineInfo.pDepthStencilState  = &depthStencil;
    pipelineInfo.pColorBlendState    = &colorBlend;
    pipelineInfo.pDynamicState       = &dynamicState;
    pipelineInfo.layout              = pipeline->mLayout;
    pipelineInfo.renderPass          = renderPass;
    pipelineInfo.subpass             = 0;

    result = vkCreateGraphicsPipelines
    (
        mEngine->device(), 
        VK_NULL_HANDLE, 
        1, 
        &pipelineInfo, 
        nullptr, 
        &pipeline->mPipeline
    );

    // Shader-Module sind ab hier nicht mehr noetig, egal wie der Aufruf
    // ausgegangen ist.
    destroyModules();

    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkCreateGraphicsPipelines failed: %d\n", int(result));

        // Pipeline-Handle ist bei einem Fehler undefiniert - auf keinen Fall
        // spaeter zerstoeren. Layout und Set-Layout raeumt der Destruktor.
        pipeline->mPipeline = VK_NULL_HANDLE;
        return nullptr;
    }

    return pipeline;
}
//----------------------------------------------------------------------------------------------------------------------

void PipelineFactory::destroy(RenderPipeline* pipeline)
{
    // Ohne Device koennen die Handles nicht freigegeben werden. Das passiert
    // nur, wenn das Device schon weg ist; dann hat der Aufrufer die Objekte
    // ohnehin entsorgt.
    if (!isValid() || pipeline == nullptr)
    {
        return;
    }

    // Reihenfolge: Die Pipeline referenziert Layout und Set-Layout, das Layout
    // referenziert das Set-Layout. Also von aussen nach innen zerstoeren.
    if (pipeline->mPipeline != VK_NULL_HANDLE)
    {
        vkDestroyPipeline(mEngine->device(), pipeline->mPipeline, nullptr);
        pipeline->mPipeline = VK_NULL_HANDLE;
    }

    if (pipeline->mLayout != VK_NULL_HANDLE)
    {
        vkDestroyPipelineLayout(mEngine->device(), pipeline->mLayout, nullptr);
        pipeline->mLayout = VK_NULL_HANDLE;
    }
}
//----------------------------------------------------------------------------------------------------------------------

void PipelineFactory::destroy(ComputePipeline* pipeline)
{
    if (!isValid() || pipeline == nullptr)
    {
        return;
    }

    // Wie bei der Grafik-Pipeline: zuerst das Objekt, das das Layout benutzt,
    // dann das Layout selbst.
    if (pipeline->mPipeline != VK_NULL_HANDLE)
    {
        vkDestroyPipeline(mEngine->device(), pipeline->mPipeline, nullptr);
        pipeline->mPipeline = VK_NULL_HANDLE;
    }

    if (pipeline->mLayout != VK_NULL_HANDLE)
    {
        vkDestroyPipelineLayout(mEngine->device(), pipeline->mLayout, nullptr);
        pipeline->mLayout = VK_NULL_HANDLE;
    }

    // Der Pool gibt das Descriptor-Set mit frei; das Layout danach.
    if (pipeline->mDescriptorPool != VK_NULL_HANDLE)
    {
        vkDestroyDescriptorPool(mEngine->device(), pipeline->mDescriptorPool, nullptr);
        pipeline->mDescriptorPool = VK_NULL_HANDLE;
        pipeline->mDescriptorSet  = VK_NULL_HANDLE;
    }

    if (pipeline->mDescriptorSetLayout != VK_NULL_HANDLE)
    {
        vkDestroyDescriptorSetLayout(mEngine->device(), pipeline->mDescriptorSetLayout, nullptr);
        pipeline->mDescriptorSetLayout = VK_NULL_HANDLE;
    }
}
//----------------------------------------------------------------------------------------------------------------------

bool PipelineFactory::createShaderModule
(
    const std::string& path, 
    const char* which, 
    VkShaderModule* out
){
    if (out == nullptr)
    {
        return false;
    }

    *out = VK_NULL_HANDLE;

    // Binaer lesen (SPIR-V ist kein Text). ate setzt den Lesezeiger ans Ende,
    // damit tellg() die Dateigroesse liefert; danach wird zurueckgespult.
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
    {
        fprintf(stderr, "Could not open the %s shader: %s\n", which, path.c_str());
        return false;
    }

    const std::streamsize byteSize = file.tellg();
    if (byteSize <= 0)
    {
        fprintf(stderr, "The %s shader is empty: %s\n", which, path.c_str());
        return false;
    }

    // std::vector<char> ist das Standard-Aequivalent zu QByteArray: Er haelt
    // die Bytes und gibt sie beim Verlassen des Blocks automatisch frei.
    std::vector<char> blob(static_cast<size_t>(byteSize));
    file.seekg(0);
    file.read(blob.data(), byteSize);

    if (!file)
    {
        fprintf(stderr, "Could not read the %s shader: %s\n", which, path.c_str());
        return false;
    }

    // SPIR-V besteht aus 32-Bit-Woertern; eine andere Groesse kann kein
    // gueltiger Shader sein.
    if ((blob.size() % 4) != 0)
    {
        fprintf(stderr, "The %s shader has an invalid size: %s\n", which, path.c_str());
        return false;
    }

    VkShaderModuleCreateInfo shaderInfo = {};
    shaderInfo.sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = size_t(blob.size());
    shaderInfo.pCode    = reinterpret_cast<const uint32_t*>(blob.data());

    // Das Modul ist nur ein Container fuer den SPIR-V-Code. Ob der Code
    // gueltig ist, prueft der Treiber erst beim Erzeugen der Pipeline.
    const VkResult result = vkCreateShaderModule(mEngine->device(), &shaderInfo, nullptr, out);

    if (result != VK_SUCCESS)
    {
        fprintf
        (
            stderr, 
            "vkCreateShaderModule failed for the %s shader (%s): %d\n", 
            which, path.c_str(), int(result)
        );
        *out = VK_NULL_HANDLE;
        return false;
    }

    return true;
}
//----------------------------------------------------------------------------------------------------------------------
