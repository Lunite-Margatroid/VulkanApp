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

		m_refRectangleMesh = MeshManager::CreatePlane(2.f);
		m_refSphereMesh = MeshManager::CreateSphere(1.f, 16, 8);

		m_pRectVertex = BufferManager::GetBuffer<VertexBuffer>(m_refRectangleMesh->GetVertexBufferDeviceID());
		m_pRectIndex = BufferManager::GetBuffer<IndexBuffer>(m_refRectangleMesh->GetIndexBufferDeviceID());

		m_pSphereVertex = BufferManager::GetBuffer<VertexBuffer>(m_refSphereMesh->GetVertexBufferDeviceID());
		m_pSphereIndex = BufferManager::GetBuffer<IndexBuffer>(m_refSphereMesh->GetIndexBufferDeviceID());

		EntityRef tempEntity = EntityManager::CreateEntityRenderLight();
		RenderPassFlag nLgihtObjFlag = reinterpret_cast<EntityRenderLight*>(EntityManager::GetEntity(tempEntity.GetID()))->GetRenderPassFlag();

		m_nLightObjFlag = (m_refRectangleMesh.GetPtr()->GetRenderPassFlag() & VERTEX_CHANNEL_FLAG_MASK) | (nLgihtObjFlag & (~VERTEX_CHANNEL_FLAG_MASK));
		SetPrimitiveTopology(m_nLightObjFlag, vk::PrimitiveTopology::eTriangleList);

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
		
		// 更新DescritporSet
		// 更新3D Rendering Per-Frame Resource
		{
			BufferID n3DViewTransBufferID = m_pRenderView->GetViewTransBufferID(nFlightFrameIndex);

			std::array<vk::WriteDescriptorSet, 2> writes = {};
			std::array<vk::DescriptorBufferInfo, 2> arrayBufferInfo = {};
			arrayBufferInfo[0]
				.setBuffer(BufferManager::GetNativeDeviceBuffer(n3DViewTransBufferID))
				.setOffset(0)
				.setRange(vk::DeviceSize{sizeof(VPMatrixBuffer)})
				;

			writes[0]
				.setBufferInfo(arrayBufferInfo[0])
				.setDescriptorCount(1)
				.setDstBinding(VIEW_TRANS_BUFFER_BINDING_INDEX)
				.setDstArrayElement(0)
				.setDescriptorType(vk::DescriptorType::eUniformBuffer)
				;

			arrayBufferInfo[1]
				.setBuffer(BufferManager::GetNativeDeviceBuffer(m_sLightBufferManager.GetBufferID()))
				.setOffset(0)
				.setRange(m_sLightBufferManager.GetLightBufferSize())
				;

			writes[1]
				.setBufferInfo(arrayBufferInfo[1])
				.setDescriptorCount(1)
				.setDstBinding(LIGHT_BUFFER_BINDING_INDEX)
				.setDstArrayElement(0)
				.setDescriptorType(vk::DescriptorType::eUniformBuffer)
				;

			DescriptorSetWrapper& descriptorSetForFrame = ShaderResourceManager::GetCommon3DFrameResSet(nFlightFrameIndex);
			descriptorSetForFrame.UpdateAllDescriptorSets(writes);
		}
		// 更新2D Rendering Per-Frame Resource
		{
			float fWidth = static_cast<float>(sInOutFrameInfo.nWidth);
			float fHeight = static_cast<float>(sInOutFrameInfo.nHeight);
			float fAspect = fWidth / fHeight;
			m_camera2D.SetWidth(static_cast<float>(fWidth));
			m_camera2D.SetAspect(fAspect);
			m_camera2D.SetPosition(glm::vec2(fWidth / 2, fHeight / 2));

			m_renderView2D.SetOffset(-m_camera2D.GetPosition());
			m_renderView2D.SetVPMat(m_camera2D.GetVPMat());

			std::array<vk::WriteDescriptorSet, 1> writes = {};
			vk::DescriptorBufferInfo dbi = {};
			dbi
				.setBuffer(BufferManager::GetNativeDeviceBuffer(m_renderView2D.GetViewTransBufferID(nFlightFrameIndex)))
				.setOffset(0)
				.setRange(sizeof(VPMatrixBuffer2D))
				;
			writes[0]
				.setBufferInfo(dbi)
				.setDstArrayElement(0)
				.setDescriptorCount(1)
				.setDstBinding(VIEW_TRANS_BUFFER_BINDING_INDEX)
				.setDescriptorType(vk::DescriptorType::eUniformBuffer)
				;
			DescriptorSetWrapper& descriptorSet = ShaderResourceManager::GetCommon2DFrameResSet(nFlightFrameIndex);
			descriptorSet.UpdateDescriptorSets(writes);

		}

		// 收集RenderEntity
		m_pView->GetRenderEntityAndLight(sInOutFrameInfo.vecEntityRender, sInOutFrameInfo.vecLightBuffer, sInOutFrameInfo.bLightDirty);
		sInOutFrameInfo.pRenderView = m_pRenderView.get();

		// 收集灯光渲染对象

		uint32_t nLightEntityCount = m_vecLightEntity.size();
		if(sInOutFrameInfo.bLightDirty)
		{
			m_vecLightEntity.clear();
			nLightEntityCount = 0;
			for (auto& [sLightBuffer, bitLightGroup] : sInOutFrameInfo.vecLightBuffer) {
				if (sLightBuffer.nLightType == LightType::eLightSphere || sLightBuffer.nLightType == LightType::eLightRect)
				{
					glm::mat4 matTrans(1.f);
					if (m_vecLight.size() < ++nLightEntityCount)
					{
						m_vecLight.push_back(EntityManager::CreateEntityRenderLight());
					}
#ifdef _DEBUG
					EntityRenderLight* pEntityLight = dynamic_cast<EntityRenderLight*>(m_vecLight[nLightEntityCount - 1].GetPtr());
#else
					EntityRenderLight* pEntityLight = reinterpret_cast<EntityRenderLight*>(m_vecLight[nLightEntityCount - 1].GetPtr());
#endif
					if (sLightBuffer.nLightType == LightType::eLightSphere) {
						pEntityLight->SetMesh(m_refSphereMesh);

						matTrans = glm::translate(
							glm::scale(matTrans, glm::vec3(sLightBuffer.radius)),
							glm::vec3( sLightBuffer.position[0], sLightBuffer.position[1], sLightBuffer.position[2]));
					}
					else if (sLightBuffer.nLightType == LightType::eLightRect) {
						pEntityLight->SetMesh(m_refRectangleMesh);
						matTrans =
							glm::eulerAngleZYX(sLightBuffer.direction[2], sLightBuffer.direction[1], sLightBuffer.direction[0])
							* glm::scale(matTrans, glm::vec3(sLightBuffer.rectU, 1.f, sLightBuffer.rectV));

						matTrans = glm::translate(glm::identity<glm::mat4>(), glm::vec3(sLightBuffer.position[0], sLightBuffer.position[1], sLightBuffer.position[2]))
							* matTrans;

					}
					pEntityLight->SetMaterial(m_refMaterialLightObj);
					pEntityLight->SetRenderPassFlag(m_nLightObjFlag);
					pEntityLight->SetModuleMat(glm::value_ptr(matTrans));
					pEntityLight->SetColor({sLightBuffer.color[0], sLightBuffer.color[1],sLightBuffer.color[2] });
					m_vecLightEntity.push_back(pEntityLight);
				}
			}
		}
		for(int i =0;i < nLightEntityCount;++i)
		{
			sInOutFrameInfo.vecEntityRender.push_back(m_vecLightEntity[i]);
		}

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