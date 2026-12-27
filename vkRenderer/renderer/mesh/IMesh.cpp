// Mesh的基类
#include "vkRendererCommon.h"
#include "IMesh.hpp"
#include "RenderPass.hpp"

#include "BufferManager.h"

namespace LT {
	namespace {
		void SortVertexChannelBuffers(std::vector<VertexChannel> &vecInOutChannels, std::vector<const float*>& vecInOutPointers) {
			RENDERER_ASSERT(vecInOutChannels.size() == vecInOutPointers.size(), "Channel and Pointer Count Mismatch.");
			RENDERER_ASSERT(vecInOutChannels.size() <= VERTEX_CHANNEL_TOTAL_COUNT, "Channel Count Exceed Limit.");
			if(vecInOutChannels.size() < 2)
			{
				return;
			}

			// 按VertexChannel的bit位从小到大排序 输出顺序与GenVertexBuffer保持一致
			// VertexChannel的值都是2的幂 数值升序即bit位升序
			std::vector<uint32_t> vecIndex(vecInOutChannels.size());
			for (uint32_t i = 0; i < vecIndex.size(); i++)
			{
				vecIndex[i] = i;
			}
			std::sort(vecIndex.begin(), vecIndex.end(), [&vecInOutChannels](uint32_t a, uint32_t b) {
				return static_cast<uint32_t>(vecInOutChannels[a]) < static_cast<uint32_t>(vecInOutChannels[b]);
				});

			std::vector<VertexChannel> vecSortedChannels(vecInOutChannels.size());
			std::vector<const float*> vecSortedVertexBuffers(vecInOutPointers.size());
			for (uint32_t i = 0; i < vecIndex.size(); i++)
			{
				vecSortedChannels[i] = vecInOutChannels[vecIndex[i]];
				vecSortedVertexBuffers[i] = vecInOutPointers[vecIndex[i]];
			}

			vecInOutChannels = std::move(vecSortedChannels);
			vecInOutPointers = std::move(vecSortedVertexBuffers);
		}
	
		void CalcVertexChannelsSizeAndOffset(VertexChannelFlag nFlag, std::map<VertexChannel, std::pair<size_t, size_t>>& mapSizesAndOffsets, uint32_t nVertexCount)
		{
			size_t nOffset = 0;
			for(int i =0;i < VERTEX_CHANNEL_TOTAL_COUNT; ++i)
			{
				if(nFlag & (1ULL << i))
				{
					VertexChannel eChannel = static_cast<VertexChannel>(1ULL << i);
					size_t nSize = VERTEX_DIMENSION[i] * sizeof(float) * nVertexCount;
					mapSizesAndOffsets[eChannel] = std::make_pair(nSize, nOffset);

					nOffset += nSize;
				}
			}

		}

		void CalcVertexChannelsSizeAndOffset(VertexChannelFlag nFlag, std::vector<std::pair<size_t, size_t>>& mapSizesAndOffsets, uint32_t nVertexCount)
		{
			size_t nOffset = 0;
			mapSizesAndOffsets.clear();
			for (int i = 0; i < VERTEX_CHANNEL_TOTAL_COUNT; ++i)
			{
				if (nFlag & (1ULL << i))
				{
					size_t nSize = VERTEX_DIMENSION[i] * sizeof(float) * nVertexCount;
					mapSizesAndOffsets.push_back(std::make_pair(nSize, nOffset));
					nOffset += nSize;
				}
			}

		}

	}

	// 用于返回空指针的引用
	const float* IMesh::s_pDummyPtr = nullptr;

	MeshID IMesh::GetID() const {
		return m_nID;
	}


	void IMesh::SetVertexBuffers(std::span<const float*> vecVertexBuffers, std::span<VertexChannel> channels)
	{
		RENDERER_ASSERT(vecVertexBuffers.size() == channels.size(), "Channel and Pointer Count Mismatch.");
		if (m_nVertexBuffer == INVALID_BUFFER_ID)
		{
			LOG_WARNING("%s: Vertex Buffer is not created.", __FUNCTION__);
		}

		VertexBuffer* pVertexBuffer = BufferManager::GetBuffer<VertexBuffer>(m_nVertexBuffer);
		RENDERER_ASSERT(pVertexBuffer, "Vertex Buffer is not found.");

		// 计算每个通道数据大小和offset
		std::map<VertexChannel, std::pair<size_t, size_t>> mapSizesAndOffsets;
		CalcVertexChannelsSizeAndOffset(m_nVertexChannelFlag, mapSizesAndOffsets, m_nVertexCount);

		for (int i = 0; i < vecVertexBuffers.size(); ++i)
		{
			VertexChannel eChannel = channels[i];
			auto iter = mapSizesAndOffsets.find(eChannel);
			if (iter != mapSizesAndOffsets.end())
			{
				size_t nSize = iter->second.first;
				size_t nOffset = iter->second.second;
				pVertexBuffer->SetBufferData(vecVertexBuffers[i], nSize, nOffset);
			}
		}

	}

	void IMesh::AddVertexChannels(std::span<VertexChannel> channels, std::span<const float*> vecVertexBuffers)
	{
		std::vector<VertexChannel> vecNewChannels;
		for (VertexChannel eChannel : channels)
		{
			if ((m_nVertexChannelFlag & static_cast<uint64_t>(eChannel)) == 0)
			{
				vecNewChannels.push_back(eChannel);
			}
		}
		if(vecNewChannels.empty())
		{
			return;
		}

		for (int i = 0; i < VERTEX_CHANNEL_TOTAL_COUNT; ++i) {
			if(m_nVertexChannelFlag & (1ULL << i))
			{
				vecNewChannels.push_back(static_cast<VertexChannel>(1ULL << i));
			}
		}
		//vecNewChannels = 扩充通道后的通道集合

		// 为传入的新数据创建映射
		std::map<VertexChannel, const float*> mapNewChannelData;
		for (int i = 0; i < vecVertexBuffers.size(); ++i) {
			mapNewChannelData[channels[i]] = vecVertexBuffers[i];
		}

		// 扩充顶点通道
		// 拷贝原本的数据 重建顶点缓冲
		std::vector<float*> vecDatas;
		util::Defer defer([&]() {
			for (float* pData : vecDatas)
			{
				if(pData)
				{
					delete[] pData;
				}
			}
			});

		for(VertexChannel eChannel : vecNewChannels)
		{
			const float* pData = nullptr;
			GetVertexChannel(eChannel, pData);

			if (pData == nullptr)
			{
				auto iter = mapNewChannelData.find(eChannel);
				if (iter != mapNewChannelData.end())
				{
					pData = iter->second;
				}
			}

			if(pData)
			{
				// countr_zero返回低位0的个数 即bit位索引
				float* pDataCopy = new float[m_nVertexCount * VERTEX_DIMENSION[std::countr_zero(static_cast<uint64_t>(eChannel))]];
				memcpy(pDataCopy, pData, m_nVertexCount * VERTEX_DIMENSION[std::countr_zero(static_cast<uint64_t>(eChannel))] * sizeof(float));
				vecDatas.push_back(pDataCopy);
			}
			else
			{
				vecDatas.push_back(nullptr);
			}
			// 更新Flag
			m_nVertexChannelFlag |= static_cast<uint64_t>(eChannel);
		}

		std::vector<const float*> vecTempDatas(vecDatas.begin(), vecDatas.end());
		RebuildVertexBuffer(vecTempDatas, vecNewChannels, m_nVertexCount);
	}

	const float*& IMesh::GetVertexChannelRef(VertexChannel eChannel)
	{
		switch (eChannel)
		{
		case LT::VertexChannel::Position:
			return GetVertexChannelRef<LT::VertexChannel::Position>();
			break;
		case LT::VertexChannel::UV:
			return GetVertexChannelRef<LT::VertexChannel::UV>();
			break; 
		case (static_cast<VertexChannel>(static_cast<int>(LT::VertexChannel::UV )<< 1)):
			return GetVertexChannelRef<static_cast<VertexChannel>(static_cast<int>(LT::VertexChannel::UV) << 1)>();
			break;
		case (static_cast<VertexChannel>(static_cast<int>(LT::VertexChannel::UV) << 2)):
			return GetVertexChannelRef<static_cast<VertexChannel>(static_cast<int>(LT::VertexChannel::UV) << 2)>();
			break;
		case (static_cast<VertexChannel>(static_cast<int>(LT::VertexChannel::UV) << 3)):
			return GetVertexChannelRef<static_cast<VertexChannel>(static_cast<int>(LT::VertexChannel::UV) << 3)>();
			break;
		case (static_cast<VertexChannel>(static_cast<int>(LT::VertexChannel::UV) << 4)):
			return GetVertexChannelRef<static_cast<VertexChannel>(static_cast<int>(LT::VertexChannel::UV) << 4)>();
			break;
		case LT::VertexChannel::Normal:
			return GetVertexChannelRef<LT::VertexChannel::Normal>();
			break;
		case LT::VertexChannel::Tangent:
			return GetVertexChannelRef<LT::VertexChannel::Tangent>();
			break;
		case LT::VertexChannel::Bitangent:
			return GetVertexChannelRef<LT::VertexChannel::Bitangent>();
			break;
		case LT::VertexChannel::Color:
			return GetVertexChannelRef<LT::VertexChannel::Color>();
			break;
		case LT::VertexChannel::AO:
			return GetVertexChannelRef<LT::VertexChannel::AO>();
			break;
		default:
			RENDERER_ASSERT(false, "Invalid Vertex Channel.");
			return s_pDummyPtr;
			break;
		}
		RENDERER_ASSERT(false, "Invalid Vertex Channel.");
		return s_pDummyPtr;
	}

	IMesh::IMesh(MeshID nID)
		: m_nID(nID)
		, m_nVertexBuffer(INVALID_BUFFER_ID)
		, m_nIndexBuffer(INVALID_BUFFER_ID)
		, m_pPosition(nullptr)
		, m_pNormal(nullptr)
		, m_pTangent(nullptr)
		, m_pBitangent(nullptr)
		, m_pUV0(nullptr)
		, m_pUV1(nullptr)
		, m_pUVW2(nullptr)
		, m_pUVW3(nullptr)
		, m_pUVW4(nullptr)
		, m_pFaceIndex(nullptr)
		, m_pFaceNormal(nullptr)
		, m_pFaceTangent(nullptr)
		, m_pFaceBitangent(nullptr)
		, m_pVertColor(nullptr)
		, m_pVertAO(nullptr)
		, m_nVertexCount(0u)
		, m_nIndexCount(0u)
		, m_nFaceCount(0u)
		, m_nVertexIndexCountOfFace(0u)
		, m_ePrimitive(vk::PrimitiveTopology::eTriangleList)
		, m_eFacePrimitive(vk::PrimitiveTopology::eTriangleList)
		, m_nVertexChannelFlag(0)
	{

	}


	IMesh::~IMesh() {

	}

	void IMesh::CheckAndAsignVertexCount(uint32_t nCount)
	{
		if (m_nVertexCount == 0u)
		{
			m_nVertexCount = nCount;
		}
		else
		{
			if (m_nVertexCount != nCount)
			{
				throw MeshVertexCountError();
			}
		}
	}

	void IMesh::CheckAndAsignFaceCount(uint32_t nCount)
	{
		if (m_nFaceCount == 0u)
		{
			m_nFaceCount = nCount;
		}
		else
		{
			if (m_nFaceCount != nCount)
			{
				throw MeshFaceCountError();
			}
		}
	}

	void IMesh::RefreshPointers()
	{
		if(m_nVertexBuffer == INVALID_BUFFER_ID)
			return;

		std::vector<std::pair<size_t, size_t>> vecSizesAndOffsets;
		CalcVertexChannelsSizeAndOffset(m_nVertexChannelFlag, vecSizesAndOffsets, m_nVertexCount);
		VertexBuffer* pVertexBuffer = BufferManager::GetBuffer<VertexBuffer>(m_nVertexBuffer);
		RENDERER_ASSERT(pVertexBuffer, "Vertex Buffer is not found.");

		uint8_t *pData = pVertexBuffer->Data();

		int nCount = 0;
		for(int i =0;i < VERTEX_CHANNEL_TOTAL_COUNT; ++i)
		{
			if(m_nVertexChannelFlag & (1 << i))
			{
				const auto& [nSize, nOffset] = vecSizesAndOffsets[nCount ++ ];
				GetVertexChannelRef(static_cast<VertexChannel>(1 << i)) = reinterpret_cast<const float*>(pData + nOffset);
			}
			else
			{
				GetVertexChannelRef(static_cast<VertexChannel>(1 << i)) = nullptr;
			}
		}

	}

	void IMesh::SetVertexBuffer(const float* pData, VertexChannel nVertexChannel)
	{
		std::array<const float*, 1> arrPData{pData};
		std::array<VertexChannel, 1> arrChannels{nVertexChannel};
		SetVertexBuffers(arrPData, arrChannels);
	}

	// float3
	void IMesh::SetVertexPosition(const SPosition* pData, uint32_t nCount) {
		auto* pPosition = new SPosition[nCount];
		memcpy(pPosition, pData, nCount * sizeof(SPosition));
		MoveVertexPosition(pPosition, nCount);
	}

	void IMesh::MoveVertexPosition(SPosition* pData, uint32_t nCount)
	{
		CheckAndAsignVertexCount(nCount);
		if (m_pPosition)
		{
			throw MeshRepeatSetMeshData();
		}

		m_pPosition = pData;
	}

	void IMesh::SetIndexBuffer(const VertexIndex* pData, uint32_t nCount) {
		m_nIndexCount = nCount;
		if (nCount == 0)
		{
			BufferManager::DeleteBuffer(m_nVertexBuffer);
			m_nVertexBuffer = INVALID_BUFFER_ID;
			return;
		}
		if (m_nVertexBuffer == INVALID_BUFFER_ID)
		{
			BufferManager::CreateIndexBuffer(m_nIndexCount * sizeof(VertexIndex), pData, m_nIndexCount);
		}
		else
		{
			BufferManager::RebuildBuffer(m_nVertexBuffer, pData, nCount * sizeof(VertexIndex));
			IndexBuffer* pIndexBuffer = nullptr;
#ifdef _DEBUG
			pIndexBuffer = dynamic_cast<IndexBuffer*>(BufferManager::GetBuffer(m_nVertexBuffer));
#else
			pIndexBuffer = reinterpret_cast<IndexBuffer*>(BufferManager::GetBuffer(m_nVertexBuffer));
#endif // _DEBUG
			RENDERER_ASSERT(pIndexBuffer, "Buffer Type Error.");
			pIndexBuffer->SetIndexCount(m_nVertexBuffer);
			
		}

	}
	const IMesh::VertexIndex* IMesh::GetIndexBuffer() const
	{
		Buffer*pBuffer = BufferManager::GetBuffer(m_nIndexBuffer);
		if (pBuffer)
		{
			return reinterpret_cast<IMesh::VertexIndex*>(pBuffer->Data());
		}

		return nullptr;
	}

	void IMesh::SetPrimitive(vk::PrimitiveTopology ePrimitive) {
		m_ePrimitive = ePrimitive;
	}
	void IMesh::SetNormal(const SNormal* pData, uint32_t nCount) {

	}

	void IMesh::SetTangent(const STangent* pData, uint32_t nCount) {

	}


	void IMesh::SetBitangent(const SBitangent* pData, uint32_t nCount) {

	}
	
	void IMesh::SetFaces(const IMesh::VertexIndex* pData, uint32_t nCount) {

	}

	void IMesh::SetFacePrimitive(vk::PrimitiveTopology ePrimitive) {
		m_eFacePrimitive = ePrimitive;
	}
	void IMesh::SetFaceNormal(const SNormal* pData, uint32_t nCount) {


	}

	void IMesh::SetFaceTangent(const STangent* pData, uint32_t nCount)
	{

	}

	void IMesh::SetFaceBitangent(const SBitangent* pData, uint32_t nCount)
	{
	}

	void IMesh::SetUV(const SUV* pData, uint32_t nCount, int32_t nUVIndex) {
		if (nUVIndex != 0u && nUVIndex != 1u)
		{
			return;
		}

	}

	void IMesh::SetUVW(const SUVW* pData, uint32_t nCount, int32_t nUVIndex) {
		if (nUVIndex != 2u && nUVIndex != 3u && nUVIndex != 4u)
		{
			return;
		}
	}
	void IMesh::SetAO(const float* pData, uint32_t nCount)
	{

	}
	void IMesh::MoveAO(float* pData, uint32_t nCount)
	{

	}
	void IMesh::SetVertColor(const SColor* pData, uint32_t nCount)
	{

	}

	void IMesh::RebuildVertexBuffer(std::span<const float*> vecVertexBuffers, std::span<VertexChannel> channels, uint32_t nVertexCount)
	{
		RENDERER_ASSERT(vecVertexBuffers.size() == channels.size(), "Vertex Buffer is error.");

		m_nVertexCount = nVertexCount;
		if (nVertexCount == 0)
		{
			BufferManager::DeleteBuffer(m_nVertexBuffer);
			m_nVertexBuffer = INVALID_BUFFER_ID;
			return;
		}

		std::vector<const float*> vecSortedVertexBuffers(vecVertexBuffers.begin(), vecVertexBuffers.end());
		std::vector<VertexChannel> vecSortedChannels(channels.begin(), channels.end());

		// 按VertexChannel的bit位从小到大排序 输出顺序与GenVertexBuffer保持一致
		// VertexChannel的值都是2的幂 数值升序即bit位升序
		SortVertexChannelBuffers(vecSortedChannels, vecSortedVertexBuffers);

		// 计算顶点缓冲大小
		size_t nSize = 0;
		m_nVertexChannelFlag = 0;
		for (VertexChannel eChannel : vecSortedChannels) {
			m_nVertexChannelFlag |= static_cast<uint64_t>(eChannel);
		}

		for (int i = 0;i < VERTEX_CHANNEL_TOTAL_COUNT; ++i) {
			if ((m_nVertexChannelFlag >> i) & 1) {
				nSize += VERTEX_DIMENSION[i] * sizeof(float) * nVertexCount;
			}
		}

		// 整合数据
		std::unique_ptr<uint8_t[]> pVertexBuffer (new uint8_t[nSize]);
		std::vector<size_t> vecOffets(vecSortedChannels.size());
		size_t nOffset = 0;
		for (int i = 0;i < vecSortedChannels.size();++i ) {
			VertexChannel eChannel = vecSortedChannels[i];
			// countr_zero返回低位0的个数 即bit位索引
			uint32_t nVertexChannelIndex = std::countr_zero(static_cast<uint64_t>(eChannel));
			RENDERER_ASSERT(nVertexChannelIndex >= 0 && nVertexChannelIndex < VERTEX_CHANNEL_TOTAL_COUNT, "Channel Flag Bit Error");
			uint32_t nVertexChannelSize = VERTEX_DIMENSION[nVertexChannelIndex] * sizeof(float) * nVertexCount;
			if (vecSortedVertexBuffers[i])
			{
				memcpy(pVertexBuffer.get(), vecSortedVertexBuffers[i], nVertexChannelSize);
			}
			else
			{
				memset(pVertexBuffer.get(), 0, nVertexChannelSize);
			}

			nOffset += nVertexChannelSize;
		}

		if (m_nVertexBuffer == INVALID_BUFFER_ID)
		{
			m_nVertexBuffer = BufferManager::CreateVertexBuffer(nSize, pVertexBuffer.get(), m_nVertexCount)->GetBufferID();
		}
		else
		{
			BufferManager::RebuildBuffer(m_nVertexBuffer, pVertexBuffer.get(), nSize);
			VertexBuffer* pVertexBuffer = nullptr;
#ifdef _DEBUG
			pVertexBuffer = dynamic_cast<VertexBuffer*>(BufferManager::GetBuffer(m_nVertexBuffer));
#else
			pVertexBuffer = reinterpret_cast<VertexBuffer*>(BufferManager::GetBuffer(m_nVertexBuffer));
#endif // _DEBUG
			if (pVertexBuffer)
			{
				pVertexBuffer->SetVertexCount(m_nVertexCount);
			}
			else
			{
				RENDERER_ASSERT(false, "Buffer Type Error.");
			}

		}


	}
	RenderFlagType IMesh::GetRenderPassFlag(int nFlag) const
	{
		// 形参nFlag暂时不使用
		RenderFlagType nFlagOut = 0;

		// 顶点通道 仅包含实际存在数据的通道
		if (m_pPosition)
		{
			nFlagOut |= static_cast<RenderFlagType>(VertexChannel::Position);
		}
		if (m_pUV0)
		{
			nFlagOut |= static_cast<RenderFlagType>(VertexChannel::UV);
		}
		if (m_pUV1)
		{
			nFlagOut |= static_cast<RenderFlagType>(VertexChannel::UV) << 1;
		}
		if (m_pUVW2)
		{
			nFlagOut |= static_cast<RenderFlagType>(VertexChannel::UV) << 2;
		}
		if (m_pUVW3)
		{
			nFlagOut |= static_cast<RenderFlagType>(VertexChannel::UV) << 3;
		}
		if (m_pUVW4)
		{
			nFlagOut |= static_cast<RenderFlagType>(VertexChannel::UV) << 4;
		}
		if (m_pNormal)
		{
			nFlagOut |= static_cast<RenderFlagType>(VertexChannel::Normal);
		}
		if (m_pTangent)
		{
			nFlagOut |= static_cast<RenderFlagType>(VertexChannel::Tangent);
		}
		if (m_pBitangent)
		{
			nFlagOut |= static_cast<RenderFlagType>(VertexChannel::Bitangent);
		}
		if (m_pVertColor)
		{
			nFlagOut |= static_cast<RenderFlagType>(VertexChannel::Color);
		}
		if (m_pVertAO)
		{
			nFlagOut |= static_cast<RenderFlagType>(VertexChannel::AO);
		}

		// m_pIndex的图元类型
		SetPrimitiveTopology(nFlagOut, m_ePrimitive);

		return nFlagOut;
	}
} // namespace LT