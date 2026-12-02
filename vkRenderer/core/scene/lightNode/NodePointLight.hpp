// 点光源节点

#pragma once

#include "NodeLight.hpp"

namespace LT {
	// 点光源 从所在位置向所有方向均匀发光 光照强度随距离衰减
	class NodePointLight : public NodeLight {
		friend class SceneManager;

	protected:

		NodePointLight(NodeID id);
		virtual ~NodePointLight() = default;

	public:

		virtual LightType GetLightType() const override { return LightType::eLightPoint; }
		virtual NodeType GetNodeType() const override { return NodeType::eNodePointLight; }
		virtual void FillLightUniformBuffer(LightUniformBuffer* pOutBuffer) override;
	};
} // namespace LT
