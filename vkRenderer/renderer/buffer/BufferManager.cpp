#include "vkRendererCommon.h"
#include "vkContext.h"
#include "BufferManager.h"

namespace LT {
	BufferManager* BufferManager::s_pBufferManagerInstance = nullptr;

	void BufferManager::Init() {
		s_pBufferManagerInstance = new BufferManager();
	}

	void BufferManager::Release() {
		if (s_pBufferManagerInstance)
		{
			delete s_pBufferManagerInstance;
			s_pBufferManagerInstance = nullptr;
		}
		else
		{
			LOG_WARNING("BufferManager::Release it did not init.");
		}
	}

	BufferManager& BufferManager::GetInstance() {
		RENDERER_ASSERT(s_pBufferManagerInstance, "Buffer Manager did not init.");
		return *s_pBufferManagerInstance;
	}

	BufferManager::BufferManager()
		:m_nBufferIDCount(0)
	{
	}

	BufferManager::~BufferManager()
	{
		if (m_mapBuffers.size() > 0) {
			LOG_ERROR("%s, Buffers did not release.", __FUNCTION__);
		}
	}

	BufferID BufferManager::GenBufferID()
	{
		return static_cast<BufferID>(m_nBufferIDCount++);
	}

	VertexBuffer* BufferManager::CreateVertexBuffer(size_t nSize,const void* pData, uint64_t vertexCount)
	{
		BufferManager& bufferManager = GetInstance();

		// VertexBuffer* pVertexBuffer = new VertexBuffer(bufferManager.GenBufferID(), nSize, pData, vertexCount);
		VertexBuffer* pVertexBuffer = new VertexBuffer(bufferManager.GenBufferID(), nSize, pData, vertexCount);

		RENDERER_ASSERT(pVertexBuffer, "Vertex Buffer create failed.");

		bufferManager.m_mapBuffers[pVertexBuffer->GetBufferID()] = pVertexBuffer;

		return pVertexBuffer;
	}

	DynamicVertexBuffer* BufferManager::CreateDynamicVertexBuffer(size_t nSize, const void* pData, uint64_t vertexCount)
	{
		BufferManager& bufferManager = GetInstance();

		DynamicVertexBuffer* pVertexBuffer = new DynamicVertexBuffer(bufferManager.GenBufferID(), nSize, pData, vertexCount);

		RENDERER_ASSERT(pVertexBuffer, "Dynamic Vertex Buffer create failed.");
		bufferManager.m_mapBuffers[pVertexBuffer->GetBufferID()] = pVertexBuffer;

		return pVertexBuffer;
	}

	StagingBuffer* BufferManager::CreateStagingBuffer(size_t nSize, const void* pData)
	{

		BufferManager& bufferManager = GetInstance();

		StagingBuffer* pStagingBuffer = new StagingBuffer(bufferManager.GenBufferID(), nSize, pData);

		RENDERER_ASSERT(pStagingBuffer, "Staging Buffer create failed.");

		bufferManager.m_mapBuffers[pStagingBuffer->GetBufferID()] = pStagingBuffer;

		return pStagingBuffer;
	}
	IndexBuffer* BufferManager::CreateIndexBuffer(size_t nSize, const void* pData, uint64_t indexCount)
	{
		BufferManager& bufferManager = GetInstance();
		IndexBuffer* pIndexBuffer = new IndexBuffer(bufferManager.GenBufferID(), nSize, pData, indexCount);
		RENDERER_ASSERT(pIndexBuffer, "Index Buffer create failed.");
		bufferManager.m_mapBuffers[pIndexBuffer->GetBufferID()] = pIndexBuffer;
		return pIndexBuffer;
	}
	ConstBuffer* BufferManager::CreateConstBuffer(size_t nSize, const void* pData)
	{
		BufferManager& bufferManager = GetInstance();
		ConstBuffer* pConstBuffer = new ConstBuffer(bufferManager.GenBufferID(), nSize, pData);
		RENDERER_ASSERT(pConstBuffer, "Const Buffer create failed.");
		bufferManager.m_mapBuffers[pConstBuffer->GetBufferID()] = pConstBuffer;
		return pConstBuffer;
	}

	void BufferManager::DeleteBuffer(BufferID nID)
	{
		BufferManager& bufferManager = GetInstance();
		auto iter = bufferManager.m_mapBuffers.find(nID);
		if (iter == bufferManager.m_mapBuffers.end())
		{
			LOG_WARNING("Delete Buffer. Invalid ID");
			return;
		}
		delete iter->second;
		bufferManager.m_mapBuffers.erase(iter);
	}
	void BufferManager::DeleteBuffer(Buffer* pBuffer)
	{
		DeleteBuffer(pBuffer->GetBufferID());
	}

	vk::Buffer BufferManager::GetNativeDeviceBuffer(BufferID nID) {
		Buffer* pBuffer = BufferManager::GetBuffer(nID);
		if (pBuffer)
		{
			return pBuffer->GetNativeBuffer();
		}
		return VK_NULL_HANDLE;
	}

	void BufferManager::SetBufferName(BufferID nID, const char* szName)
	{
#if LT_VK_DEBUG_EXT
		if (!szName)
		{
			return;
		}
		Buffer* pBuffer = BufferManager::GetBuffer(nID);
		if (!pBuffer)
		{
			LOG_WARNING("Set Buffer Name. Invalid ID");
			return;
		}
		vk::Buffer vkBuffer = pBuffer->GetNativeBuffer();
		if (!vkBuffer)
		{
			return;
		}

		VkDebugUtilsObjectNameInfoEXT sNameInfo = {};
		sNameInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT;
		sNameInfo.objectType = VK_OBJECT_TYPE_BUFFER;
		sNameInfo.objectHandle = reinterpret_cast<uint64_t>(static_cast<VkBuffer>(vkBuffer));
		sNameInfo.pObjectName = szName;
		LT_SetDebugUtilsObjectName(sNameInfo);
#endif
	}

	void BufferManager::SetBufferData(BufferID nID, const void* pData, size_t nSize, size_t nOffset)
	{
		BufferManager& bufferManager = GetInstance();
		auto iter = bufferManager.m_mapBuffers.find(nID);
		if (iter == bufferManager.m_mapBuffers.end())
		{
			LOG_WARNING("Set Buffer Data. Invalid ID");
			return;
		}
		iter->second->SetBufferData(pData, nSize, nOffset);
	}

	void BufferManager::RebuildBuffer(BufferID nID, const void* pData, size_t nSize)
	{
		BufferManager& bufferManager = GetInstance();
		auto iter = bufferManager.m_mapBuffers.find(nID);
		if (iter == bufferManager.m_mapBuffers.end())
		{
			LOG_WARNING("Rebuild Buffer. Invalid ID");
			return;
		}
		iter->second->RebuildBuffer(pData, nSize);
	}


	Buffer* BufferManager::GetBuffer(BufferID nID) {
		auto& mapBuffer = BufferManager::GetInstance().m_mapBuffers;
		if (nID > INVALID_BUFFER_ID)
		{
			auto iter = mapBuffer.find(nID);
			if (iter != mapBuffer.end())
			{
				return iter->second;
			}
		}

		return nullptr;
	}
	IndexBuffer* BufferManager::GetIndexBuffer(BufferID nID) {
		Buffer* pBuffer = BufferManager::GetBuffer(nID);
		return dynamic_cast<IndexBuffer*>(pBuffer);
	}
} // namespace LT