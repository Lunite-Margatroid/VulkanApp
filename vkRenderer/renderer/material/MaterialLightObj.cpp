// 渲染灯光的材质
#include "vkRendererCommon.h"
#include "EngineCommon.h"
#include "vkContext.h"
#include "MaterialLightObj.hpp"


namespace LT
{
	MaterialLightObj::MaterialLightObj(MaterialID id)
		: MaterialLightObjBase(id)
	{
		RegisterStage(RenderStageType::eOpaqueForward);
		// 不计算灯光
		SetLighting(m_nMtlFlag, false);
	}

	void MaterialLightObjBase::InitShaderModule(GraphicPass* pPass) {
		pPass->AddShaderModule("MaterialLightObjProp", GenMtlPropShaderModule(pPass->GetRenderPassFlag()), std::vector<std::string>());
		pPass->AddShaderModule("FragmentShaderLightObj", { "MaterialLightObjProp" });
		pPass->AddShaderModule("VertexShaderLightObj", std::vector<std::string>());
	}

	void BaseMaterial<MaterialLightObj, MaterialType::eLightObj>::RegisterMaterialProp() {
	}
}
