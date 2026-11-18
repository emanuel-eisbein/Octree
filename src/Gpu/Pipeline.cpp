#include "Pipeline.h"

#include <cstdio>
#include <fstream>
#include <vector>

using namespace Gpu;

Pipeline::Pipeline(VkDevice device) noexcept: mDevice(device)
{
    mIsValid = mDevice != VK_NULL_HANDLE;
}
//----------------------------------------------------------------------------------------------------------------------

Pipeline::~Pipeline()
{
    destroy();

    mDevice  = VK_NULL_HANDLE;
    mIsValid = false;
}
//----------------------------------------------------------------------------------------------------------------------

bool Pipeline::create
(
    const std::string& vertexShaderPath,
    const std::string& fragmentShaderPath,
    VkRenderPass renderPass,
    VkSampleCountFlagBits samples,
    const VertexInput& vertexInput
)
{
    if (!isValid())
    {
        fprintf(stderr, "Pipeline: no device - nothing will be drawn\n");
        return false;
    }

    // Renderpass, Sample-Anzahl und Vertex-Layout muessen vorhanden sein.
    // Ohne diese Angaben waere die Pipeline unvollstaendig und die Validierung
    // wuerde erst beim Draw ansetzen.
    if
    (
        renderPass == VK_NULL_HANDLE
        || uint32_t(samples) == 0
        || vertexInput.vertexStride == 0
        || vertexInput.attributes == nullptr
        || vertexInput.attributeCount == 0
    )
    {
        fprintf(stderr, "Pipeline: invalid create parameters - nothing will be drawn\n");
        return false;
    }

    // Neuaufbau: Eine alte Pipeline wuerde sonst samt Layout bis zum Ende des
    // Devices im Speicher bleiben.
    destroy();

    VkShaderModule vertexModule   = VK_NULL_HANDLE;
    VkShaderModule fragmentModule = VK_NULL_HANDLE;

    // Gibt die Shader-Module auf allen Fehlerpfaden wieder frei. Die Pipeline
    // braucht sie nur bis vkCreateGraphicsPipelines; danach sind sie
    // entbehrlich (der Code steckt dann im Pipeline-Objekt).
    auto destroyModules = [this, &vertexModule, &fragmentModule]()
    {
        if (vertexModule != VK_NULL_HANDLE)
        {
            vkDestroyShaderModule(mDevice, vertexModule, nullptr);
            vertexModule = VK_NULL_HANDLE;
        }

        if (fragmentModule != VK_NULL_HANDLE)
        {
            vkDestroyShaderModule(mDevice, fragmentModule, nullptr);
            fragmentModule = VK_NULL_HANDLE;
        }
    };

    if (!createShaderModule(vertexShaderPath, "vertex", &vertexModule))
    {
        // Ohne beide Module laesst sich keine Pipeline bauen. Wuerden wir
        // trotzdem weiterlaufen, bekaeme vkCreateGraphicsPipelines einen
        // Null-Handle und der Treiber stuerzt womoeglich ab.
        destroyModules();
        return false;
    }

    if (!createShaderModule(fragmentShaderPath, "fragment", &fragmentModule))
    {
        destroyModules();
        return false;
    }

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
    // Vertex um stride Bytes weiter. Die Attribute selbst kommen vom Aufrufer,
    // weil nur er seine Vertex-Struktur kennt.
    VkVertexInputBindingDescription binding = {};
    binding.binding   = 0;
    binding.stride    = vertexInput.vertexStride;
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    VkPipelineVertexInputStateCreateInfo vertexInputState = {};
    vertexInputState.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInputState.vertexBindingDescriptionCount   = 1;
    vertexInputState.pVertexBindingDescriptions      = &binding;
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
    rasterizer.cullMode    = VK_CULL_MODE_NONE;
    rasterizer.frontFace   = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.lineWidth   = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampling = {};
    multisampling.sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = samples;

    // Der Default-Renderpass von QVulkanWindow hat einen Depth-Stencil-
    // Anhang. Auch wenn hier noch kein Tiefentest noetig ist, muss der State
    // deshalb gesetzt werden - sonst schlaegt die Validierung an.
    VkPipelineDepthStencilStateCreateInfo depthStencil = {};
    depthStencil.sType            = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable  = VK_FALSE;
    depthStencil.depthWriteEnable = VK_FALSE;
    depthStencil.depthCompareOp   = VK_COMPARE_OP_ALWAYS;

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

    // Die Shader benutzen keine Descriptors (noch keine Textur) - also auch
    // kein Descriptor-Set-Layout. Ein VK_NULL_HANDLE in pSetLayouts waere ein
    // Validierungsfehler.
    VkPipelineLayoutCreateInfo layoutInfo = {};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;

    VkResult result = vkCreatePipelineLayout
    (
        mDevice, 
        &layoutInfo, 
        nullptr, 
        &mPipelineLayout
    );

    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkCreatePipelineLayout failed: %d\n", int(result));

        mPipelineLayout = VK_NULL_HANDLE;
        destroyModules();
        return false;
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
    pipelineInfo.layout              = mPipelineLayout;
    pipelineInfo.renderPass          = renderPass;
    pipelineInfo.subpass             = 0;

    result = vkCreateGraphicsPipelines
    (
        mDevice, 
        VK_NULL_HANDLE, 
        1, 
        &pipelineInfo, 
        nullptr, 
        &mPipeline
    );

    // Shader-Module sind ab hier nicht mehr noetig, egal wie der Aufruf
    // ausgegangen ist.
    destroyModules();

    if (result != VK_SUCCESS)
    {
        fprintf(stderr, "vkCreateGraphicsPipelines failed: %d\n", int(result));

        // Pipeline-Handle ist bei einem Fehler undefiniert - auf keinen Fall
        // spaeter zerstoeren. Das Layout gehoert aber uns und muss weg.
        mPipeline = VK_NULL_HANDLE;
        destroy();

        return false;
    }

    return true;
}
//----------------------------------------------------------------------------------------------------------------------

void Pipeline::destroy()
{
    // Ohne Device koennen die Handles nicht freigegeben werden. Das passiert
    // nur, wenn das Device schon weg ist; dann hat der Aufrufer die Objekte
    // ohnehin entsorgt.
    if (!isValid())
    {
        mPipeline       = VK_NULL_HANDLE;
        mPipelineLayout = VK_NULL_HANDLE;
        return;
    }

    // Reihenfolge: Die Pipeline referenziert das Layout, deshalb zuerst die
    // Pipeline zerstoeren.
    if (mPipeline != VK_NULL_HANDLE)
    {
        vkDestroyPipeline(mDevice, mPipeline, nullptr);
        mPipeline = VK_NULL_HANDLE;
    }

    if (mPipelineLayout != VK_NULL_HANDLE)
    {
        vkDestroyPipelineLayout(mDevice, mPipelineLayout, nullptr);
        mPipelineLayout = VK_NULL_HANDLE;
    }
}
//----------------------------------------------------------------------------------------------------------------------

bool Pipeline::createShaderModule
(
    const std::string& path, 
    const char* which, 
    VkShaderModule* out
)
{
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
    const VkResult result = vkCreateShaderModule(mDevice, &shaderInfo, nullptr, out);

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
