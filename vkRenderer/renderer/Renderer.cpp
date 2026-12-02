#include "vkRendererCommon.h"
#include "EngineCommon.h"
#include "vkContext.h"

#include "Renderer.h"
#include "DeviceMemoryManager.h"
#include "ImageManager.h"
#include "ImgRes.hpp"
#include "sampler/SamplerManager.h"
#include "MeshStatic.hpp"

#include "SwapChain.h"

#include "DisplayDevice.hpp"
#include "View.hpp"

#include "Camera.h"
#include "CameraPerspective.h"

#include "MaterialManager.hpp"
#include "MaterialLightObj.hpp"

namespace LT {
	Renderer::Renderer()
		: m_pDisplayDevice(nullptr)
		, m_pView(nullptr)
	{
		VK_CONTEXT_DEVICE;

		m_pRenderView.reset(new RenderViewSingleCamera());

		m_refRectangleMesh = MeshManager::CreatePlane(1.f);
		m_refSphereMesh = MeshManager::CreateSphere(1.f, 16, 8);

		auto [pRectVertex, pRectIndex] = BufferManager::CreateVertexIndexBuffer(m_refRectangleMesh);
		m_pRectVertex = pRectVertex;
		m_pRectIndex = pRectIndex;

		auto [pSphereVertex, pSphereIndex] = BufferManager::CreateVertexIndexBuffer(m_refSphereMesh);
		m_pSphereVertex = pSphereVertex;
		m_pSphereIndex = pSphereIndex;

		m_refMaterialLightObj = MaterialManager::CreateMaterial(MaterialType::eLightObj);
	}
	Renderer::~Renderer()
	{
		VK_CONTEXT_DEVICE;

		m_refRectangleMesh = MeshRef();
		m_refSphereMesh = MeshRef();

		m_pRenderView.reset();

		BufferManager::DeleteBuffer(m_pRectVertex);
		BufferManager::DeleteBuffer(m_pRectIndex);
		BufferManager::DeleteBuffer(m_pSphereVertex);
		BufferManager::DeleteBuffer(m_pSphereIndex);

		m_refMaterialLightObj = MaterialRef();
	}

	void Renderer::SetViewMat(const glm::mat4& matView)
	{
		m_pRenderView->SetViewMat(matView);
	}

	void Renderer::SetProjectionMat(const glm::mat4&  matProjection)
	{
		m_pRenderView->SetProjectionMat(matProjection);
	}

	void Renderer::SetCameraPos(const glm::vec4& vec4CameraPos) {
		m_pRenderView->SetCameraPos(vec4CameraPos);
	}

	void Renderer::DrawFrame(FrameInfo& sInOutFrameInfo) {
		vk::Device& device = vkContext::GetVkDevice();		

		FlightFrameIndex nFlightFrameIndex = sInOutFrameInfo.nFightFrameIndex;

		// Update RenderView
		Camera* pCamera = m_pView->GetCamera();

		pCamera->FitScreen(sInOutFrameInfo.nWidth, sInOutFrameInfo.nHeight);
		m_pRenderView->SetCameraPos(pCamera->GetEye());
		m_pRenderView->SetProjectionMat(pCamera->GetProjectionMat());
		m_pRenderView->SetViewMat(pCamera->GetViewMat());
		

		// 收集RenderEntity
		m_pView->GetRenderEntityAndLight(sInOutFrameInfo.vecEntityRender, sInOutFrameInfo.vecLightBuffer, sInOutFrameInfo.bLightDirty);
		sInOutFrameInfo.pRenderView = m_pRenderView.get();

		// 收集灯光渲染对象
		if(sInOutFrameInfo.bLightDirty)
		{
			m_vecLightEntity.clear();
			uint32_t nLightEntityCount = 0;
			for (auto& [sLightBuffer, bitLightGroup] : sInOutFrameInfo.vecLightBuffer) {
				if (sLightBuffer.nLightType == LightType::eLightSphere || sLightBuffer.nLightType == LightType::eLightRect)
				{
					if (m_vecLight.size() < ++nLightEntityCount)
					{
						m_vecLight.push_back(EntityManager::CreateEntityRenderMesh());
					}
					EntityRenderLight* pEntityLight = reinterpret_cast<EntityRenderLight*>(m_vecLight[nLightEntityCount - 1].GetPtr());
					if (sLightBuffer.nLightType == LightType::eLightSphere) {
						pEntityLight->SetVertexBuffer(m_pSphereVertex);
						pEntityLight->SetIndexBuffer(m_pSphereIndex);
					}
					else if (sLightBuffer.nLightType == LightType::eLightRect) {
						pEntityLight->SetVertexBuffer(m_pRectVertex);
						pEntityLight->SetIndexBuffer(m_pRectIndex);
					}
					m_vecLightEntity.push_back(pEntityLight);
				}
			}
		}
		sInOutFrameInfo.vecEntityRender.insert(sInOutFrameInfo.vecEntityRender.end(), m_vecLightEntity.begin(), m_vecLightEntity.end());

		const std::vector<Layer*>& layers = m_pView->GetLayers();

		PipelineExecuteInfo sPipelineExecuteInfo = {};
		sPipelineExecuteInfo.nFrameIndex = sInOutFrameInfo.nFrameIndex;
		sPipelineExecuteInfo.nFightFrameIndex = nFlightFrameIndex;
		sPipelineExecuteInfo.vecEntityRender = sInOutFrameInfo.vecEntityRender;
		sPipelineExecuteInfo.pRenderView = sInOutFrameInfo.pRenderView;
		sPipelineExecuteInfo.vecRenderTargets = sInOutFrameInfo.vecRenderTargets;
		sPipelineExecuteInfo.nWidth = sInOutFrameInfo.nWidth;
		sPipelineExecuteInfo.nHeight = sInOutFrameInfo.nHeight;
		sPipelineExecuteInfo.bLightDirty = sInOutFrameInfo.bLightDirty;
		sPipelineExecuteInfo.vecLightBuffer = sInOutFrameInfo.vecLightBuffer;
		sPipelineExecuteInfo.vecColorClear.push_back(true);
		sPipelineExecuteInfo.refFence = sInOutFrameInfo.fenceDrawing;

		bool bFirstPipeline = true;
		uint32_t nPipelineCounter = 0;
		for (int i =0; i < layers.size();++i)
		{
			const std::vector<Pipeline*> pipelines = layers[i]->GetPipelines();

			for (int j = 0; j < pipelines.size(); ++j)
			{
				nPipelineCounter += 1;

				pipelines[j]->Resize(sInOutFrameInfo.nWidth, sInOutFrameInfo.nHeight);
				pipelines[j]->Execute(sPipelineExecuteInfo);
			}
		}

		sInOutFrameInfo.fenceDrawing = sPipelineExecuteInfo.refFence;
	}

	void Renderer::SetDisplayDevice(DisplayDevice* pDisplayDevice) {
		m_pDisplayDevice = pDisplayDevice;
	}

	void Renderer::SetView(View* pView) {
		m_pView = pView;
	}


} // namespace LT