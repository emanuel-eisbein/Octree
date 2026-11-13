#include "VulkanEngin.h"

#include <QVulkanInstance>

using namespace Gpu;

VulkanEngin::VulkanEngin()
{
    initVulkan();
}
//----------------------------------------------------------------------------------------------------------------------

VulkanEngin::~VulkanEngin()
{
    cleanup();
}
//----------------------------------------------------------------------------------------------------------------------

QVulkanInstance* VulkanEngin::instance() const
{
    return mInstance;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanEngin::initVulkan()
{
    createInstance();
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanEngin::cleanup()
{
    qDebug() << "VulkanEngin::cleanup()";
    //mInstance->destroy();

    delete mInstance;
    mInstance = nullptr;
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanEngin::createInstance()
{
    mInstance = new QVulkanInstance();
    mInstance->setApiVersion(QVersionNumber(1, 0, 0));

#ifndef NDEBUG
    const QByteArray validationLayer = "VK_LAYER_KHRONOS_validation";

    if (!mInstance->supportedLayers().contains(validationLayer)) 
    {
        delete mInstance;
        mInstance = nullptr;
        throw std::runtime_error("Vulkan validation layer not available!");
    }

    mInstance->setLayers({ validationLayer });
#endif

    if (!mInstance->create())
    {
        delete mInstance;
        mInstance = nullptr;

        throw std::runtime_error("failed to create Vulkan instance!");
    }

#ifndef NDEBUG
    qDebug() << "Validation layers:" << mInstance->layers();
    qDebug() << "available extensions:";
    for (const auto& extension : mInstance->supportedExtensions())
    {
        qDebug() << '\t' << extension.name;
    }
#endif
}
//----------------------------------------------------------------------------------------------------------------------