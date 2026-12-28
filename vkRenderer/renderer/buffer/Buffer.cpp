#include "vkRendererCommon.h"
#include "Buffer.h"
#include "DeviceMemoryManager.h"

namespace LT
{
	Buffer::Buffer(BufferID id)
		:m_nID(id)
		,m_pBuffer(nullptr)
		,m_nSize(0)
	{

	}
	Buffer::Buffer(BufferID id, size_t nSize, const void* pData)
		:m_nID(id)
		,m_nSize(nSize)
	{
		if (nSize)
		{
			m_pBuffer = new uint8_t[nSize];
			if (pData) {
				memcpy(m_pBuffer, pData, nSize);
			}
		}
		else
		{
			m_pBuffer = nullptr;
			return;
		}
	}

	Buffer::~Buffer() {
		Release();
	}


	void Buffer::Release() {
		if (m_pBuffer)
		{
			delete[] m_pBuffer;
			m_pBuffer = nullptr;
		}
		m_nSize = 0;

		//vk::Device& device = vkContext::GetVkDevice();
		//device.destroyBuffer(m_vkBuffer);
		ReleaseDeviceMemory();
	}

	vk::Buffer Buffer::GetNativeBuffer()
	{
		return m_vkBuffer;
	}

	BufferID Buffer::GetBufferID() const
	{
		return m_nID;
	}

	void Buffer::ReleaseDeviceMemory()
	{
		// DeviceMemoryManager::FreeMemory(*this);
		DeviceMemoryManager::ReleaseBuffer(m_nID, m_vkBuffer);
	}

	size_t Buffer::Size() const{
		return m_nSize;
	}
	
	const uint8_t* Buffer::Data() const {
		return m_pBuffer;
	}

	uint8_t* Buffer::Data() {
		return m_pBuffer;
	}

	void Buffer::SetBufferData(const void* pData, size_t nSize, size_t nOffset) {
		
		size_t nNewSize = nSize + nOffset;
		nNewSize = std::max(m_nSize, nNewSize);

		std::vector<uint8_t> vecTempBuffer(nNewSize, 0);
		memcpy(vecTempBuffer.data(), m_pBuffer, m_nSize);
		memcpy(vecTempBuffer.data() + nOffset, pData, nSize);

		Release();

		m_pBuffer = new uint8_t[nNewSize];
		memcpy(m_pBuffer, vecTempBuffer.data(), nNewSize);
		m_nSize = nNewSize;

		UpdateDataToGPU();
	}

	void Buffer::RebuildBuffer(const void* pData, size_t nSize) {
		if (nSize == m_nSize)
		{
			SetBufferData(pData, nSize, 0);
			return;
		}

		Release();
		m_pBuffer = new uint8_t[nSize];
		memcpy(m_pBuffer, pData, nSize);
		m_nSize = nSize;
		UpdateDataToGPU();
	}

}// namepace LT