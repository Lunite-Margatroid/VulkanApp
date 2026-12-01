// 材质Shader资源管理器
#pragma once
#include "TypeDef.hpp"
#include "BufferManager.h"

#include "ShaderModuleInfo.hpp"

#include "RenderPass.hpp"
#include "DescriptorSetWrapper.hpp"
#include "LightManager.hpp"

namespace LT {
	class ConstBuffer;

	constexpr uint32_t BLOCK_COUNT_PER_BUFFER_HEAP = 128;
	constexpr uint32_t CONST_BUFFER_OFFSET_ALIGNMENT = 64;

	// Trans Buffer的binding index
	constexpr uint32_t MTL_TRANS_BUFFER_BINDING_INDEX = 0u;
	constexpr ShaderStage MTL_TRANS_BUFFER_BINDING_SPACE = ShaderStage::eVertexShader;
	// Mtl Prop Buffer的binding index
	constexpr uint32_t MTL_PROP_BINDING_INDEX = 2u;
	constexpr ShaderStage MTL_PROP_BINDING_SPACE = ShaderStage::eVertAndFragShader;
	// Mtl Prop Tex的起始binding index
	constexpr uint32_t MTL_TEX_BINDING_MIN = 3u;
	constexpr ShaderStage MTL_TEX_BINDING_SPACE = ShaderStage::eFragmentShader;

	// 2D Trans Buffer的binding index
	constexpr uint32_t TRANS_2D_BUFFER_BINDING_INDEX = 0u;
	constexpr ShaderStage TRANS_2D_BUFFER_BINDING_SPACE = ShaderStage::eVertexShader;
	// ascii Text Texture
	constexpr uint32_t LOG_PASS_TEXTURE_BINDING_INDEX = 1u;
	constexpr ShaderStage LOG_PASS_TEXTURE_BINDING_SPACE = ShaderStage::eFragmentShader;

	// LTC Buffer
	constexpr uint32_t LTC_BUFFER_BINDING_INDEX = 0u;
	constexpr uint32_t LTC_BUFFER_BINDING_SET = static_cast<uint32_t>(ShaderResSpace::eFragmentBuiltIn);
	constexpr ShaderStage LTC_BUFFER_BINDING_SPACE = ShaderStage::eFragmentShader;
	constexpr uint32_t LTC_BUFFER_WIDTH = 128u;
	constexpr uint32_t LTC_BUFFER_HEIGHT = 128u;

	// 材质Shader资源管理器 单例
	// 管理材质的Shader资源（const buffer等）
	class ShaderResourceManager {
		struct BufferWithCounter {
			std::bitset<BLOCK_COUNT_PER_BUFFER_HEAP> flagRef;
			BufferID nBufferID;
			bool bDirt;

			BufferWithCounter();
			BufferWithCounter(BufferID bufferID, bool dirt);
		};

		struct ConstBufferPool {
			std::vector<BufferWithCounter> m_buffers;
			const size_t m_nSizePerBlock;
			const size_t m_nSizePerBlockAligned;

			ConstBufferPool(size_t nSizePerBlock);
			ConstBufferPool(const ConstBufferPool&) = delete;
			ConstBufferPool& operator = (const ConstBufferPool&) = delete;
			ConstBufferPool(ConstBufferPool&&) = default;
			ConstBufferPool& operator = (ConstBufferPool&&) = default;
			~ConstBufferPool();

			BufferWithCounter& GetBuffer(BufferID nID);
			BufferBinding AllocateBuffer();
			void ReleaseBuffer(const BufferBinding& binding);
			void UpdateConstBuffer(const BufferBinding& binding, const void* pData, size_t nOffset, size_t nSize);
			void UpdateConstBuffer(const BufferBinding& binding, const void* pData);
			void UpdateDeviceConstBuffer();
		};

	private:
		int64_t m_nConstBufferHandleCounter;

		// handle到Binding的映射
		// Material Mtl Prop 和 Camera Trans Buffer 都在用
		std::map<ConstBufferHandle, BufferBinding> m_mapHandle;
		// -------------------------- Material Mtl Prop -----------------
		// Buffer的索引
		// BufferID和引用标记
		// 用于材质属性的Buffer Pool
		std::map<MaterialType, ConstBufferPool> m_mapBuffers;
		// 目前仅用于Trans Buffer, Trans Buffer 2D和Light Uniform Buffer
		vk::DescriptorPool m_vkDescriptorPool;
		// 用于材质属性的Descriptor pool
		vk::DescriptorPool m_vkMtlPropDescriptorPool;
		
		// 用于BuiltIn资源的DescriptorPool
		vk::DescriptorPool m_vkBuiltInDescriptorPool;

		// ---------------- Camera Trans Buffer ----------------
		// 用于MVPTrans的Buffer Pool
		ConstBufferPool m_sVPTransBufferPool;
		// trans buffer desc layout
		vk::DescriptorSetLayout m_vkTransBufferDescriptorSetLayout;
		// trans buffer Desc set
		std::array<DescriptorSetWrapper, RENDERER_DEFAULT_FLIGHT_FRAME_NUM> m_arrTransBufferDescriptorSet;

		// ------------------ Light Uniform Buffer --------------------
		std::vector<std::shared_ptr<LightManager>> m_vecLightManagers;
		vk::DescriptorSetLayout m_vkLightBufferLayout;

		// ---------------------- Vert Built-in -------------------
		vk::DescriptorSetLayout m_vkVertBuiltInLayout;
		// ----------------------- Frag Built-in ----------------
		// 0 - GGX LTC Buffer
		vk::DescriptorSetLayout m_vkFragBuiltInLayout;
		std::array<DescriptorSetWrapper, RENDERER_DEFAULT_FLIGHT_FRAME_NUM> m_arrFragBuiltInDescriptorSet;

		ImageID m_nGGXLTCBuffer = INVALID_IMAGE_ID;


		ShaderResourceManager();

	public:
		~ShaderResourceManager();

		// 五法则 禁止拷贝和移动
		ShaderResourceManager& operator = (const ShaderResourceManager&) = delete;
		ShaderResourceManager& operator = (ShaderResourceManager&&) = delete;

		ShaderResourceManager(const ShaderResourceManager&) = delete;
		ShaderResourceManager(ShaderResourceManager&&) = delete;

	private:
		ConstBufferHandle GenConstBufferHandle();

		void InitBuiltInResource();

		// -------------- static ------------------
	private:
		static ShaderResourceManager* s_pInstance;
	public:
		static void Init();
		static void Release();
		static ShaderResourceManager& GetInstance();

		template<typename TMaterial>
		static void RegisterMaterial() {
			auto& mgr = GetInstance();
			mgr.m_mapBuffers.insert({ TMaterial::GetMaterialType(), ConstBufferPool(TMaterial::GetPropBufferSize()) });
		}

		static BufferBinding GetConstBufferBinding(ConstBufferHandle nHandle);

		// 传入的是材质属性所用的Decriptor的统计
		static void CreateDescriptorPool(const std::map<vk::DescriptorType, uint32_t>& mapDescriptorCount);

		static ConstBufferHandle CreateTransBufferHandle();
		static void ReleaseTransBufferHandle(ConstBufferHandle nHandle);
		static void UpdateTransBuffer(ConstBufferHandle nHandle, const void* pData);
		static void UpdateDeviceTransBuffer();
		static ConstBufferHandle CreateLightBufferHandle();
		static void ReleaseLightBufferHandle(ConstBufferHandle nHandle);

		static ConstBufferHandle CreateCommonConstBuffer(size_t nSize, const void* pData = nullptr);
		static void ReleaseCommonConstBuffer(ConstBufferHandle nHandle);
		static void UpdateCommonConstBuffer(ConstBufferHandle nHandle, const void* pData);

		// 获取Trnas Buffer Layout
		static vk::DescriptorSetLayout GetTransBufferDescriptorSetLayout();
		// 获取Trans Buffer描述符
		static DescriptorSetWrapper& GetTransBufferDescriptorSet(FlightFrameIndex nFlightIndex);
		// 获取Light Buffer Layout
		static vk::DescriptorSetLayout GetLightBufferDescriptorSetLayout();


		template<typename TMaterial>
		static ConstBufferHandle CreateMtlPropBufferHandle()
		{
			ConstBufferHandle nHandle = INVALID_CONST_BUFFER_HANDLE;
			BufferBinding binding;

			auto& mgr = GetInstance();
			auto iter = mgr.m_mapBuffers.find(TMaterial::GetMaterialType());
			if (iter != mgr.m_mapBuffers.end())
			{
				nHandle = mgr.GenConstBufferHandle();
				binding = iter->second.AllocateBuffer();
				mgr.m_mapHandle[nHandle] = binding;
			}

			return nHandle;
		}

		template<typename TMaterial>
		static void ReleaseMtlPropBufferHandle(ConstBufferHandle nHandle) {
			auto& mgr = GetInstance();

			if (mgr.m_mapHandle.find(nHandle) != mgr.m_mapHandle.end())
			{

				auto iter = mgr.m_mapBuffers.find(TMaterial::GetMaterialType());
				if (iter != mgr.m_mapBuffers.end())
				{
					BufferBinding binding = mgr.m_mapHandle[nHandle];
					iter->second.ReleaseBuffer(binding);
				}
				else
				{
					LOG_WARNING("Unregistered Material");
				}

				mgr.m_mapHandle.erase(nHandle);
			}
		}

		template<typename TMaterial>
		static void UpdateMtlPropBuffer(ConstBufferHandle nHandle, const void* pData, size_t nOffset, size_t nSize)
		{
			auto& mgr = GetInstance();
			auto iter = mgr.m_mapHandle.find(nHandle);
			if (iter != mgr.m_mapHandle.end())
			{
				BufferBinding binding = iter->second;
				auto iterPool = mgr.m_mapBuffers.find(TMaterial::GetMaterialType());
				if (iterPool != mgr.m_mapBuffers.end())
				{
					iterPool->second.UpdateConstBuffer(binding, pData, nOffset, nSize);
				}
			}
		}

		static void UpdateDeviceMtlPropBuffer();

		// Note.由该DescriptorPool创建的DescriptorSetWrapper数量有限
		// 它的大小是静态的
		static vk::DescriptorPool GetDescriptorPool();
		static vk::DescriptorPool GetMtlPropDescriptorPool();

		static std::shared_ptr<LightManager> CreateLightManager();
		
		static vk::DescriptorSetLayout GetFragBuiltInLayout();
		static vk::DescriptorSetLayout GetVertBuiltInLayout();
		static DescriptorSetWrapper& GetFragBuiltInDescriptorSet(FlightFrameIndex nFlightIndex);
	};

} // namespace LT