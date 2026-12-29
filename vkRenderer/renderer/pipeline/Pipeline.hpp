#pragma once
// material
#include "MaterialManager.hpp"
// Mesh
#include "MeshManager.hpp"

// buffer
#include "ConstBuffer.h"
#include "IndexBuffer.h"
#include "VertexBuffer.h"
#include "BufferManager.h"

// Image
#include "Image2DDepthBuffer.h"
#include "Image2DShaderRes.h"
#include "ImageManager.h"

// Entity
#include "EntityRenderMesh.hpp"
#include "EntityRenderLight.hpp"
#include "EntityManager.hpp"

// Render View
#include "RenderViewSingleCamera.hpp"

// RenderPass
#include "GraphicPass.hpp"

// Render Stage
#include "IRenderStage.hpp"

// Fence Manager
#include "FenceManager.hpp"

// Light Manager
#include "LightManager.hpp"

// Camera and RenderView
#include "Camera2D.hpp"
#include "RenderViewSingleCamera2D.hpp"

namespace LT {

#if LT_VK_DEBUG_EXT
// Pipeline作用域宏: 构造时在队列上Begin一个Debug Utils标签 析构时End
// 注意: strPipelineLabel需为字符串字面量(局部类的成员函数不能引用外层函数的自动变量)
#define PIPELINE_SCOPE(strPipelineLabel) struct ClassPipelineScope{\
	vk::Queue m_vkQueue;\
	ClassPipelineScope(){\
		m_vkQueue = vkContext::GetCmdQueue();\
		LT_QueueBeginDebugUtilsLabel(m_vkQueue, MakeDebugUtilsLabel(strPipelineLabel));\
	}\
	~ClassPipelineScope(){\
		LT_QueueEndDebugUtilsLabel(m_vkQueue);\
	}\
	} objectPipelineScope;
#else
#define PIPELINE_SCOPE(strPipelineLabel) ((void)0);
#endif

	class VertexBuffer;
	class IndexBuffer;
	class ConstBuffer;
	class ImageSampler;
	class Image2DShaderRes;
	class Image2DDepthBuffer;
	class GraphicPass;
	class EntityRender; 
	class RenderViewSingleCamera;

	struct FrameInfo {
		// 只增的帧序列
		FrameIndex nFrameIndex;
		// Flight Frame的索引
		// 小于最大Flight Frame的数量
		FlightFrameIndex nFightFrameIndex;
		// 渲染对象
		std::vector<EntityRender*> vecEntityRender;
		// RenderView
		RenderViewSingleCamera* pRenderView;

		std::vector<ImageID> vecRenderTargets;

		
		// inout参数
		// 输入为acquireNextImage的Fence
		// 输出当前帧最后一次Submit的Fence
		FenceRef fenceDrawing;

		uint32_t nWidth;
		uint32_t nHeight;

		bool bLightDirty; // 该帧灯光是否有更新
		std::vector<std::pair<LightUniformBuffer, std::bitset<LIGHT_GROUP_MAX_COUNT>>> vecLightBuffer;

	};

	struct PipelineExecuteInfo {
		// 只增的帧序列
		FrameIndex nFrameIndex;
		// Flight Frame的索引
		// 小于最大Flight Frame的数量
		FlightFrameIndex nFightFrameIndex;
		// 渲染对象
		std::vector<EntityRender*> vecEntityRender;
		// RenderView
		RenderViewSingleCamera* pRenderView;

		std::vector<ImageID> vecRenderTargets;

		std::vector<vk::PipelineStageFlags> vecSemWaitMask;

		// 通常作为inout参数
		FenceRef refFence;

		uint32_t nWidth;
		uint32_t nHeight;

		bool bLightDirty; // 该帧灯光是否有更新
		std::vector<std::pair<LightUniformBuffer, std::bitset<LIGHT_GROUP_MAX_COUNT>>> vecLightBuffer;

		// 该Pipeline是否需要clear color attachment
		// 一个inout参数
		std::vector<bool> vecColorClear;
	};


	class Pipeline {
	protected:
		// render target size
		uint32_t m_nWidth;
		uint32_t m_nHeight;

		std::vector<PipelineIOType> m_vecColorInType;
		std::vector<PipelineIOType> m_vecColorOutType;
		PipelineIOType m_eDepthInType;
		PipelineIOType m_eDepthOutType;
	public:
		Pipeline();
		virtual ~Pipeline();

		void UpdateConstBuffer();

		virtual void Resize(uint32_t nWidth, uint32_t nHeight) = 0;

		virtual void Execute(PipelineExecuteInfo& sInOutFrameInfo) = 0;

		uint32_t GetWidth() const { return m_nWidth; }
		uint32_t GetHeight() const { return m_nHeight; }

		virtual void SetColorInType(const std::vector<PipelineIOType>& vecColorInType);
		virtual void SetColorOutType(const std::vector<PipelineIOType>& vecColorOutType);

		virtual void SetDepthInType(PipelineIOType eDepthInType);
		virtual void SetDepthOutType(PipelineIOType eDepthOutType);
	};
}// namespace LT