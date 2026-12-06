#pragma once
#include "EntityRenderMesh.hpp"

namespace LT {
	class EntityRenderLight : public EntityRenderMesh{
	private:
		RGB_32 m_color;

	public:
		EntityRenderLight(EntityID id);
		~EntityRenderLight() = default;

		void SetColor(RGB_32 color);
		const RGB_32& GetColor() const;
	

		void SetMaterial(const MaterialRef& refMtl) override;

		// 灯光渲染不需要NormalMat
		// NormalMat的部分用来存颜色
		void SetModuleMat(const float* pMat) override;
	};

} // namespace LT