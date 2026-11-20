#pragma once

#include <vulkan/vulkan_core.h>

#include <cstdint>

namespace Gpu 
{
    class VulkanEngine;
}

namespace Gpu::Rendering {

// Besitzt eine 2D-Textur: Image, Speicher, Image-View, Sampler und den
// Descriptor-Set, ueber den der Fragment-Shader sie liest.
//
// Die Pixel kommen als RGBA8 vom Aufrufer. Das Laden einer Bilddatei bleibt
// damit Sache der Anwendung (im Qt-Renderer: QImage); die Klasse selbst kennt
// nur Vulkan und die Standardbibliothek.
class Texture
{
    public:

        Texture
        (
            //VkDevice device,
            //VkPhysicalDevice physicalDevice,
            //VkCommandPool commandPool,
            //VkQueue queue
            VulkanEngine* engine
        ) noexcept;
        //--------------------------------------------------------------------------------------------------------------

        ~Texture();
        //--------------------------------------------------------------------------------------------------------------

        Texture(const Texture&) = delete;
        Texture(Texture&&) = delete;
        Texture& operator =(const Texture&) = delete;
        Texture& operator =(Texture&&) = delete;
        //--------------------------------------------------------------------------------------------------------------

        // true, wenn Device, Physical Device, Command-Pool und Queue vorhanden
        // sind. Ob die Textur wirklich angelegt wurde, sagt der Rueckgabewert
        // von create().
        bool isValid() const {return mIsValid;}
        //--------------------------------------------------------------------------------------------------------------

        // Legt Image, Sampler und Descriptor-Set an und laedt die Pixel hoch.
        // setLayout stammt aus der texturierten RenderPipeline
        // (RenderPipeline::descriptorSetLayout()). width/height sind in
        // Texeln, rgbaPixels enthaelt width * height * 4 Bytes.
        bool create
        (
            const uint8_t* rgbaPixels,
            uint32_t width,
            uint32_t height,
            VkDescriptorSetLayout setLayout
        );
        //--------------------------------------------------------------------------------------------------------------

        // Gibt Image, Sampler und Descriptor-Set wieder frei. Mehrfaches
        // Aufrufen ist erlaubt.
        void destroy();
        //--------------------------------------------------------------------------------------------------------------

        VkDescriptorSet descriptorSet() const {return mDescriptorSet;}
        VkImageView     imageView()     const {return mImageView;}
        //--------------------------------------------------------------------------------------------------------------

    private:

        // Legt den Staging-Buffer an, wechselt das Image-Layout und kopiert die
        // Pixel hinein. Wartet am Ende, bis die Kopie fertig ist.
        bool uploadPixels(const uint8_t* rgbaPixels, uint32_t width, uint32_t height);
        //--------------------------------------------------------------------------------------------------------------

        //VkDevice         mDevice{VK_NULL_HANDLE};
        //VkPhysicalDevice mPhysicalDevice{VK_NULL_HANDLE};
        //VkCommandPool    mCommandPool{VK_NULL_HANDLE};
        //VkQueue          mQueue{VK_NULL_HANDLE};
        VulkanEngine*     mEngine{nullptr};
        //--------------------------------------------------------------------------------------------------------------

        VkImage           mImage{VK_NULL_HANDLE};
        VkDeviceMemory    mImageMemory{VK_NULL_HANDLE};
        VkImageView       mImageView{VK_NULL_HANDLE};
        VkSampler         mSampler{VK_NULL_HANDLE};
        VkDescriptorPool  mDescriptorPool{VK_NULL_HANDLE};
        VkDescriptorSet   mDescriptorSet{VK_NULL_HANDLE};
        bool              mIsValid{false};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

} // namespace Gpu -----------------------------------------------------------------------------------------------------
