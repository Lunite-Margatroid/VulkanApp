#pragma once
#include "FenceManager.hpp"

namespace LT {
//┌───────────────────────┐
//│ wait for last submit  │
//└──────────┬────────────┘
//           │             
//┌──────────▼────────────┐
//│ UpdateDescriptorSet   │
//└─────────┬─────────────┘
//          │              
//          ▼              
// ┌────────────────────┐  
// │ bind to pipeline   │  
// └────────┬───────────┘  
//          │              
// ┌────────▼───────────┐  
// │   front->SetFence  │  
// └─────────┬──────────┘  
//           │             
//┌──────────▼───────────┐ 
//│   push front to back │ 
//└──────────┬───────────┘ 
//           │             
//  ┌────────▼────────────┐
//  │      pop front      │
//  └─────────────────────┘

	class DescriptorSetWrapper {
	private:
		struct DescriptorSetWithFence {
			vk::DescriptorSet vkDescriptorSet;
			FenceRef refFenceDrawing;
			DescriptorSetWithFence()
				: vkDescriptorSet(VK_NULL_HANDLE)
				, refFenceDrawing(INVALID_FENCE_HANDLE)
			{}
		};

		std::array<DescriptorSetWithFence, RENDERER_DESCRIPTOR_SET_COUNT> m_arrDescriptorSets;

		std::queue<size_t> m_qDescriptorSets;

	private:
		DescriptorSetWithFence& Front() { return m_arrDescriptorSets[m_qDescriptorSets.front()]; }

	public:
		DescriptorSetWrapper();
		DescriptorSetWrapper(const DescriptorSetWrapper&) = delete;
		DescriptorSetWrapper(DescriptorSetWrapper&&) = delete;
		DescriptorSetWrapper& operator = (const DescriptorSetWrapper&) = delete;
		DescriptorSetWrapper& operator = (DescriptorSetWrapper&&) = delete;

		// 这里创建的vkDescriptorSet控制权交给DescriptorSetWrapper
		// 调用Destroy释放
		void Init(vk::DescriptorPool vkDescriptorPool, const vk::DescriptorSetLayout& sDescriptorSet);
		void Destroy(vk::DescriptorPool vkDescriptorPool);
		// 该函数会等待Fence
		vk::DescriptorSet GetNativeDescriptorSet();
		vk::DescriptorSet GetNativeDescriptorSetWithoutWaiting();
		void WaitForFenceDrawing();
		FenceRef GetFenceDrawing();
		void SetFenceDrawing(const FenceRef& refFence);

		void UpdateDescriptorSets(std::span<vk::WriteDescriptorSet> descriptorWrites);
		// 一次绑定所有的Descriptor
		// 当该DescriptorSet不会绑定其他资源时，使用该接口
		// 只绑定一次
		void UpdateAllDescriptorSets(std::span<vk::WriteDescriptorSet> descriptorWrites);

		void PopFrontAndPushBack();

		operator bool() const;
	};
}// namespace LT