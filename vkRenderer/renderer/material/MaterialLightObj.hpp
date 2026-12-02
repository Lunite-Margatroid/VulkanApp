// 渲染灯光的材质
#pragma once
#include "BaseMaterial.hpp"


namespace LT {
	class MaterialLightObj : public BaseMaterial<MaterialLightObj, MaterialType::eLightObj> {
		friend class MaterialManager;
	protected:
		MaterialLightObj(MaterialID id);
		~MaterialLightObj() = default;

	};

	using MaterialLightObjBase = BaseMaterial<MaterialLightObj, MaterialType::eLightObj>;

} // namespace LT