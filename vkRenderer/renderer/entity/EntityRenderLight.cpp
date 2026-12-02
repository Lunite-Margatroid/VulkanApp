#include "vkRendererCommon.h"
#include "EngineCommon.h"
#include "vkContext.h"
#include "EntityRenderLight.hpp"

namespace LT {
	LT::EntityRenderLight::EntityRenderLight(EntityID id)
		: EntityRenderMesh(id)
		, m_color({1.f, 1.f, 1.f})
	{
		SetBackCull(m_eRenderPassFlag, false);
		SetClockwiseFront(m_eRenderPassFlag, false);
		SetLineWidth(m_eRenderPassFlag, 1.f);
		SetBlendEnable(m_eRenderPassFlag, true);
		SetPolygonMode(m_eRenderPassFlag, vk::PolygonMode::eFill);
		SetDepthTestEnable(m_eRenderPassFlag, true);
	}
	void EntityRenderLight::SetColor(RGB_32 color)
	{
		m_sModelNormalMat.normalMatCol[0].x = color.r;
		m_sModelNormalMat.normalMatCol[1].x = color.g;
		m_sModelNormalMat.normalMatCol[2].x = color.b;
		m_color = color;
	}
	const RGB_32& EntityRenderLight::GetColor() const
	{
		return m_color;
	}
	void EntityRenderLight::SetMaterial(const MaterialRef& refMtl)
	{
		RENDERER_ASSERT(MaterialManager::GetMaterial(refMtl.GetID())->GetMaterialType() == MaterialType::eLightObj, "Only MaterialLightObj can render Light.");
		EntityRenderMesh::SetMaterial(refMtl);
	}
	void EntityRenderLight::SetModuleMat(const float* pMat)
	{
		memcpy(glm::value_ptr(m_matModel), pMat, sizeof(float) * 16);

		m_sModelNormalMat.modelMat = m_matModel;
	}
} // namespace LT
