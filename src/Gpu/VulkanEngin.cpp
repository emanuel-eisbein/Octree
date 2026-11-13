#include "VulkanEngin.h"

#include <QVulkanInstance>

namespace 
{
    struct QueueFamilyIndices 
    {
        std::optional<uint32_t> graphicsFamily;

        bool isComplete() 
        {
            return graphicsFamily.has_value();
        }
    };
    //------------------------------------------------------------------------------------------------------------------

    QueueFamilyIndices findQueueFamilies(VkPhysicalDevice device) 
    {
        QueueFamilyIndices indices;

        uint32_t queueFamilyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, nullptr);

        std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, queueFamilies.data());

        uint32_t i = 0;
        for (const auto& queueFamily : queueFamilies) 
        {
            if (queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) 
            {
                indices.graphicsFamily = i;
            }

            if (indices.isComplete()) 
            {
                break;
            }

            i++;
        }

        return indices;
    }
    //------------------------------------------------------------------------------------------------------------------
    
    bool isDeviceSuitable(VkPhysicalDevice device) 
    {
        QueueFamilyIndices indices = findQueueFamilies(device);

        return indices.isComplete();
    }
    //------------------------------------------------------------------------------------------------------------------
}
//----------------------------------------------------------------------------------------------------------------------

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
    pickPhysicalDevice();
}
//----------------------------------------------------------------------------------------------------------------------

void VulkanEngin::cleanup()
{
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

void VulkanEngin::pickPhysicalDevice() 
{
    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(instance()->vkInstance(), &deviceCount, nullptr);

    if (deviceCount == 0) 
    {
        throw std::runtime_error("failed to find GPUs with Vulkan support!");
    }

    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkEnumeratePhysicalDevices(instance()->vkInstance(), &deviceCount, devices.data());

    for (const auto& device : devices) 
    {
        if (isDeviceSuitable(device)) 
        {
            mPhysicalDevice = device;
            break;
        }
    }

    if (mPhysicalDevice == VK_NULL_HANDLE) 
    {
        throw std::runtime_error("failed to find a suitable GPU!");
    }
}
//----------------------------------------------------------------------------------------------------------------------
