// 材质Shader资源管理器
#include "vkRendererCommon.h"
#include "EngineCommon.h"
#include "BufferManager.h"
#include "ImageManager.h"
#include "SamplerManager.h"
#include "ShaderResourceManager.hpp"

namespace LT {
	ShaderResourceManager* ShaderResourceManager::s_pInstance = nullptr;

	ShaderResourceManager::ShaderResourceManager() {
		std::ifstream inFile("./TestAsset/phong_ltc_128x128.dat");
		RENDERER_ASSERT(inFile.is_open(), "Failed to open phong_ltc_128x128.dat");
		std::unique_ptr<uint8_t[]> pBuffer(new uint8_t[LTC_BUFFER_HEIGHT * LTC_BUFFER_WIDTH * 4 * sizeof(uint16_t)]);

		inFile.read(reinterpret_cast<char*>(pBuffer.get()), LTC_BUFFER_HEIGHT * LTC_BUFFER_WIDTH * 4 * sizeof(uint16_t));

		auto* pImage = ImageManager::CreateImage2DShaderResource(vk::Format::eR16G16B16A16Sfloat, LTC_BUFFER_WIDTH, LTC_BUFFER_HEIGHT);
		pImage->AssignMemory(pBuffer.get(), LTC_BUFFER_HEIGHT * LTC_BUFFER_WIDTH * 4 * sizeof(uint16_t));
		m_nPhongLTCBuffer = pImage->GetImageID();
	}

	ShaderResourceManager::~ShaderResourceManager()
	{
		ImageManager::DeleteImage(m_nPhongLTCBuffer);
	}

	void ShaderResourceManager::Init() {
		if (!s_pInstance)
		{
			s_pInstance = new ShaderResourceManager();
		}

		auto&mgr = GetInstance();

		mgr.InitFrameResDescriptorSetPool();
		mgr.InitRendererResDescriptorSetPool();

		std::array<vk::WriteDescriptorSet, 1> writes;
		vk::DescriptorImageInfo imageInfo = {};
		imageInfo
			.setImageView(ImageManager::GetNativeDeviceImageView(mgr.m_nPhongLTCBuffer))
			.setSampler(SamplerManager::GetDefaultImageSampler()->GetNativeSampler())
			.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal)
			;
		writes[0]
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			.setDstBinding(PHONG_LTC_MAT_BUFFER_BINDING_INDEX)
			.setImageInfo(imageInfo)
			.setDstArrayElement(0)
			;

		for (int i = 0; i < RENDERER_DEFAULT_FLIGHT_FRAME_NUM; ++i)
		{
			GetCommon3DRendererResSet(i).UpdateAllDescriptorSets(writes);
		}
	}

	void ShaderResourceManager::Release() {
		if (s_pInstance)
		{
			delete s_pInstance;
		}
		s_pInstance = nullptr;
	}

	//void ShaderResourceManager::CreateDescriptorPool(const std::map<vk::DescriptorType, uint32_t>& mapDescriptorCount) {
	//	
	//	// 材质属性描述符
	//	{
	//		// 每个材质 每个FlightFrame有ShaderResSpace::ShaderResSpaceCount个DscriptorSetWrapper 
	//		// 每个Wrapper有 RENDERER_DESCRIPTOR_SET_COUNT个DescriptorSet
	//	
	//		std::vector<vk::DescriptorPoolSize> vecDPS;
	//		for (const auto& [eType, nCount] : mapDescriptorCount)
	//		{
	//			// nCount 每个材质的Descriptor数量
	//			vk::DescriptorPoolSize dps;
	//			dps
	//				.setType(eType)
	//				.setDescriptorCount(RENDERER_DEFAULT_FLIGHT_FRAME_NUM * nCount * RENDERER_DESCRIPTOR_SET_COUNT)
	//				;
	//			vecDPS.push_back(dps);
	//		}
	//		
	//		vk::DescriptorPoolCreateInfo dpci;
	//		dpci
	//			.setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
	//			.setMaxSets(RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT * static_cast<int>(MaterialType::MaterialTypeCount))
	//			.setPoolSizeCount(vecDPS.size())
	//			.setPPoolSizes(vecDPS.data())
	//			;

	//		GetInstance().m_vkDescriptorPool = vkContext::GetVkDevice().createDescriptorPool(dpci);
	//	}

	//	// Frame Resource 
	//	{
	//		uint32_t nUniformCount = 0;
	//		uint32_t nMaxSetCount = 2 * RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
	//		// 3D View Trans Buffer
	//		nUniformCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
	//		// 2D View Trans Buffer
	//		nUniformCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
	//		// Light Buffer
	//		nUniformCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;

	//		std::array<vk::DescriptorPoolSize, 1> arrDescriptorPoolSize;
	//		arrDescriptorPoolSize[0]
	//			.setType(vk::DescriptorType::eUniformBuffer)
	//			.setDescriptorCount(nUniformCount)
	//			;

	//		vk::DescriptorPoolCreateInfo dpci = {};
	//		dpci
	//			.setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
	//			.setPoolSizes(arrDescriptorPoolSize)
	//			.setMaxSets(nMaxSetCount)
	//			;
	//		GetInstance().m_vkDescriptorPoolForFrameRes = vkContext::GetVkDevice().createDescriptorPool(dpci);
	//	}
	//	// Renderer Resource
	//	{
	//		uint32_t nImageCount = 0;
	//		uint32_t nMaxSetCount = 2 * RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;

	//		// ASCII IMAGE
	//		nImageCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
	//		// Phong LTC Matirx Buffer
	//		nImageCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;

	//		std::array<vk::DescriptorPoolSize, 1> arrDescriptorPoolSize;
	//		arrDescriptorPoolSize[0]
	//			.setType(vk::DescriptorType::eCombinedImageSampler)
	//			.setDescriptorCount(nImageCount)
	//			;

	//		vk::DescriptorPoolCreateInfo dpci = {};
	//		dpci
	//			.setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
	//			.setPoolSizes(arrDescriptorPoolSize)
	//			.setMaxSets(nMaxSetCount)
	//			;
	//		GetInstance().m_vkDescriptorPoolForRendererRes = vkContext::GetVkDevice().createDescriptorPool(dpci);
	//	}

	//	// 其他描述符
	//	//{
	//	//	uint32_t nMaxSize = 0;

	//	//	uint32_t nDescriptorCount = 0;
	//	//	// Trans Buffer 
	//	//	nDescriptorCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
	//	//	// Light Buffer
	//	//	nDescriptorCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
	//	//	// Trans Buffer 2D
	//	//	nDescriptorCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
	//	//	
	//	//	std::array<vk::DescriptorPoolSize, 2> arrDescriptorPoolSize;


	//	//	arrDescriptorPoolSize[0]
	//	//		.setType(vk::DescriptorType::eUniformBuffer)
	//	//		.setDescriptorCount(nDescriptorCount)
	//	//		;
	//	//	nMaxSize += nDescriptorCount;

	//	//	nDescriptorCount = 0;
	//	//	// Log Pass ASCII Text texture
	//	//	nDescriptorCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
	//	//	

	//	//	arrDescriptorPoolSize[1]
	//	//		.setType(vk::DescriptorType::eCombinedImageSampler)
	//	//		.setDescriptorCount(nDescriptorCount)
	//	//		;
	//	//	nMaxSize += nDescriptorCount;

	//	//	vk::DescriptorPoolCreateInfo dpci;
	//	//	dpci
	//	//		.setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
	//	//		.setMaxSets(nMaxSize)
	//	//		.setPoolSizes(arrDescriptorPoolSize)
	//	//		;
	//	//	GetInstance().m_vkDescriptorPool = vkContext::GetVkDevice().createDescriptorPool(dpci);
	//	//}
	//}


	vk::DescriptorSetLayout ShaderResourceManager::GetCommon3DFrameResSetLayout()
	{
		// 0 - 3d view trans buffer
		// 1 - Light Buffer
		ShaderResourceManager& mgr = GetInstance();

		if (!mgr.m_vkCommon3DFrameResLayout)
		{
			vk::Device& device = vkContext::GetVkDevice();

			std::array<vk::DescriptorSetLayoutBinding, 2> bindings;
			bindings[0]
				.setBinding(VIEW_TRANS_BUFFER_BINDING_INDEX)
				.setDescriptorCount(1)
				.setDescriptorType(vk::DescriptorType::eUniformBuffer)
				.setStageFlags(vk::ShaderStageFlagBits::eVertex)
				;

			bindings[1]
				.setBinding(LIGHT_BUFFER_BINDING_INDEX)
				.setDescriptorCount(1)
				.setDescriptorType(vk::DescriptorType::eUniformBuffer)
				.setStageFlags(vk::ShaderStageFlagBits::eFragment)
				;

			vk::DescriptorSetLayoutCreateInfo dslci = {};
			dslci
				.setBindings(bindings)
				;

			mgr.m_vkCommon3DFrameResLayout = device.createDescriptorSetLayout(dslci);

		}

		return mgr.m_vkCommon3DFrameResLayout;
	}

	vk::DescriptorSetLayout ShaderResourceManager::GetCommon3DRendererResSetLayout()
	{
		// 0 - phong LTC matrix buffer
		ShaderResourceManager& mgr = GetInstance();

		if (!mgr.m_vkCommon3DRendererResLayout)
		{
			vk::Device& device = vkContext::GetVkDevice();

			std::array<vk::DescriptorSetLayoutBinding, 1> bindings;
			bindings[0]
				.setBinding(PHONG_LTC_MAT_BUFFER_BINDING_INDEX)
				.setDescriptorCount(1)
				.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
				.setStageFlags(vk::ShaderStageFlagBits::eFragment)
				;

			vk::DescriptorSetLayoutCreateInfo dslci = {};
			dslci
				.setBindings(bindings)
				;

			mgr.m_vkCommon3DRendererResLayout = device.createDescriptorSetLayout(dslci);

		}

		return mgr.m_vkCommon3DRendererResLayout;
	}

	vk::DescriptorSetLayout ShaderResourceManager::GetCommon2DFrameResSetLayout()
	{
		// 0 - view trans buffer 2D

		ShaderResourceManager& mgr = GetInstance();

		if (!mgr.m_vkCommon2DFrameResLayout)
		{
			vk::Device& device = vkContext::GetVkDevice();

			std::array<vk::DescriptorSetLayoutBinding, 1> bindings;
			bindings[0]
				.setBinding(VIEW_TRANS_BUFFER_BINDING_INDEX)
				.setDescriptorCount(1)
				.setDescriptorType(vk::DescriptorType::eUniformBuffer)
				.setStageFlags(vk::ShaderStageFlagBits::eVertex)
				;

			vk::DescriptorSetLayoutCreateInfo dslci = {};
			dslci
				.setBindings(bindings)
				;

			mgr.m_vkCommon2DFrameResLayout = device.createDescriptorSetLayout(dslci);

		}

		return mgr.m_vkCommon2DFrameResLayout;
	}

	vk::DescriptorSetLayout ShaderResourceManager::GetCommon2DRendererResSetLayout()
	{
		// 0 - ascii image

		ShaderResourceManager& mgr = GetInstance();

		if (!mgr.m_vkCommon2DRendererResLayout)
		{
			vk::Device& device = vkContext::GetVkDevice();

			std::array<vk::DescriptorSetLayoutBinding, 1> bindings;
			bindings[0]
				.setBinding(ASCII_TEX_BINDING_INDEX)
				.setDescriptorCount(1)
				.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
				.setStageFlags(vk::ShaderStageFlagBits::eFragment)
				;

			vk::DescriptorSetLayoutCreateInfo dslci = {};
			dslci
				.setBindings(bindings)
				;

			mgr.m_vkCommon2DRendererResLayout = device.createDescriptorSetLayout(dslci);

		}

		return mgr.m_vkCommon2DRendererResLayout;
	}

	DescriptorSetWrapper& ShaderResourceManager::GetCommon3DFrameResSet(FlightFrameIndex nFlightIndex)
	{
		ShaderResourceManager& mgr = GetInstance();
		if (!mgr.m_arrCommon3DFrameResDescriptorSet[0])
		{
			for (int i = 0; i < RENDERER_DEFAULT_FLIGHT_FRAME_NUM; ++i)
			{
				mgr.m_arrCommon3DFrameResDescriptorSet[i].Init(mgr.m_vkDescriptorPoolForFrameRes, GetCommon3DFrameResSetLayout());
			}
		}
		return mgr.m_arrCommon3DFrameResDescriptorSet[nFlightIndex];
	}

	DescriptorSetWrapper& ShaderResourceManager::GetCommon3DRendererResSet(FlightFrameIndex nFlightIndex)
	{
		ShaderResourceManager& mgr = GetInstance();
		if (!mgr.m_arrCommon3DRendererResDescriptorSet[0])
		{
			for (int i = 0; i < RENDERER_DEFAULT_FLIGHT_FRAME_NUM; ++i)
			{
				mgr.m_arrCommon3DRendererResDescriptorSet[i].Init(mgr.m_vkDescriptorPoolForRendererRes, GetCommon3DRendererResSetLayout());
			}
		}
		return mgr.m_arrCommon3DRendererResDescriptorSet[nFlightIndex];
	}

	DescriptorSetWrapper& ShaderResourceManager::GetCommon2DFrameResSet(FlightFrameIndex nFlightIndex)
	{
		ShaderResourceManager& mgr = GetInstance();
		if (!mgr.m_arrCommon2DFrameResDescriptorSet[0])
		{
			for (int i = 0; i < RENDERER_DEFAULT_FLIGHT_FRAME_NUM; ++i)
			{
				mgr.m_arrCommon2DFrameResDescriptorSet[i].Init(mgr.m_vkDescriptorPoolForFrameRes, GetCommon2DFrameResSetLayout());
			}
		}
		return mgr.m_arrCommon2DFrameResDescriptorSet[nFlightIndex];
	}

	DescriptorSetWrapper& ShaderResourceManager::GetCommon2DRendererResSet(FlightFrameIndex nFlightIndex)
	{
		ShaderResourceManager& mgr = GetInstance();
		if (!mgr.m_arrCommon2DRendererResDescriptorSet[0])
		{
			for (int i = 0; i < RENDERER_DEFAULT_FLIGHT_FRAME_NUM; ++i)
			{
				mgr.m_arrCommon2DRendererResDescriptorSet[i].Init(mgr.m_vkDescriptorPoolForRendererRes, GetCommon2DRendererResSetLayout());
			}
		}
		return mgr.m_arrCommon2DRendererResDescriptorSet[nFlightIndex];
	}

	vk::DescriptorPool ShaderResourceManager::GetDescriptorPoolForMtlProp()
	{
		ShaderResourceManager& mgr = GetInstance();
		return mgr.m_vkDescriptorPool;
	}

	ShaderResourceManager& ShaderResourceManager::GetInstance() {
		RENDERER_ASSERT(s_pInstance, "ShaderResourceManager Did not init.");
		return *s_pInstance;
	}

	void ShaderResourceManager::InitMtlPropDescriptorSetPool(const std::map<vk::DescriptorType, uint32_t>& mapDescriptorCount)
	{
		// 材质属性描述符

		// 每个材质 每个FlightFrame有ShaderResSpace::ShaderResSpaceCount个DscriptorSetWrapper 
		// 每个Wrapper有 RENDERER_DESCRIPTOR_SET_COUNT个DescriptorSet

		if (m_vkDescriptorPool)
		{
			LOG_WARNING("ShaderResourceManager::InitMtlPropDescriptorSetPool: m_vkDescriptorPool already created. Please check.");
			return;
		}

		std::vector<vk::DescriptorPoolSize> vecDPS;
		for (const auto& [eType, nCount] : mapDescriptorCount)
		{
			// nCount 每个材质的Descriptor数量
			vk::DescriptorPoolSize dps;
			dps
				.setType(eType)
				.setDescriptorCount(RENDERER_DEFAULT_FLIGHT_FRAME_NUM * nCount * RENDERER_DESCRIPTOR_SET_COUNT)
				;
			vecDPS.push_back(dps);
		}

		vk::DescriptorPoolCreateInfo dpci;
		dpci
			.setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
			.setMaxSets(RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT * static_cast<int>(MaterialType::MaterialTypeCount))
			.setPoolSizeCount(vecDPS.size())
			.setPPoolSizes(vecDPS.data())
			;

		m_vkDescriptorPool = vkContext::GetVkDevice().createDescriptorPool(dpci);

	}
	void ShaderResourceManager::InitFrameResDescriptorSetPool()
	{
		if (m_vkDescriptorPoolForFrameRes)
		{
			LOG_WARNING("ShaderResourceManager::InitFrameResDescriptorSetPool: m_vkDescriptorPoolForFrameRes already created. Please check.");
			return;
		}

		// Frame Resource 
		
		uint32_t nUniformCount = 0;
		uint32_t nMaxSetCount = 2 * RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
		// 3D View Trans Buffer
		nUniformCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
		// 2D View Trans Buffer
		nUniformCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
		// Light Buffer
		nUniformCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;

		std::array<vk::DescriptorPoolSize, 1> arrDescriptorPoolSize;
		arrDescriptorPoolSize[0]
			.setType(vk::DescriptorType::eUniformBuffer)
			.setDescriptorCount(nUniformCount)
			;

		vk::DescriptorPoolCreateInfo dpci = {};
		dpci
			.setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
			.setPoolSizes(arrDescriptorPoolSize)
			.setMaxSets(nMaxSetCount)
			;
		m_vkDescriptorPoolForFrameRes = vkContext::GetVkDevice().createDescriptorPool(dpci);
		
	}

	void ShaderResourceManager::InitRendererResDescriptorSetPool()
	{
		if(m_vkDescriptorPoolForRendererRes)
		{
			LOG_WARNING("ShaderResourceManager::InitRendererResDescriptorSetPool: m_vkDescriptorPoolForRendererRes already created. Please check.");
			return;
		}

		// Renderer Resource
		uint32_t nImageCount = 0;
		uint32_t nMaxSetCount = 2 * RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;

		// ASCII IMAGE
		nImageCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
		// Phong LTC Matirx Buffer
		nImageCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;

		std::array<vk::DescriptorPoolSize, 1> arrDescriptorPoolSize;
		arrDescriptorPoolSize[0]
			.setType(vk::DescriptorType::eCombinedImageSampler)
			.setDescriptorCount(nImageCount)
			;

		vk::DescriptorPoolCreateInfo dpci = {};
		dpci
			.setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
			.setPoolSizes(arrDescriptorPoolSize)
			.setMaxSets(nMaxSetCount)
			;
		m_vkDescriptorPoolForRendererRes = vkContext::GetVkDevice().createDescriptorPool(dpci);
	}

} // namespace LT


