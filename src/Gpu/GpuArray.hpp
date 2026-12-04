#pragma once

#include "Gpu/Buffer.h"
#include "Gpu/BufferFactory.h"

#include <cassert>
#include <cstdint>
#include <vector>
#include <vulkan/vulkan_core.h>

namespace Gpu { // -----------------------------------------------------------------------------------------------------

template<class T>
class GpuArray
{
    public:

        GpuArray(BufferFactory* factory, const std::vector<uint32_t>& queueFamilyIndices = {});
        //--------------------------------------------------------------------------------------------------------------

        ~GpuArray() { if(mFactory != nullptr) mFactory->destroyBuffer(&mBuffer); }
        //--------------------------------------------------------------------------------------------------------------

        GpuArray(const GpuArray&)             = delete;
        GpuArray(GpuArray&&)                  = delete;
        GpuArray& operator =(const GpuArray&) = delete;
        GpuArray& operator =(GpuArray&&)      = delete;
        //--------------------------------------------------------------------------------------------------------------

        bool allocate(size_t count);
        //--------------------------------------------------------------------------------------------------------------

        [[nodiscard]] inline       T* data()         noexcept{return reinterpret_cast<      T*>( mBuffer.mappedMemory);}
        [[nodiscard]] inline const T* data()   const noexcept{return reinterpret_cast<const T*>( mBuffer.mappedMemory);}
        [[nodiscard]] inline VkBuffer buffer() const noexcept{return mBuffer.buffer;}
        [[nodiscard]] inline const Buffer& bufferRef() const noexcept{return mBuffer;}
        //--------------------------------------------------------------------------------------------------------------

        [[nodiscard]] inline uint32_t size()  const noexcept { return mSize; }
        [[nodiscard]] inline uint32_t bytes() const noexcept { return mBuffer.size; }
        [[nodiscard]] inline bool     empty() const noexcept { return mSize == 0; }
        //--------------------------------------------------------------------------------------------------------------

        [[nodiscard]] inline       T& operator[](size_t index)       noexcept { return data()[index]; }
        [[nodiscard]] inline const T& operator[](size_t index) const noexcept { return data()[index]; }
        //--------------------------------------------------------------------------------------------------------------

    private:

        BufferFactory*        mFactory{nullptr};
        std::vector<uint32_t> mQueueFamilyIndices{};
        Buffer                mBuffer{};
        uint32_t              mSize{0};
        //--------------------------------------------------------------------------------------------------------------
};
//----------------------------------------------------------------------------------------------------------------------

template<typename T>
GpuArray<T>::GpuArray(BufferFactory* factory, const std::vector<uint32_t>& queueFamilyIndices)
: mFactory(factory)
, mQueueFamilyIndices(queueFamilyIndices)
{
    assert(factory != nullptr);
}
//----------------------------------------------------------------------------------------------------------------------

template<typename T>
bool 
GpuArray<T>::allocate(size_t count)
{
    // Gleiche Groesse: Buffer wiederverwenden. Ohne das wuerde jeder
    // Simulationsschritt alle Vulkan-Buffer neu anlegen.
    if (mSize == count && mBuffer.buffer != VK_NULL_HANDLE)
    {
        return true;
    }

    if(mBuffer.size != 0) mFactory->destroyBuffer(&mBuffer);

    bool ret = mFactory->createBuffer
    (
        count * sizeof(T), 
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, 
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 
        &mBuffer,
        mQueueFamilyIndices.data(),
        uint32_t(mQueueFamilyIndices.size())
    );

    // Ohne host-visible Device-Local-Speicher (z. B. kleines BAR) auf den
    // normalen host-sichtbaren Speicher ausweichen.
    if (!ret)
    {
        ret = mFactory->createBuffer
        (
            count * sizeof(T), 
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, 
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 
            &mBuffer,
            mQueueFamilyIndices.data(),
            uint32_t(mQueueFamilyIndices.size())
        );
    }

    if(ret)
    {
        mSize = count;
        return true;
    }

    mSize = 0;
    return false;
}
//----------------------------------------------------------------------------------------------------------------------
} // namespace Gpu -----------------------------------------------------------------------------------------------------
