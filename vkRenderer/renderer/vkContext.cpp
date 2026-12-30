#include "vkRendererCommon.h"
#include "vkContext.h"
#include "SwapChain.h"

#include "SlangCompiler.hpp"
#include "Engine.h"

#include "DeviceMemoryManager.h"

#include "vkRendererUtil.hpp"

namespace LT {
	vkContext* vkContext::s_pVkContext = nullptr;

	vkContext::vkContext(const std::vector<const char* >& extensions) {
		m_bIsAnisotropySampleSupported = false;
	}

	vkContext::~vkContext() {

		// 销毁Command Pool
		m_vkDevice.destroyCommandPool(m_vkCommandPool);

		m_vkDevice.destroy();

		m_vkInstance.destroy();

		SlangCompiler::Release();
	}

	vkContext& vkContext::GetInstance() {
		RENDERER_ASSERT(s_pVkContext, "vkContext Did not init.");
		return *s_pVkContext;
	}

	void vkContext::Release() {
		if (s_pVkContext)
			delete s_pVkContext;
		s_pVkContext = nullptr;
	}


	void vkContext::CreateVkInstance(const std::vector<const char* >& extensions) {

		LOG_INFO("Create Vk Instance.\n");

		std::vector<const char* > vecExts(extensions);
#if (LT_VK_DEBUG_EXT)
			vecExts.push_back(vk::EXTDebugUtilsExtensionName);
#endif

		try {
			m_vkInstance = util::CreateVulkanInstance(vecExts.data(), vecExts.size());
		}
		catch (const std::exception& e) {
			LOG_ERROR("vkInstance Create Failed.\n");
		}


		for (const char* extension : vecExts)
		{
			LOG_INFO("Enabled extensions: %s\n", extension);
		}

		LOG_INFO("Create Vk Instance End.\n");
	}

	void vkContext::PickPhyDevice() {
		// 获取所有的图形设备
		auto phyDevices = m_vkInstance.enumeratePhysicalDevices();
		for (int i = 0; i < phyDevices.size(); i++)
		{
			LOG_INFO("PhysicalDevice[%d]:%s\n", i, static_cast<const char*>(phyDevices[i].getProperties().deviceName.data()));
		}


		m_phyDevice = phyDevices[0];
		// 第一个图形设备
		// m_phyDevice.getFeatures(); // 支持的特性
		LOG_INFO("Pick Physical Device: %s\n", static_cast<const char*>(m_phyDevice.getProperties().deviceName.data()));

		// 检查特性
		vkContext::CheckPhysicalDeivceFeatures();
	}

	void vkContext::CreateVkDevice(vk::SurfaceKHR surface) {
		// 创建命令队列和设备

		// 获取队列族 找到支持图形的队列族？
		auto vecQueueFamilys = m_phyDevice.getQueueFamilyProperties();
		for (int i = 0; i < vecQueueFamilys.size(); i++)
		{
			const auto& queueFamilyProperty = vecQueueFamilys[i];
			if (queueFamilyProperty.queueFlags & vk::QueueFlagBits::eGraphics) {
				m_nQueueFamilyIndex = i;
				break;
			}
		}

		// 查询支持surface的队列族
		if (surface)
		{
			for (int i = 0; i < vecQueueFamilys.size(); i++)
			{
				const auto& queueFamilyProperty = vecQueueFamilys[i];
				if (m_phyDevice.getSurfaceSupportKHR(i, surface)) {
					m_nQueueIndexForSurface = i;
					break;
				}
			}
		}

		// 默认的 图形的命令队列
		vk::DeviceQueueCreateInfo queueCreateInfo;
		float priority = 1.0f;
		queueCreateInfo
			.setPQueuePriorities(&priority)
			.setQueueCount(1)
			.setQueueFamilyIndex(m_nQueueFamilyIndex.value());



		// 创建设备
		vk::DeviceCreateInfo deviceCreateInfo;
		if (IsGraphicsSurfaceSameQueue() || !m_nQueueIndexForSurface.has_value())
		{
			// if 存在一个同时支持Surface和Graphics的命令队列 or 不需要创建Surface
			// then 只需要创建一个命令队列
			deviceCreateInfo
				.setQueueCreateInfos(queueCreateInfo)
				.setQueueCreateInfoCount(1);
		}
		else
		{
			// 如果支持Graphics和支持Surface的指令队列不是同一个命令队列
			// 则创建两个命令队列
			vk::DeviceQueueCreateInfo queueCreateInfoForSurface;
			queueCreateInfoForSurface
				.setPQueuePriorities(&priority)
				.setQueueCount(1)
				.setQueueFamilyIndex(m_nQueueIndexForSurface.value());

			std::array queueCreateInfos = { queueCreateInfo, queueCreateInfoForSurface };

			deviceCreateInfo
				.setQueueCreateInfos(queueCreateInfos)
				.setQueueCreateInfoCount(2);
		}

		// 设备扩展
		// 支持交换链
		std::vector<const char*> extensions;
		// 如果不创建交换链 就不添加交换链扩展
		if (m_nQueueIndexForSurface.has_value())
		{
			extensions.push_back(vk::KHRSwapchainExtensionName);
		}
		extensions.push_back(vk::KHRShaderDrawParametersExtensionName);
		extensions.push_back(vk::KHRDynamicRenderingExtensionName);
		// VMA支持扩展
		if (DeviceMemoryManager::VK_KHR_get_memory_requirements2_enabled)
			extensions.push_back(VK_KHR_GET_MEMORY_REQUIREMENTS_2_EXTENSION_NAME);
		if (DeviceMemoryManager::VK_KHR_dedicated_allocation_enabled)
			extensions.push_back(VK_KHR_DEDICATED_ALLOCATION_EXTENSION_NAME);
		if (DeviceMemoryManager::VK_KHR_bind_memory2_enabled)
			extensions.push_back(VK_KHR_BIND_MEMORY_2_EXTENSION_NAME);
		if (DeviceMemoryManager::VK_EXT_memory_budget_enabled)
			extensions.push_back(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
		if (DeviceMemoryManager::VK_AMD_device_coherent_memory_enabled)
			extensions.push_back(VK_AMD_DEVICE_COHERENT_MEMORY_EXTENSION_NAME);
		if (DeviceMemoryManager::VK_KHR_buffer_device_address_enabled && DeviceMemoryManager::GetVkVersion() < VK_API_VERSION_1_2)
			extensions.push_back(VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME);
		if (DeviceMemoryManager::VK_EXT_memory_priority_enabled)
			extensions.push_back(VK_EXT_MEMORY_PRIORITY_EXTENSION_NAME);
		if (DeviceMemoryManager::VK_KHR_maintenance5_enabled && DeviceMemoryManager::GetVkVersion() < VK_API_VERSION_1_4)
			extensions.push_back(VK_KHR_MAINTENANCE_5_EXTENSION_NAME);
#ifdef WIN32
		if (DeviceMemoryManager::VK_KHR_external_memory_win32_enabled)
			extensions.push_back(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME);
#endif

		deviceCreateInfo
			.setEnabledExtensionCount(extensions.size())
			.setPEnabledExtensionNames(extensions);
		for (const char* extension : extensions)
		{
			LOG_INFO("Device extension: %s", extension);
		}


#define PnextChainPushFront(mainStruct, newStruct) \
do{\
(newStruct).pNext = (mainStruct).pNext;\
(mainStruct).pNext = &(newStruct);\
} while(false)

		// 设备特性
		vk::PhysicalDeviceFeatures2 pdf2 = {};
		pdf2.features.setSamplerAnisotropy(vk::True); // 各向异性采样
		pdf2.features.setSparseBinding(DeviceMemoryManager::g_SparseBindingEnabled ? VK_TRUE : VK_FALSE);


		vk::PhysicalDeviceVulkan11Features pdv11f = {};
		pdv11f.setShaderDrawParameters(vk::True);

		vk::PhysicalDeviceVulkan13Features pdv13f = {};
		pdv13f.setDynamicRendering(vk::True);	// 动态渲染
		pdv13f.setSynchronization2(vk::True);	// 异步信号

		vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT pdedsfe = {};
		pdedsfe.setExtendedDynamicState(vk::True);	// 动态渲染扩展

		PnextChainPushFront(pdf2, pdv11f);
		PnextChainPushFront(pdv11f, pdv13f);
		PnextChainPushFront(pdv13f, pdedsfe);

		vk::PhysicalDeviceCoherentMemoryFeaturesAMD pdcmfAMD = {};
		if (DeviceMemoryManager::VK_AMD_device_coherent_memory_enabled)
		{
			pdcmfAMD.setDeviceCoherentMemory(vk::True);
			PnextChainPushFront(pdf2, pdcmfAMD);
		}

		vk::PhysicalDeviceBufferDeviceAddressFeaturesKHR pdbdafKHR = {};
		if (DeviceMemoryManager::VK_KHR_buffer_device_address_enabled)
		{
			pdbdafKHR.setBufferDeviceAddress(vk::True);
			PnextChainPushFront(pdf2, pdbdafKHR);
		}

		vk::PhysicalDeviceMemoryPriorityFeaturesEXT pdmpfEXT = {};
		if (DeviceMemoryManager::VK_EXT_memory_priority_enabled)
		{
			pdmpfEXT.setMemoryPriority(vk::True);
			PnextChainPushFront(pdf2, pdmpfEXT);
		}

		vk::PhysicalDeviceMaintenance5FeaturesKHR pdm5fKHR = {};
		if (DeviceMemoryManager::VK_KHR_maintenance5_enabled)
		{
			pdm5fKHR.setMaintenance5(vk::True);
			PnextChainPushFront(pdf2, pdm5fKHR);
		}

		deviceCreateInfo.setPNext(&pdf2);
		m_vkDevice = m_phyDevice.createDevice(deviceCreateInfo);

		m_vkQueue = m_vkDevice.getQueue(m_nQueueFamilyIndex.value(), 0);
		if (!IsGraphicsSurfaceSameQueue() && m_nQueueIndexForSurface.has_value())
		{
			m_vkQueueForSurface = m_vkDevice.getQueue(m_nQueueIndexForSurface.value(), 0);
		}

		// 获取Debug Utils函数指针 需要在设备创建之后
		InitDebugUtil();
	}

	void vkContext::CreateCommandPool()
	{
		vk::CommandPoolCreateInfo cpci;
		cpci.setFlags(vk::CommandPoolCreateFlagBits::eResetCommandBuffer)
			.setQueueFamilyIndex(m_nQueueFamilyIndex.value());

		m_vkCommandPool = m_vkDevice.createCommandPool(cpci);
	}

	void vkContext::CreateCommandBuffer()
	{
		RENDERER_ASSERT(m_vkCommandPool, "Command Pool did not Init.");

		//vk::CommandBufferAllocateInfo cbai;
		//cbai.setCommandPool(m_vkCommandPool)
		//	.setLevel(vk::CommandBufferLevel::ePrimary)
		//	.setCommandBufferCount(RENDERER_DEFAULT_FLIGHT_FRAME_NUM);	// 数量跟flight frame一致

		//m_vecCommandBuffers = m_vkDevice.allocateCommandBuffers(cbai);

		for (int i = 0; i < m_arrGraphicCmdBuffer.size(); i++)
		{
			m_arrGraphicCmdBuffer[i].Init(m_vkDevice, GetCmdQueue(), m_vkCommandPool);
		}

	}

	void vkContext::CheckPhysicalDeivceFeatures()
	{
		auto features = m_phyDevice.getFeatures2<
			vk::PhysicalDeviceFeatures2, 
			vk::PhysicalDeviceVulkan13Features, 
			vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT,
			vk::PhysicalDeviceGraphicsPipelineLibraryFeaturesEXT
		>();

		// 各向异性采样
		m_bIsAnisotropySampleSupported = features.get<vk::PhysicalDeviceFeatures2>().features.samplerAnisotropy;

		RENDERER_ASSERT(features.get<vk::PhysicalDeviceVulkan13Features>().dynamicRendering, "The device did not support dynamic rendering.");
		RENDERER_ASSERT(features.get<vk::PhysicalDeviceVulkan13Features>().synchronization2, "");
		RENDERER_ASSERT(features.get<vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT>().extendedDynamicState, "");

		DeviceMemoryManager::CheckVMASupportedExtension(m_phyDevice);
	}

	void vkContext::InitDebugUtil()
	{
#if LT_VK_DEBUG_EXT
		auto getProc = [this](const char* name) -> PFN_vkVoidFunction {
			// VK_EXT_debug_utils 是实例扩展，优先走实例查询
			PFN_vkVoidFunction p = vkGetInstanceProcAddr(m_vkInstance, name);

			// 兼容性 fallback：某些设备级函数也可通过 device 查询
			if (!p && m_vkDevice != VK_NULL_HANDLE) {
				p = vkGetDeviceProcAddr(m_vkDevice, name);
			}
			return p;
			};

		m_sDebugUtilFuncs.fnSetObjectName = reinterpret_cast<PFN_vkSetDebugUtilsObjectNameEXT>(
			getProc("vkSetDebugUtilsObjectNameEXT"));
		m_sDebugUtilFuncs.fnSetObjectTag = reinterpret_cast<PFN_vkSetDebugUtilsObjectTagEXT>(
			getProc("vkSetDebugUtilsObjectTagEXT"));
		m_sDebugUtilFuncs.fnCmdBeginLabel = reinterpret_cast<PFN_vkCmdBeginDebugUtilsLabelEXT>(
			getProc("vkCmdBeginDebugUtilsLabelEXT"));
		m_sDebugUtilFuncs.fnCmdEndLabel = reinterpret_cast<PFN_vkCmdEndDebugUtilsLabelEXT>(
			getProc("vkCmdEndDebugUtilsLabelEXT"));
		m_sDebugUtilFuncs.fnCmdInsertLabel = reinterpret_cast<PFN_vkCmdInsertDebugUtilsLabelEXT>(
			getProc("vkCmdInsertDebugUtilsLabelEXT"));
		m_sDebugUtilFuncs.fnQueueBeginLabel = reinterpret_cast<PFN_vkQueueBeginDebugUtilsLabelEXT>(
			getProc("vkQueueBeginDebugUtilsLabelEXT"));
		m_sDebugUtilFuncs.fnQueueEndLabel = reinterpret_cast<PFN_vkQueueEndDebugUtilsLabelEXT>(
			getProc("vkQueueEndDebugUtilsLabelEXT"));
		m_sDebugUtilFuncs.fnQueueInsertLabel = reinterpret_cast<PFN_vkQueueInsertDebugUtilsLabelEXT>(
			getProc("vkQueueInsertDebugUtilsLabelEXT"));
		m_sDebugUtilFuncs.fnSubmitMessage = reinterpret_cast<PFN_vkSubmitDebugUtilsMessageEXT>(
			getProc("vkSubmitDebugUtilsMessageEXT"));
		m_sDebugUtilFuncs.fnCreateMessenger = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
			getProc("vkCreateDebugUtilsMessengerEXT"));
		m_sDebugUtilFuncs.fnDestroyMessenger = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
			getProc("vkDestroyDebugUtilsMessengerEXT"));

		m_bDebugUitlEnable = 
			m_sDebugUtilFuncs.fnSetObjectName != nullptr &&
			m_sDebugUtilFuncs.fnCmdBeginLabel != nullptr &&
			m_sDebugUtilFuncs.fnCmdEndLabel != nullptr &&
			m_sDebugUtilFuncs.fnCmdInsertLabel != nullptr
			;

		if (!m_bDebugUitlEnable)
		{
			LOG_WARNING("Debug Util is not supported");
		}

#endif
	}

	void vkContext::SetDebugUtilsObjectName(const VkDebugUtilsObjectNameInfoEXT& vkNameInfo)
	{
#if LT_VK_DEBUG_EXT
		if (m_bDebugUitlEnable && m_sDebugUtilFuncs.fnSetObjectName)
		{
			m_sDebugUtilFuncs.fnSetObjectName(m_vkDevice, &vkNameInfo);
		}
#endif
	}

	void vkContext::CmdBeginDebugUtilsLabel(vk::CommandBuffer vkCommandBuffer, const VkDebugUtilsLabelEXT& vkLabelInfo)
	{
#if LT_VK_DEBUG_EXT
		if (m_bDebugUitlEnable && m_sDebugUtilFuncs.fnCmdBeginLabel)
		{
			m_sDebugUtilFuncs.fnCmdBeginLabel(vkCommandBuffer, &vkLabelInfo);
		}
#endif
	}

	void vkContext::CmdEndDebugUtilsLabel(vk::CommandBuffer vkCommandBuffer)
	{
#if LT_VK_DEBUG_EXT
		if (m_bDebugUitlEnable && m_sDebugUtilFuncs.fnCmdEndLabel)
		{
			m_sDebugUtilFuncs.fnCmdEndLabel(vkCommandBuffer);
		}
#endif
	}

	void vkContext::CmdInsertDebugUtilsLabel(vk::CommandBuffer vkCommandBuffer, const VkDebugUtilsLabelEXT& vkLabelInfo)
	{
#if LT_VK_DEBUG_EXT
		if (m_bDebugUitlEnable && m_sDebugUtilFuncs.fnCmdInsertLabel)
		{
			m_sDebugUtilFuncs.fnCmdInsertLabel(vkCommandBuffer, &vkLabelInfo);
		}
#endif
	}

	void vkContext::QueueBeginDebugUtilsLabel(vk::Queue vkQueue, const VkDebugUtilsLabelEXT& vkLabelInfo)
	{
#if LT_VK_DEBUG_EXT
		if (m_bDebugUitlEnable && m_sDebugUtilFuncs.fnQueueBeginLabel && vkQueue)
		{
			m_sDebugUtilFuncs.fnQueueBeginLabel(vkQueue, &vkLabelInfo);
		}
#endif
	}

	void vkContext::QueueEndDebugUtilsLabel(vk::Queue vkQueue)
	{
#if LT_VK_DEBUG_EXT
		if (m_bDebugUitlEnable && m_sDebugUtilFuncs.fnQueueEndLabel && vkQueue)
		{
			m_sDebugUtilFuncs.fnQueueEndLabel(vkQueue);
		}
#endif
	}

	void vkContext::QueueInsertDebugUtilsLabel(vk::Queue vkQueue, const VkDebugUtilsLabelEXT& vkLabelInfo)
	{
#if LT_VK_DEBUG_EXT
		if (m_bDebugUitlEnable && m_sDebugUtilFuncs.fnQueueInsertLabel && vkQueue)
		{
			m_sDebugUtilFuncs.fnQueueInsertLabel(vkQueue, &vkLabelInfo);
		}
#endif
	}

	void vkContext::WaitIdel()
	{
		vk::Queue& queueGraphics = GetInstance().GetCmdQueue();
		vk::Queue& queueSurface = GetInstance().GetCmdQueueForSurface();

		if (queueGraphics)
		{
			queueGraphics.waitIdle();
		}
		if (queueSurface)
		{
			queueSurface.waitIdle();
		}
	}

	vk::Queue& vkContext::GetCmdQueue() {
		return GetInstance().m_vkQueue;
	}

	vk::Queue& vkContext::GetCmdQueueForSurface() {
		if (GetInstance().IsGraphicsSurfaceSameQueue()) {
			return GetCmdQueue();
		}
		else {
			return GetInstance().m_vkQueueForSurface;
		}
	}

	vk::CommandPool& vkContext::GetCmdPool()
	{
		return GetInstance().m_vkCommandPool;
	}

	CommandBufferWrapper& vkContext::GetCmdBuffer(FlightFrameIndex nIndex)
	{
		return GetInstance().m_arrGraphicCmdBuffer[nIndex];
	}

	vk::CommandBuffer vkContext::BeginSingleTimeCmdBuffer()
	{
		vk::Device& device = vkContext::GetVkDevice();
		vk::Queue& queue = vkContext::GetCmdQueue();

		// 创建临时的command buffer
		vk::CommandBufferAllocateInfo cbai;
		cbai
			.setCommandBufferCount(1)
			.setCommandPool(vkContext::GetCmdPool())
			.setLevel(vk::CommandBufferLevel::ePrimary)
			;

		std::vector<vk::CommandBuffer> vkTempCmdBuffers = device.allocateCommandBuffers(cbai);

		// 开始记录命令
		vk::CommandBufferBeginInfo cbbi;
		cbbi.setFlags(vk::CommandBufferUsageFlagBits::eOneTimeSubmit);
		vkTempCmdBuffers[0].begin(cbbi);

		return vkTempCmdBuffers[0];
	}

	void vkContext::EndSingleTimeCmdBuffer(vk::CommandBuffer& cmdBuffer)
	{
		vk::Queue& queue = vkContext::GetCmdQueue();
		vk::Device& device = vkContext::GetVkDevice();

		// 结束记录命令
		cmdBuffer.end();

		// 提交命令
		vk::SubmitInfo si;
		si.setCommandBuffers(cmdBuffer);
		queue.submit(si);

		// 等待命令执行完成
		queue.waitIdle();

		device.freeCommandBuffers(vkContext::GetCmdPool(), cmdBuffer);
	}

	void vkContext::TransitionImageLayout(
		vk::CommandBuffer& cmdBuffer,
		const vk::Image& image,
		vk::PipelineStageFlags srcStage, 
		vk::PipelineStageFlags dstStage,
		vk::ImageLayout srcLayout,
		vk::ImageLayout dstLayout
	)
	{


		vk::ImageSubresourceRange isr;
		isr
			.setAspectMask(vk::ImageAspectFlagBits::eColor)
			.setLayerCount(1)
			.setLevelCount(1)
			;

		std::array<vk::ImageMemoryBarrier, 1> imb;
		imb[0]
			.setOldLayout(srcLayout)
			.setNewLayout(dstLayout)
			.setImage(image)
			.setSrcQueueFamilyIndex(vk::QueueFamilyIgnored)
			.setDstQueueFamilyIndex(vk::QueueFamilyIgnored)
			.setSubresourceRange(isr)
			;

		std::vector<vk::MemoryBarrier> mb;
		std::vector<vk::BufferMemoryBarrier> bmb;

		cmdBuffer.pipelineBarrier(srcStage, dstStage, vk::DependencyFlagBits::eByRegion, mb, bmb, imb);
	}


	vk::Device& vkContext::GetVkDevice() {
		return GetInstance().m_vkDevice;
	}

	vk::Instance& vkContext::GetVulkanInstance()
	{
		return GetInstance().m_vkInstance;
	}

	vk::PhysicalDevice& vkContext::GetPhysicalDevice()
	{
		return GetInstance().m_phyDevice;
	}

	bool vkContext::GetIsAnisotropySampleSupported()
	{
		return GetInstance().m_bIsAnisotropySampleSupported;
	}

	void vkContext::InitVulkanInstance(const std::vector<const char* >& extensions) {
		if (!s_pVkContext)
		{
			s_pVkContext = new vkContext(extensions);
		}

		s_pVkContext->CreateVkInstance(extensions);
	}

	void vkContext::InitVulkanDevice(vk::SurfaceKHR surface) {


		s_pVkContext->PickPhyDevice();
		s_pVkContext->CreateVkDevice(surface);

		// 着色器编译器初始化
		SlangCompiler::Init();

		s_pVkContext->CreateCommandPool();
	}

	void vkContext::InitCommandBuffers()
	{
		s_pVkContext->CreateCommandBuffer();
	}

	void vkContext::ReleaseCommandBuffers()
	{
		for (CommandBufferWrapper& cmdBuffer : s_pVkContext->m_arrGraphicCmdBuffer) {
			cmdBuffer.Destroy(GetVkDevice(), GetCmdPool());
		}
		// 没有使用
		s_pVkContext->m_arrSurfaceCmdBuffer;
	}

} // namespace LT