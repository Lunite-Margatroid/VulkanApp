#pragma once
#include "FenceManager.hpp"
#include "DescriptorSetWrapper.hpp"
#include "SemaphoreBarrier.hpp"
#include "MeshManager.hpp"
namespace LT {
	struct CmdSubmitInfo {
		std::vector<vk::Semaphore> vecSemToWait;
		std::vector<vk::PipelineStageFlags> vecSemWaitMasks;
		std::vector<vk::Semaphore> vecSemToSignal;
	};

	class CommandBufferWrapper {
		struct CmdBufferWithFence {
			vk::CommandBuffer cmdBuffer;
			FenceRef refFence;

			CmdBufferWithFence() 
				: cmdBuffer(VK_NULL_HANDLE)
				, refFence(INVALID_FENCE_HANDLE)
			{}

			CmdBufferWithFence(const vk::CommandBuffer& cmdBuf, const FenceRef fence)
				: cmdBuffer(cmdBuf)
				, refFence(fence)
			{}
		};

	private:
		std::array<CmdBufferWithFence, RENDERER_COMMAND_BUFFER_COUNT> m_arrCmdBuffers;
		std::queue<size_t> m_qCmdBuffers;
		vk::Queue m_queue;
		CmdBufferWithFence& Front() { return m_arrCmdBuffers[m_qCmdBuffers.front()]; }
	public:
		CommandBufferWrapper();
		CommandBufferWrapper(const CommandBufferWrapper&) = delete;
		CommandBufferWrapper(CommandBufferWrapper&&) = default;
		CommandBufferWrapper& operator=(const CommandBufferWrapper&) = delete;
		CommandBufferWrapper& operator=(CommandBufferWrapper&&) = default;

		void Init(vk::Device device, vk::Queue cmdQueue, vk::CommandPool vkCmdPool);
		void Destroy(vk::Device device, vk::CommandPool vkCmdPool);
		FenceRef Submit(const CmdSubmitInfo& sSubmitInfo);
		FenceRef BarrierSubmit(const SemaphoreBarrier& barrier, std::span<vk::PipelineStageFlags> vecSemWaitMasks);

		void PipelineBarrier2(const vk::DependencyInfo sDependencyInfo);
		void Begin(const vk::CommandBufferBeginInfo& sBeginInfo);
		void BeginRendering(const vk::RenderingInfo& sRenderingInfo);
		void BindPipeline(const vk::PipelineBindPoint& pipelineBindPoint, const vk::Pipeline pipeline);
		void BindVertexBuffers(uint32_t firstBinding, std::span<vk::Buffer> buffers, std::span<vk::DeviceSize> offsets);
		void BindIndexBuffer(vk::Buffer buffer, vk::DeviceSize offset, vk::IndexType indexType);
		void BindDescriptorSets(
			vk::PipelineBindPoint pipelineBindPoint,
			const vk::PipelineLayout& layout,
			uint32_t firstSet,
			const std::vector<DescriptorSetWrapper*>& descriptorSets,
			const std::vector<uint32_t>& dynamicOffsets);

		void SetViewport(uint32_t firstViewport,std::span<vk::Viewport> viewports);
		void SetScissor(uint32_t firstScissor, std::span<vk::Rect2D> scissors);
		void DrawIndexed(
			uint32_t         indexCount,
			uint32_t         instanceCount,
			uint32_t         firstIndex,
			int32_t          vertexOffset,
			uint32_t         firstInstance);

		void Draw(
			uint32_t vertexCount,
			uint32_t instanceCount,
			uint32_t firstVertex,
			uint32_t firstInstance
		);

		void EndRendering();
		void End();

		void PushConstants(
			vk::PipelineLayout                       layout,
			vk::ShaderStageFlags                     stageFlags,
			uint32_t                             offset,
			uint32_t size,
			const void* pValues
		);

		void Bind(const MeshRef& mesh);
	};

} // namspace LT
