// Stage基类
#pragma once
#include "DeviceImage.h"
#include "renderView/RenderView.hpp"
#include "FenceManager.hpp"
#include "vkContext.h"

#include "TransitionPass.hpp"

namespace LT {
#if LT_VK_DEBUG_EXT
	// 根据字符串生成Debug Utils标签(名称 + 由字符串哈希随机生成的颜色 相同字符串颜色固定)
	inline VkDebugUtilsLabelEXT MakeDebugUtilsLabel(const char* szLabel)
	{
		// FNV-1a 64位哈希
		uint64_t nHash = 14695981039346656037ull;
		if (szLabel)
		{
			for (const unsigned char* p = reinterpret_cast<const unsigned char*>(szLabel); *p != '\0'; ++p)
			{
				nHash ^= static_cast<uint64_t>(*p);
				nHash *= 1099511628211ull;
			}
		}

		// 由哈希的不同位段决定色相/饱和度/明度 保证颜色明亮且易于区分
		const float fHue = static_cast<float>(nHash & 0xFFFFull) / 65536.f;
		const float fSat = 0.55f + 0.35f * static_cast<float>((nHash >> 16) & 0xFFull) / 255.f;
		const float fVal = 0.75f + 0.25f * static_cast<float>((nHash >> 24) & 0xFFull) / 255.f;

		// HSV -> RGB
		const float fH = fHue * 6.f;
		const int nSector = static_cast<int>(fH) % 6;
		const float fF = fH - static_cast<float>(static_cast<int>(fH));
		const float fP = fVal * (1.f - fSat);
		const float fQ = fVal * (1.f - fSat * fF);
		const float fT = fVal * (1.f - fSat * (1.f - fF));

		VkDebugUtilsLabelEXT sLabelInfo = {};
		sLabelInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
		sLabelInfo.pLabelName = szLabel;
		switch (nSector)
		{
		case 0: sLabelInfo.color[0] = fVal; sLabelInfo.color[1] = fT; sLabelInfo.color[2] = fP; break;
		case 1: sLabelInfo.color[0] = fQ; sLabelInfo.color[1] = fVal; sLabelInfo.color[2] = fP; break;
		case 2: sLabelInfo.color[0] = fP; sLabelInfo.color[1] = fVal; sLabelInfo.color[2] = fT; break;
		case 3: sLabelInfo.color[0] = fP; sLabelInfo.color[1] = fQ; sLabelInfo.color[2] = fVal; break;
		case 4: sLabelInfo.color[0] = fT; sLabelInfo.color[1] = fP; sLabelInfo.color[2] = fVal; break;
		default: sLabelInfo.color[0] = fVal; sLabelInfo.color[1] = fP; sLabelInfo.color[2] = fQ; break;
		}
		sLabelInfo.color[3] = 1.f;
		return sLabelInfo;
	}

// Stage作用域宏: 构造时在队列上Begin一个Debug Utils标签 析构时End
// 注意: strStageLabel需为字符串字面量(局部类的成员函数不能引用外层函数的自动变量)
#define RENDER_STAGE_SCOPE(strStageLabel) struct ClassStageScope{\
	vk::Queue m_vkQueue;\
	ClassStageScope(){\
		m_vkQueue = vkContext::GetCmdQueue();\
		LT_QueueBeginDebugUtilsLabel(m_vkQueue, MakeDebugUtilsLabel(strStageLabel));\
	}\
	~ClassStageScope(){\
		LT_QueueEndDebugUtilsLabel(m_vkQueue);\
	}\
	} objectStageScope;
#else
#define RENDER_STAGE_SCOPE(strStageLabel) ((void)0);
#endif


	class EntityRender;

	class Pipeline;

	struct StageExecuteInfo {
		uint32_t nWidth;
		uint32_t nHeight;
		FlightFrameIndex nFlightFrameIndex;
		ImageID nDepthBufferID;
		std::vector<ImageID> vecRenderTarget;
		//std::vector<EntityRender*> vecRenderEntity;
		std::map<MaterialID, std::vector<EntityRender*>> mapRenderEntity;
		RenderView* pRenderView;

		// 暂时没有使用
		// submit时 输入的总是eAllGraphic
		std::vector<vk::PipelineStageFlags> vecSemWaitMask;

		// 当前Stage最后一次Submit的Fence
		// 通常作为输出参数
		FenceRef refFence;

		// 该Stage实例所属的Pipeline
		Pipeline* pPipeline;
		// 该Stage是否需要clear color attachment
		// 一个inout参数
		std::vector<bool> vecColorClear;
		bool bDepthClear;

		StageExecuteInfo() 
			: nWidth(0)
			, nHeight(0)
			, nFlightFrameIndex(-1)
			, nDepthBufferID(INVALID_IMAGE_ID)
			, pRenderView(nullptr)
			, refFence(INVALID_FENCE_HANDLE)
			, pPipeline(nullptr)
			, bDepthClear(true)
		{}
	};

	struct StageDrawBeginInfo {
		uint32_t nWidth;
		uint32_t nHeight;
		FlightFrameIndex nFlightFrameIndex;
		ImageID nDepthBufferID;
		std::vector<ImageID> vecRenderTarget;

		std::vector<vk::AttachmentLoadOp> vecColorLoadOp;
		std::vector<vk::AttachmentStoreOp> vecColorStoreOp;
		vk::AttachmentLoadOp eDepthLoadOp;
		vk::AttachmentStoreOp eDepthStoreOp;
		StageDrawBeginInfo() 
			: nWidth(0)
			, nHeight(0)
			, nFlightFrameIndex(-1)
			, nDepthBufferID(INVALID_IMAGE_ID)
			, eDepthLoadOp(vk::AttachmentLoadOp::eLoad)
			, eDepthStoreOp(vk::AttachmentStoreOp::eDontCare)
		{}
	};

	struct StageDrawEndInfo {
		FlightFrameIndex nFlightFrameIndex;

		// 这里面有Submit 需要时序控制
		std::vector<vk::Semaphore> vecSemWait;
		std::vector<vk::PipelineStageFlags> vecSemWaitMask;

		std::vector<vk::Semaphore> vecSemSignal;

		// 当前Stage最后一次Submit的Fence
		// 通常作为输出参数
		FenceRef refFence;
		StageDrawEndInfo() :nFlightFrameIndex(-1){}
	};

	struct StageBeginInfo {
		FlightFrameIndex nFlightFrameIndex;
		// 需要Transition的Image
		ImageID nDepthBufferID;
		std::vector<ImageID> vecRenderTarget;
		// 需要等待的Semaphore
		std::vector<vk::Semaphore> vecSemWait;
		std::vector<vk::PipelineStageFlags> vecSemWaitMask;
		// 发射的Semaphore
		std::vector<vk::Semaphore> vecSemSignal;
		// 当前Submit的Fence
		FenceRef refFence;
		StageBeginInfo() 
			: nFlightFrameIndex(0)
			, nDepthBufferID(INVALID_IMAGE_ID)
			, refFence(INVALID_FENCE_HANDLE)
		{}
	};

	using StageEndInfo = StageBeginInfo;

	class IRenderStage {
	protected:
		
		// 标识Transition类型
		std::vector<PipelineIOType> m_vecColorInType;
		std::vector<PipelineIOType> m_vecColorOutType;
		PipelineIOType m_eDepthInType;
		PipelineIOType m_eDepthOutType;

		// Begin Stage Transition
		std::array<vk::Semaphore, RENDERER_DEFAULT_FLIGHT_FRAME_NUM> m_arrSemTransitionBegin;
		// End Stage Transition
		std::array<vk::Semaphore, RENDERER_DEFAULT_FLIGHT_FRAME_NUM> m_arrSemTransitionEnd;

		TransitionPass m_passTransition;

	public:
		IRenderStage();
		virtual ~IRenderStage();
	

		virtual RenderStageType GetRenderStageType() const = 0;
		virtual void Execute(StageExecuteInfo& sInOutExecuteInfo) = 0;

		// 主要进行Transition
		// 如果输出的Fence是false 就是没有进行Transition 没有submit
		void StageBegin(StageBeginInfo& sInOutBeginInfo);
		// 主要进行Transition
		void StageEnd(StageEndInfo& sInOutEndInfo);

		virtual bool OutNeedTransiton(std::span<ImageID> vecColorAttachments) const;
		//virtual bool InNeedTransiton() const;

		// 输入的颜色缓冲的类型
		void SetColorInType(const std::vector<PipelineIOType>& vecColorInType);
		// 输出的颜色缓冲的类型
		void SetColorOutType(const std::vector<PipelineIOType>& vecColorOutType);
		// 输入的深度缓冲的类型
		void SetDepthInType(PipelineIOType eDepthInType);
		// 输出的深度缓冲的类型
		void SetDepthOutType(PipelineIOType eDepthOutType);
	};

} // namespace LT