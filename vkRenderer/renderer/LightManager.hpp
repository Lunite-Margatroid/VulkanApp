#pragma once
#include "Buffer.h"
#include "DescriptorSetWrapper.hpp"

namespace LT {
	// 不是一个单例
	// ShaderResourceManager和Pipeline使用
	class LightManager
	{
		friend class ShaderResourceManager;
	private:
		BufferID m_nLightBuffer;

		std::array<LightUniformBuffer, LIGHT_GROUP_MAX_COUNT * LIGHT_MAX_COUNT_PER_GROUP_FORWARD> m_arrLightBuffer;

		std::array<uint32_t, LIGHT_GROUP_MAX_COUNT> m_arrLightCount;

	public:
		void ClearLightBuffer();

		void PushLight(const std::bitset<LIGHT_GROUP_MAX_COUNT>& bitLightGroupFlag, const LightUniformBuffer& sLightBuffer);

		void UpdateBufferToDevice();

		LightManager();

		BufferID GetBufferID() const;

		size_t GetLightBufferSize() const;

		~LightManager();
	};
} // namespace