// 材质Shader资源管理器
#pragma once
#include "TypeDef.hpp"
#include "BufferManager.h"

#include "ShaderModuleInfo.hpp"

#include "RenderPass.hpp"
#include "DescriptorSetWrapper.hpp"
#include "LightManager.hpp"

namespace LT {
	//class ConstBuffer;
	//constexpr uint32_t BLOCK_COUNT_PER_BUFFER_HEAP = 128;
	//constexpr uint32_t CONST_BUFFER_OFFSET_ALIGNMENT = 64;


	constexpr uint32_t MTL_RES_SET_INDEX = 0u;

	constexpr uint32_t MTL_PROP_BUFFER_BINDIND_INDEX = 0u;
	constexpr uint32_t MTL_TEX_BINDING_INDEX_BEDIN = 1u;

	constexpr uint32_t FRAME_RES_SET_INDEX = 1u;

	constexpr uint32_t VIEW_TRANS_BUFFER_BINDING_INDEX = 0u;
	constexpr uint32_t LIGHT_BUFFER_BINDING_INDEX = 1u;

	constexpr uint32_t RENDERER_RES_SET_INDEX = 2u;
	constexpr uint32_t ASCII_TEX_BINDING_INDEX = 0u;
	constexpr uint32_t PHONG_LTC_MAT_BUFFER_BINDING_INDEX = 0u;


	constexpr uint32_t LTC_BUFFER_WIDTH = 128u;
	constexpr uint32_t LTC_BUFFER_HEIGHT = 128u;

	// 材质Shader资源管理器 单例
	// 管理材质的Shader资源（const buffer等）
	class ShaderResourceManager {
	private:
		ImageID m_nPhongLTCBuffer = INVALID_IMAGE_ID;

		// ----------------------------------------------------------------

		// 用于Resource Per Material
		vk::DescriptorPool m_vkDescriptorPool;

		// 用于 Frame Resource
		// Trans Buffer, Trans Buffer 2D，Light Uniform Buffer
		vk::DescriptorPool m_vkDescriptorPoolForFrameRes;
		// 用于 Renderer Resource
		// Phong LTC Matrix Buffer, ASCII Texture
		vk::DescriptorPool m_vkDescriptorPoolForRendererRes;

		vk::DescriptorSetLayout m_vkCommon3DFrameResLayout = VK_NULL_HANDLE;
		std::array<DescriptorSetWrapper, RENDERER_DEFAULT_FLIGHT_FRAME_NUM> m_arrCommon3DFrameResDescriptorSet;

		vk::DescriptorSetLayout m_vkCommon3DRendererResLayout = VK_NULL_HANDLE;
		std::array<DescriptorSetWrapper, RENDERER_DEFAULT_FLIGHT_FRAME_NUM> m_arrCommon3DRendererResDescriptorSet;

		vk::DescriptorSetLayout m_vkCommon2DFrameResLayout = VK_NULL_HANDLE;
		std::array<DescriptorSetWrapper, RENDERER_DEFAULT_FLIGHT_FRAME_NUM> m_arrCommon2DFrameResDescriptorSet;

		vk::DescriptorSetLayout m_vkCommon2DRendererResLayout = VK_NULL_HANDLE;
		std::array<DescriptorSetWrapper, RENDERER_DEFAULT_FLIGHT_FRAME_NUM> m_arrCommon2DRendererResDescriptorSet;

		ShaderResourceManager();

	public:
		~ShaderResourceManager();

		// 五法则 禁止拷贝和移动
		ShaderResourceManager& operator = (const ShaderResourceManager&) = delete;
		ShaderResourceManager& operator = (ShaderResourceManager&&) = delete;

		ShaderResourceManager(const ShaderResourceManager&) = delete;
		ShaderResourceManager(ShaderResourceManager&&) = delete;


		void InitMtlPropDescriptorSetPool(const std::map<vk::DescriptorType, uint32_t>& mapDescriptorCount);
		void InitFrameResDescriptorSetPool();
		void InitRendererResDescriptorSetPool();

		// -------------- static ------------------
	private:
		static ShaderResourceManager* s_pInstance;
	public:
		static void Init();
		static void Release();
		static ShaderResourceManager& GetInstance();

		// 传入的是材质属性所用的Decriptor的统计
		//static void CreateDescriptorPool(const std::map<vk::DescriptorType, uint32_t>& mapDescriptorCount);

		// Getter - Descriptor Set Layout
		static vk::DescriptorSetLayout GetCommon3DFrameResSetLayout();
		static vk::DescriptorSetLayout GetCommon3DRendererResSetLayout();

		static vk::DescriptorSetLayout GetCommon2DFrameResSetLayout();
		static vk::DescriptorSetLayout GetCommon2DRendererResSetLayout();

		// Getter - DescriptorSet
		static DescriptorSetWrapper& GetCommon3DFrameResSet(FlightFrameIndex nFlightIndex);
		static DescriptorSetWrapper& GetCommon3DRendererResSet(FlightFrameIndex nFlightIndex);

		static DescriptorSetWrapper& GetCommon2DFrameResSet(FlightFrameIndex nFlightIndex);
		static DescriptorSetWrapper& GetCommon2DRendererResSet(FlightFrameIndex nFlightIndex);

		static vk::DescriptorPool GetDescriptorPoolForMtlProp();

	};

} // namespace LT