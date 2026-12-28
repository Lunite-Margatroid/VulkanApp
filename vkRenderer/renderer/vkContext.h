#pragma once
#include "CommandBufferWrapper.hpp"

#ifdef _DEBUG

#define LT_VK_DEBUG_EXT 1

#else

#define LT_VK_DEBUG_EXT 0

#endif

namespace LT {
#define VK_CONTEXT_DEVICE vk::Device& device = vkContext::GetVkDevice()
#if LT_VK_DEBUG_EXT
// 转发给vkContext对应的Debug Utils接口(内部通过函数指针调用)
#define LT_SetDebugUtilsObjectName(...) vkContext::GetInstance().SetDebugUtilsObjectName(__VA_ARGS__)
#define LT_CmdBeginDebugUtilsLabel(...) vkContext::GetInstance().CmdBeginDebugUtilsLabel(__VA_ARGS__)
#define LT_CmdEndDebugUtilsLabel(...) vkContext::GetInstance().CmdEndDebugUtilsLabel(__VA_ARGS__)
#define LT_CmdInsertDebugUtilsLabel(...) vkContext::GetInstance().CmdInsertDebugUtilsLabel(__VA_ARGS__)
#define LT_QueueBeginDebugUtilsLabel(...) vkContext::GetInstance().QueueBeginDebugUtilsLabel(__VA_ARGS__)
#define LT_QueueEndDebugUtilsLabel(...) vkContext::GetInstance().QueueEndDebugUtilsLabel(__VA_ARGS__)
#define LT_QueueInsertDebugUtilsLabel(...) vkContext::GetInstance().QueueInsertDebugUtilsLabel(__VA_ARGS__)
#else
// Release下为空操作 不会对参数求值
#define LT_SetDebugUtilsObjectName(...) ((void)0)
#define LT_CmdBeginDebugUtilsLabel(...) ((void)0)
#define LT_CmdEndDebugUtilsLabel(...) ((void)0)
#define LT_CmdInsertDebugUtilsLabel(...) ((void)0)
#define LT_QueueBeginDebugUtilsLabel(...) ((void)0)
#define LT_QueueEndDebugUtilsLabel(...) ((void)0)
#define LT_QueueInsertDebugUtilsLabel(...) ((void)0)
#endif


	static uint32_t GetLastFlightFrameIndex(uint32_t nIndex) {
		return (nIndex + RENDERER_DEFAULT_FLIGHT_FRAME_NUM - 1) % RENDERER_DEFAULT_FLIGHT_FRAME_NUM;
	}

	class SwapChain;

	class vkContext final {

		friend class SwapChain;

	private:
		vk::Instance m_vkInstance;
	private:

		vk::PhysicalDevice m_phyDevice;
		vk::Device m_vkDevice;
		// vk命令队列
		// 使用GetCmdQueue和GetCmdQueueForSurface获取命令队列
		vk::Queue m_vkQueue;
		vk::Queue m_vkQueueForSurface;


		// Command Pool
		vk::CommandPool m_vkCommandPool;
		//std::vector<vk::CommandBuffer> m_vecCommandBuffers;
		std::array<CommandBufferWrapper, RENDERER_DEFAULT_FLIGHT_FRAME_NUM> m_arrGraphicCmdBuffer;
		// 没有使用
		std::array<CommandBufferWrapper, RENDERER_DEFAULT_FLIGHT_FRAME_NUM> m_arrSurfaceCmdBuffer;

		// 获取的命令队列的索引 来自物理设备
		std::optional<uint32_t> m_nQueueFamilyIndex; // 支持图形的命令队列
		std::optional<uint32_t> m_nQueueIndexForSurface; // 支持sruface的命令队列

		// 是否支持各向异性采样
		// CheckPhysicalDeivceFeatures会修改该字段
		bool m_bIsAnisotropySampleSupported;
	private:
		// debug uitls 扩展函数
#if LT_VK_DEBUG_EXT
		struct DebugUtilsFuncs {
			PFN_vkSetDebugUtilsObjectNameEXT      fnSetObjectName = nullptr;
			PFN_vkSetDebugUtilsObjectTagEXT       fnSetObjectTag = nullptr;
			PFN_vkCmdBeginDebugUtilsLabelEXT      fnCmdBeginLabel = nullptr;
			PFN_vkCmdEndDebugUtilsLabelEXT        fnCmdEndLabel = nullptr;
			PFN_vkCmdInsertDebugUtilsLabelEXT     fnCmdInsertLabel = nullptr;
			PFN_vkQueueBeginDebugUtilsLabelEXT    fnQueueBeginLabel = nullptr;
			PFN_vkQueueEndDebugUtilsLabelEXT      fnQueueEndLabel = nullptr;
			PFN_vkQueueInsertDebugUtilsLabelEXT   fnQueueInsertLabel = nullptr;
			PFN_vkSubmitDebugUtilsMessageEXT      fnSubmitMessage = nullptr;
			PFN_vkCreateDebugUtilsMessengerEXT    fnCreateMessenger = nullptr;
			PFN_vkDestroyDebugUtilsMessengerEXT   fnDestroyMessenger = nullptr;
		}
		m_sDebugUtilFuncs;

		bool m_bDebugUitlEnable = false;
#endif

	private:
		vkContext(const std::vector<const char* >& extensions);
		

		void CreateVkInstance(const std::vector<const char* >& extensions);
		void PickPhyDevice();
		void CreateVkDevice(vk::SurfaceKHR surface);

		void CreateCommandPool();
		void CreateCommandBuffer();

		void CheckPhysicalDeivceFeatures();

		void InitDebugUtil();

	public:
		// 找到了一个同时支持Surface和Graphics的Queue且只创建了一个Queue
		inline bool IsGraphicsSurfaceSameQueue() const noexcept {
			return m_nQueueFamilyIndex.has_value() && \
				m_nQueueIndexForSurface.has_value() && \
				m_nQueueFamilyIndex.value() == m_nQueueIndexForSurface.value();
		}

		~vkContext();

		void SetDebugUtilsObjectName(const VkDebugUtilsObjectNameInfoEXT& vkNameInfo);
		void CmdBeginDebugUtilsLabel(vk::CommandBuffer vkCommandBuffer, const VkDebugUtilsLabelEXT& vkLabelInfo);
		void CmdEndDebugUtilsLabel(vk::CommandBuffer vkCommandBuffer);
		void CmdInsertDebugUtilsLabel(vk::CommandBuffer vkCommandBuffer, const VkDebugUtilsLabelEXT& vkLabelInfo);
		void QueueBeginDebugUtilsLabel(vk::Queue vkQueue, const VkDebugUtilsLabelEXT& vkLabelInfo);
		void QueueEndDebugUtilsLabel(vk::Queue vkQueue);
		void QueueInsertDebugUtilsLabel(vk::Queue vkQueue, const VkDebugUtilsLabelEXT& vkLabelInfo);

		// ------------ 静态 ----------------------
	private:
		static vkContext* s_pVkContext;
	public:
		static void InitVulkanInstance(const std::vector<const char* >& extensions);
		static void InitVulkanDevice(vk::SurfaceKHR surface);
		static void InitCommandBuffers();
		static void ReleaseCommandBuffers();
		static void Release();
		static vkContext& GetInstance();
		static vk::Device& GetVkDevice();
		static vk::Instance& GetVulkanInstance();
		static vk::PhysicalDevice& GetPhysicalDevice();

		static bool GetIsAnisotropySampleSupported();

		static void WaitIdel();

		static vk::Queue& GetCmdQueue();
		static vk::Queue& GetCmdQueueForSurface();
		static vk::CommandPool& GetCmdPool();

		static CommandBufferWrapper& GetCmdBuffer(FlightFrameIndex nIndex);

		static vk::CommandBuffer BeginSingleTimeCmdBuffer();

		static void EndSingleTimeCmdBuffer(vk::CommandBuffer& cmdBuffer);

		static void TransitionImageLayout(
			vk::CommandBuffer& cmdBuffer, const vk::Image& image, 
			vk::PipelineStageFlags srcStage, vk::PipelineStageFlags dstStage,
			vk::ImageLayout srcLayout, vk::ImageLayout dstLayout);
	};

}