#pragma once
#include "Buffer.h"
#include "StagingBuffer.h"
#include "VertexBuffer.h"
#include "IndexBuffer.h"
#include "ConstBuffer.h"
#include "DynamicVertexBuffer.hpp"

#include "MeshManager.hpp"


namespace LT {
	class BufferManager {
	private:
		std::map<BufferID, Buffer*> m_mapBuffers;

		int64_t m_nBufferIDCount;

	private:
		BufferManager();
		~BufferManager();

		BufferID GenBufferID();
	private:
		static BufferManager* s_pBufferManagerInstance;

	public:

		static void Init();
		static void Release();

		static BufferManager& GetInstance();

		static VertexBuffer* CreateVertexBuffer(size_t nSize, const void *pData, uint64_t vertexCount);
		static DynamicVertexBuffer* CreateDynamicVertexBuffer(size_t nSize, const void* pData, uint64_t vertexCount);
		static StagingBuffer* CreateStagingBuffer(size_t nSize, const void* pData);
		static IndexBuffer* CreateIndexBuffer(size_t nSize, const void* pData, uint64_t indexCount);
		static ConstBuffer* CreateConstBuffer(size_t nSize, const void* pData);

		static vk::Buffer GetNativeDeviceBuffer(BufferID nID);

		/// <summary>
		/// 为指定ID的Buffer设置调试名称(Debug构建下生效)
		/// </summary>
		static void SetBufferName(BufferID nID, const char* szName);

		static void SetBufferData(BufferID nID, const void* pData, size_t nSize, size_t nOffset);
		/// <summary>
		/// 保留id 重置Buffer size 和 content
		/// </summary>
		/// <param name="nID"></param>
		/// <param name="pData"></param>
		/// <param name="nSize"></param>
		static void RebuildBuffer(BufferID nID, const void* pData, size_t nSize);

		static Buffer* GetBuffer(BufferID nID);
		static IndexBuffer* GetIndexBuffer(BufferID nID);

		template<typename TBuffer>
		static TBuffer* GetBuffer(BufferID nID) {
			auto& mapBuffer = BufferManager::GetInstance().m_mapBuffers;
			if (nID > INVALID_BUFFER_ID)
			{
				auto iter = mapBuffer.find(nID);
				if (iter != mapBuffer.end())
				{
					TBuffer* pBuffer = nullptr;
#ifdef _DEBUG
					pBuffer = dynamic_cast<TBuffer*>(iter->second);
					if (pBuffer == nullptr)
					{
						LOG_ERROR("Failed to cast buffer to requested type.");
						RENDERER_ASSERT(false, "Failed to cast buffer to requested type.");
					}
#else
					pBuffer = reinterpret_cast<TBuffer*>(iter->second);
#endif
					return pBuffer;
				}
			}

			return nullptr;
		}

		static void DeleteBuffer(BufferID nID );
		static void DeleteBuffer(Buffer* pBuffer);
	};

} // namespace LT