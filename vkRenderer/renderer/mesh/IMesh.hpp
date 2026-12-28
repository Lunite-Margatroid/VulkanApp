// IMesh.h
// 渲染器的Mesh的虚基类
#pragma once

namespace LT {
	using GenVertexBufferFlag = RenderFlagType;


	class IMesh {
		friend class MeshManager;
	protected:
		DECLEAR_CUSTOMED_EXCEPTION_DERIVE_FROM_RUNTIME_EXCEPT(MeshVertexCountError, "Vector Count is wrong with Vertex Count.");
		DECLEAR_CUSTOMED_EXCEPTION_DERIVE_FROM_RUNTIME_EXCEPT(MeshFaceCountError, "Vector Count is wrong with Face Count.");
		DECLEAR_CUSTOMED_EXCEPTION_DERIVE_FROM_RUNTIME_EXCEPT(MeshRepeatSetMeshData, "Changing Mesh Data is not supported.");

	public:
		struct SPosition {
			float x, y, z;
		};

		struct SNormal {
			float x, y, z;
		};

		struct STangent {
			float x, y, z;
		};

		struct SBitangent {
			float x, y, z;
		};

		struct SUV {
			float u, v;
		};

		struct SUVW {
			float u, v, w;
		};

		struct SColor {
			float r, g, b, a;
		};

		using VertexIndex = uint32_t;


	protected:
		MeshID m_nID;
		BufferID m_nVertexBuffer;
		BufferID m_nIndexBuffer;
		const SPosition* m_pPosition;
		const SNormal* m_pNormal;
		const STangent* m_pTangent;
		const SBitangent* m_pBitangent;
		const SUV* m_pUV0;
		const SUV* m_pUV1;
		const SUVW* m_pUVW2;
		const SUVW* m_pUVW3;
		const SUVW* m_pUVW4;

		const VertexIndex* m_pIndex;

		const SNormal* m_pFaceNormal;
		const STangent* m_pFaceTangent;
		const SBitangent* m_pFaceBitangent;

		const SColor* m_pVertColor;
		const float* m_pVertAO;

		// 顶点的数量
		// len of m_pPosition array
		uint32_t m_nVertexCount;
		// len of index array
		uint32_t m_nIndexCount;


		// 图元类型
		vk::PrimitiveTopology m_ePrimitive;

		VertexChannelFlag m_nVertexChannelFlag;

		// 用于返回空指针的引用
		static const float* s_pDummyPtr;
	private:
		void RefreshPointers();
		/// <summary>
		/// 开辟顶点缓冲通道。
		/// 如果传入的通道已经存在，则会被无视。
		/// 如果没有传入数据，则会被初始化为nullptr
		/// 如果传入的通道不存在，且数据不为nullptr，则数据会被拷贝到新的通道中。
		/// </summary>
		/// <param name="channels"></param>
		/// <param name="vecVertexBuffers"></param>
		void AddVertexChannels(std::span<VertexChannel> channels, std::span<const float*> vecVertexBuffers);

		// 根据通道枚举返回对应成员指针的引用
		// 统一以const float*&的形式返回 便于按通道读写(写入时由调用方保证类型和尺寸一致)
		template<VertexChannel eChannel>
		const float*& GetVertexChannelRef() {
			if constexpr (eChannel == VertexChannel::Position) {
				return reinterpret_cast<const float*&>(m_pPosition);
			}
			else if constexpr (eChannel == VertexChannel::UV) {
				return reinterpret_cast<const float*&>(m_pUV0);
			}
			else if constexpr (eChannel == static_cast<VertexChannel>(VERTEX_UV1_BIT_FLAG)) {
				return reinterpret_cast<const float*&>(m_pUV1);
			}
			else if constexpr (eChannel == static_cast<VertexChannel>(VERTEX_UV2_BIT_FLAG)) {
				return reinterpret_cast<const float*&>(m_pUVW2);
			}
			else if constexpr (eChannel == static_cast<VertexChannel>(VERTEX_UV3_BIT_FLAG)) {
				return reinterpret_cast<const float*&>(m_pUVW3);
			}
			else if constexpr (eChannel == static_cast<VertexChannel>(VERTEX_UV4_BIT_FLAG)) {
				return reinterpret_cast<const float*&>(m_pUVW4);
			}
			else if constexpr (eChannel == VertexChannel::Normal) {
				return reinterpret_cast<const float*&>(m_pNormal);
			}
			else if constexpr (eChannel == VertexChannel::Tangent) {
				return reinterpret_cast<const float*&>(m_pTangent);
			}
			else if constexpr (eChannel == VertexChannel::Bitangent) {
				return reinterpret_cast<const float*&>(m_pBitangent);
			}
			else if constexpr (eChannel == VertexChannel::Color) {
				return reinterpret_cast<const float*&>(m_pVertColor);
			}
			else if constexpr (eChannel == VertexChannel::AO) {
				return m_pVertAO;
			}
			else {
				RENDERER_ASSERT(false, "Invalid Vertex Channel.");
				return s_pDummyPtr;
			}
		}


		const float*& GetVertexChannelRef(VertexChannel eChannel);

		template<VertexChannel eChannel>
		const float* GetVertexChannel() const {
			// 仅读取指针值 通过const_cast复用非const版本的通道映射
			return const_cast<IMesh*>(this)->GetVertexChannelRef<eChannel>();
		}

		void GetVertexChannel(VertexChannel eChannel, const float*& pOutData) const;
		void GetVertexChannels(std::span<VertexChannel> channels, std::vector<const float*>& vecOutPinters) const;

		void RebuildIndexBuffer(const VertexIndex* pIndexBuffer, uint64_t nIndexCount);
	protected:
		IMesh(MeshID nID);
	public:


		virtual ~IMesh();

		MeshID GetID() const;

		uint32_t GetVertexCount()const { return m_nVertexCount; }
		uint32_t GetIndexCount()const { return m_nIndexCount; }

		// float3
		void SetVertexPosition(const SPosition* pData, uint32_t nCount);
		const SPosition* GetVertexPosition()const { return m_pPosition; };

		// 覆盖掉原来的Index
		void SetIndexBuffer(const VertexIndex* pData, uint32_t nCount);
		const VertexIndex* GetIndexBuffer()const;


		// 一般是 eTriangleList 不保证其他类型的三角图元正确
		void SetPrimitive(vk::PrimitiveTopology ePrimitive);
		vk::PrimitiveTopology GetPrimitive() const { return m_ePrimitive; }

		void SetNormal(const SNormal* pData, uint32_t nCount);
		const SNormal* GetNormal() const { return m_pNormal; }
		void SetTangent(const STangent* pData, uint32_t nCount);
		const STangent* GetTangent() const { return m_pTangent; }
		void SetBitangent(const SBitangent* pData, uint32_t nCount);
		const SBitangent* GetBitangent() const { return m_pBitangent; }


		void SetFaceNormal(const SNormal* pData, uint32_t nCount);
		const SNormal* GetFaceNormal()const { return m_pFaceNormal; }

		void SetFaceTangent(const STangent* pData, uint32_t nCount);
		const STangent* GetFaceTangent() const { return m_pFaceTangent; }

		void SetFaceBitangent(const SBitangent* pData, uint32_t nCount);
		const SBitangent* GetFaceBitangent() const { return m_pFaceBitangent; }

		// 设置UV
		// nUVIndex只能是{0,1}
		void SetUV(const SUV* pData, uint32_t nCount, int32_t nUVIndex);

		// nUVIndex只能是{2,3,4}
		void SetUVW(const SUVW* pData, uint32_t nCount, int32_t nUVIndex);


		const SUV* GetUV0() const { return m_pUV0; }
		const SUV* GetUV1() const { return m_pUV1; }
		const SUVW* GetUVW2() const { return m_pUVW2; }
		const SUVW* GetUVW3() const { return m_pUVW3; }
		const SUVW* GetUVW4() const { return m_pUVW4; }

		void SetAO(const float* pData, uint32_t nCount);
		const float* GetAO() const { return m_pVertAO; }

		void SetVertColor(const SColor* pData, uint32_t nCount);
		const SColor* GetVertColor() const { return m_pVertColor; }
		
		/// <summary>
		/// 设置(重置)顶点缓冲
		/// </summary>
		/// <param name="vecVertexBuffers">顶点缓冲指针数组。和channels中的枚举一一对应. 允许传入nullptr</param>
		/// <param name="channels">顶点缓冲枚举数组。请确保和vecVertexBuffers的缓冲一一对应。请确保枚举有效。</param>
		/// <param name="nVertexCount">顶点数量。请确保vecVertexBuffers中的buffer尺寸正确。</param>
		void RebuildVertexBuffer(std::span<const float*> vecVertexBuffers, std::span<VertexChannel> channels, uint32_t nVertexCount);

		/// <summary>
		/// 设置顶点缓冲。如果该通道不存在，则直接跳过。
		/// </summary>
		/// <param name="pData"></param>
		/// <param name="nVertexChannel"></param>
		void SetVertexBuffer(const float* pData, VertexChannel nVertexChannel);
		/// <summary>
		/// 设置顶点缓冲。如果该通道不存在，则直接跳过。
		/// </summary>
		/// <param name="vecVertexBuffers"></param>
		/// <param name="channels"></param>
		void SetVertexBuffers(std::span<const float*> vecVertexBuffers, std::span<VertexChannel> channels);

		RenderFlagType GetRenderPassFlag(int nFlag = 0) const;
		VertexChannelFlag GetVertexChannelFlag() const { return m_nVertexChannelFlag; }

		BufferID GetVertexBufferDeviceID() const { return m_nVertexBuffer; }
		BufferID GetIndexBufferDeviceID() const { return m_nIndexBuffer; }

		std::vector<size_t> GetVertexChannelOffsets();
	};
} // namespace LT