// 点光源节点

#include "vkRendererCommon.h"
#include "EngineCommon.h"
#include "NodePointLight.hpp"

namespace LT {
	NodePointLight::NodePointLight(NodeID id)
		: NodeLight(id)
	{
	}

	void NodePointLight::FillLightUniformBuffer(LightUniformBuffer* pOutBuffer) {
		FillLightCommon(pOutBuffer, LightType::eLightPoint);
		FillLightPosition(pOutBuffer);
		pOutBuffer->attenuation0 = m_fRange;
	}
} // namespace LT
