#include "vkRendererCommon.h"
#include "EngineCommon.h"
#include "BufferManager.h"
#include "LightManager.hpp"
#include "vkContext.h"

#include "ShaderResourceManager.hpp"

namespace LT {

	LightManager::LightManager()
	{
		m_nLightBuffer = BufferManager::CreateConstBuffer(sizeof(m_arrLightBuffer), m_arrLightBuffer.data())->GetBufferID();
		ClearLightBuffer();
	}

	void LightManager::ClearLightBuffer()
	{
		for (int i = 0; i < LIGHT_GROUP_MAX_COUNT * LIGHT_MAX_COUNT_PER_GROUP_FORWARD; i++)
		{
			m_arrLightBuffer[i].nLightType = LightType::eNone;
		}

		UpdateBufferToDevice();

		m_arrLightCount.fill(0);
	}

	void LightManager::PushLight(const std::bitset<LIGHT_GROUP_MAX_COUNT>& bitLightGroupFlag, const LightUniformBuffer& sLightBuffer)
	{
		for (uint32_t i = 0; i < LIGHT_GROUP_MAX_COUNT; i++)
		{
			if (bitLightGroupFlag.test(i) && m_arrLightCount[i] < LIGHT_MAX_COUNT_PER_GROUP_FORWARD) {
				m_arrLightBuffer[i * LIGHT_MAX_COUNT_PER_GROUP_FORWARD + m_arrLightCount[i]] = sLightBuffer;
				m_arrLightCount[i] += 1;
			}
		}
	}

	void LightManager::UpdateBufferToDevice()
	{
		ConstBuffer* pConstBuffer = dynamic_cast<ConstBuffer*>(BufferManager::GetBuffer(m_nLightBuffer));
		pConstBuffer->UpdateConstBuffer(m_arrLightBuffer.data(), 0, sizeof(m_arrLightBuffer));
		pConstBuffer->UpdateConstBuffer();
	}

	LightManager::~LightManager()
	{
		BufferManager::DeleteBuffer(m_nLightBuffer);
	}

	BufferID LightManager::GetBufferID() const {
		return m_nLightBuffer;
	}
	size_t LightManager::GetLightBufferSize() const
	{
		return sizeof(m_arrLightBuffer);
	}
} // namespace