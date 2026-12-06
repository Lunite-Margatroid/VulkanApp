#pragma once

#include "Pipeline.hpp"


namespace LT {
	class View;
	class DisplayDevice;
	class Node;

	constexpr uint32_t RENDERER_SEMPHORE_COUNT = 2u;

	class Renderer {
	private:
		// 由当前实例管理
		std::unique_ptr<RenderViewSingleCamera> m_pRenderView;

		DisplayDevice* m_pDisplayDevice;
		View* m_pView;

		// 球形光使用的mesh
		MeshRef m_refSphereMesh;
		VertexBuffer* m_pSphereVertex;
		IndexBuffer* m_pSphereIndex;
		// 矩形光使用的mesh
		MeshRef m_refRectangleMesh;
		VertexBuffer* m_pRectVertex;
		IndexBuffer* m_pRectIndex;
		// 灯光渲染对象
		std::vector<EntityRef> m_vecLight;
		// Light Render on fly
		std::vector<EntityRender*> m_vecLightEntity;

		RenderPassFlag m_nLightObjFlag;
		

		// 灯光材质
		MaterialRef m_refMaterialLightObj;
	public:
		Renderer();
		~Renderer();

		void SetView(View* pView);
		void SetDisplayDevice(DisplayDevice* pDisplayDevice);

		void SetViewMat(const glm::mat4& matView);
		void SetProjectionMat(const glm::mat4& matProjection);
		void SetCameraPos(const glm::vec4& vec4CameraPos);

		void DrawFrame(FrameInfo& sInOutFrameInfo);
	};
} // namespace LT