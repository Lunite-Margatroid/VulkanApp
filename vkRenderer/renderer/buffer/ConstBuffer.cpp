#include "vkRendererCommon.h"
#include "vkContext.h"

#include "ConstBuffer.h"

#include "DeviceMemoryManager.h"

namespace LT {
	ConstBuffer::ConstBuffer(BufferID id)
		: Buffer(id)
		, m_pMapped(nullptr)
	{
	}
	ConstBuffer::ConstBuffer(BufferID id, size_t nSize, const void* pBuffer)
		: Buffer(id, nSize, pBuffer)
		, m_pMapped(nullptr)
	{
		if (nSize)
		{
			UpdateDataToGPU();
		}

	}
	ConstBuffer::~ConstBuffer()
	{
		DeviceMemoryManager::GetInstance().UnmapMemory(*this);
	}
	void ConstBuffer::UpdateDataToGPU()
	{
		vk::Device& device = vkContext::GetVkDevice();
		// 创建Buffer对象
		if (!m_vkBuffer)
		{
			vk::BufferCreateInfo bci;
			bci.setSize(m_nSize)
				.setUsage(vk::BufferUsageFlagBits::eUniformBuffer)
				.setSharingMode(vk::SharingMode::eExclusive)
				;

			VmaAllocationCreateInfo vaci = {};
			vaci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
			vaci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;

			m_vkBuffer = DeviceMemoryManager::CreateBuffer(m_nID, bci, vaci);

			// 分配空间
			// DeviceMemoryManager::AllocateMemory(this);

			m_pMapped = DeviceMemoryManager::GetInstance().MapMemory(*reinterpret_cast<Buffer*>(this));
		}

		// 填充
		ConstBuffer::UpdateConstBuffer();
	}
	void ConstBuffer::UpdateConstBuffer()
	{
		// DeviceMemoryManager::AsignMemory(this, m_nSize, m_pBuffer);
		memcpy(m_pMapped, m_pBuffer, m_nSize);
	}

	void ConstBuffer::UpdateConstBuffer(const void* pData)
	{
		memcpy(m_pBuffer, pData, m_nSize);
	}

	void ConstBuffer::UpdateConstBuffer(const void* pData, size_t nOffset, size_t nSize)
	{
		RENDERER_ASSERT(m_nSize - nOffset >= nSize, "out of bounds");
		memcpy(m_pBuffer + nOffset, pData, nSize);
	}
	
	void ConstBuffer::SetBufferData(const void* pData, size_t nSize, size_t nOffset) {
		if(m_nSize - nOffset >= nSize)
		{
			UpdateConstBuffer(pData, nOffset, nSize);
		}
		else
		{
			uint32_t nNewSize = nSize + nOffset;
			std::unique_ptr<uint8_t[]> pNewData (new uint8_t[nNewSize]);
			memset(pNewData.get(), 0, nNewSize);
			memcpy(pNewData.get(), m_pBuffer, m_nSize);
			memcpy(pNewData.get() + nOffset, pData, nSize);
			RebuildBuffer(pNewData.get(), nNewSize);
		}
		
	}

	void ConstBuffer::RebuildBuffer(const void* pData, size_t nSize)
	{
		if (nSize == m_nSize)
		{
			UpdateConstBuffer(pData, 0, nSize);
			UpdateConstBuffer();
			return;
		}
		DeviceMemoryManager::GetInstance().UnmapMemory(*this);
		Release();

		m_pBuffer = new uint8_t[nSize];
		memcpy(m_pBuffer, pData, nSize);
		m_nSize = nSize;
		UpdateDataToGPU();
	}
	
	void ConstBuffer::Bind(BindTarget nTarget)
	{
		// TODO
	}
	void ConstBuffer::Unbind()
	{
		// TODO
	}
}