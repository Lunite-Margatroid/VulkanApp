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

		const VertexIndex* m_pFaceIndex;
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


		// Face图元的数量
		uint32_t m_nFaceCount;
		// array m_pFaceIndex的len
		uint32_t m_nVertexIndexCountOfFace;

		// m_pIndex的图元
		vk::PrimitiveTopology m_ePrimitive;
		// face的图元
		vk::PrimitiveTopology m_eFacePrimitive;

		VertexChannelFlag m_nVertexChannelFlag;

		// 用于返回空指针的引用
		static const float* s_pDummyPtr;
	private:
		void CheckAndAsignVertexCount(uint32_t nCount);
		void CheckAndAsignFaceCount(uint32_t nCount);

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

		// TODO: 待实现
		template<VertexChannel eChannel>
		const float*& GetVertexChannelRef() {
			if constexpr (eChannel == VertexChannel::ePosition) {
				return reinterpret_cast<const float*&>(m_pPosition);
			}

			return s_pDummyPtr;
		}

		const float*& GetVertexChannelRef(VertexChannel eChannel);

		template<VertexChannel eChannel>
		const float* GetVertexChannel() const {
			return GetVertexChannelRef<eChannel>();
		}

		void GetVertexChannel(VertexChannel eChannel, const float*& pOutData) const;
		void GetVertexChannels(std::span<VertexChannel> channels, std::vector<const float*>& vecOutPinters) const;
	protected:
		IMesh(MeshID nID);
	public:


		virtual ~IMesh();

		MeshID GetID() const;

		uint32_t GetVertexCount()const { return m_nVertexCount; }
		uint32_t GetIndexCount()const { return m_nIndexCount; }
		uint32_t GetFaceCount()const { return m_nFaceCount; }
		uint32_t GetVertexIndexCountOfFace()const { return m_nVertexIndexCountOfFace; }

		// float3
		void SetVertexPosition(const SPosition* pData, uint32_t nCount);
		// 移交内存所有权
		void MoveVertexPosition(SPosition* pData, uint32_t nCount);
		const SPosition* GetVertexPosition()const { return m_pPosition; };

		void SetIndexBuffer(const VertexIndex* pData, uint32_t nCount);
		const VertexIndex* GetIndexBuffer()const;


		// 一般是 eTriangleList 不保证其他类型的三角图元正确
		void SetPrimitive(vk::PrimitiveTopology ePrimitive);
		vk::PrimitiveTopology GetPrimitive() const { return m_ePrimitive; }

		void SetNormal(const SNormal* pData, uint32_t nCount);
		// 移交内存所有权
		void MoveNormal(SNormal* pData, uint32_t nCount);
		const SNormal* GetNormal() const { return m_pNormal; }


		void SetTangent(const STangent* pData, uint32_t nCount);
		// 移交内存所有权
		void MoveTangent(STangent* pData, uint32_t nCount);
		const STangent* GetTangent() const { return m_pTangent; }

		void SetBitangent(const SBitangent* pData, uint32_t nCount);
		// 移交内存所有权
		void MoveBitangent(SBitangent* pData, uint32_t nCount);
		const SBitangent* GetBitangent() const { return m_pBitangent; }


		// face
		// 0xffffffffu 图元重启动
		void SetFaces(const VertexIndex* pData, uint32_t nCount);
		// 设置面索引 移交内存所有权
		void MoveFaces(VertexIndex* pData, uint32_t nCount);
		const VertexIndex* GetFaces() { return m_pFaceIndex; }

		// 一般是 eTriangleList, eTriangleStrip或eTriangleFan 不保证其他类型的三角图元正确
		void SetFacePrimitive(vk::PrimitiveTopology ePrimitive);
		vk::PrimitiveTopology GetFacePrimitive() const { return m_eFacePrimitive; }


		void SetFaceNormal(const SNormal* pData, uint32_t nCount);
		// 设置面法线 移交内存所有权
		void MoveFaceNormal(SNormal* pData, uint32_t nCount);
		const SNormal* GetFaceNormal()const { return m_pFaceNormal; }

		void SetFaceTangent(const STangent* pData, uint32_t nCount);
		void MoveFaceTangent(STangent* pData, uint32_t nCount);
		const STangent* GetFaceTangent() const { return m_pFaceTangent; }

		void SetFaceBitangent(const SBitangent* pData, uint32_t nCount);
		void MoveFaceBitangent(SBitangent* pData, uint32_t nCount);
		const SBitangent* GetFaceBitangent() const { return m_pFaceBitangent; }

		// 设置UV
		// nUVIndex只能是{0,1}
		void SetUV(const SUV* pData, uint32_t nCount, int32_t nUVIndex);
		void MoveUV(SUV* pData, uint32_t nCount, int32_t nUVIndex);

		// nUVIndex只能是{2,3,4}
		void SetUVW(const SUVW* pData, uint32_t nCount, int32_t nUVIndex);
		void MoveUVW(SUVW* pData, uint32_t nCount, int32_t nUVIndex);


		const SUV* GetUV0() const { return m_pUV0; }
		const SUV* GetUV1() const { return m_pUV1; }
		const SUVW* GetUVW2() const { return m_pUVW2; }
		const SUVW* GetUVW3() const { return m_pUVW3; }
		const SUVW* GetUVW4() const { return m_pUVW4; }

		void SetAO(const float* pData, uint32_t nCount);
		void MoveAO(float* pData, uint32_t);

		const float* GetAO() const { return m_pVertAO; }

		void SetVertColor(const SColor* pData, uint32_t nCount);
		void MoveVertColor(SColor* pData, uint32_t nCount);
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

	};
} // namespace LT