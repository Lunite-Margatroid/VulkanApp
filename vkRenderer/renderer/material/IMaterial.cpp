// 材质基类
#include "vkRendererCommon.h"
#include "EngineCommon.h"
#include "IMaterial.hpp"

namespace LT {

	MtlPropDescriptorSets::MtlPropDescriptorSets()
	{
	}

	// 如果不存在任何有效的DescriptorSet 返回false
	MtlPropDescriptorSets::operator bool() const {

		for (const DescriptorSetWrapper& descSet : m_descriptorSets)
		{
			if (descSet)
			{
				return true;
			}
		}

		return false;
	}

	void MtlPropDescriptorSets::Init(const vk::DescriptorSetLayout& layout) {

		for(int i =0; i < m_descriptorSets.size(); i++)
		{
			m_descriptorSets[i].Init(ShaderResourceManager::GetDescriptorPoolForMtlProp(), layout);
		}
	}

	void MtlPropDescriptorSets::Release() {
		vk::Device& device = vkContext::GetVkDevice();
		for (auto& descriptorSet : m_descriptorSets)
		{
			descriptorSet.Destroy(ShaderResourceManager::GetDescriptorPoolForMtlProp());
		}
	}

	DescriptorSetWrapper& MtlPropDescriptorSets::GetDescriptorSet(FlightFrameIndex nFlightIndex)
	{
		return m_descriptorSets[nFlightIndex];
	}

	IMaterial::IMaterial(MaterialID nID, MaterialType eType)
		:m_nID(nID)
		, m_eMtlType(eType)
		, m_nMtlFlag(0)
	{
		//m_mapSlots[BindingInfo(MTL_TRANS_BUFFER_BINDING_INDEX, ShaderStage::eVertexShader, ShaderResSpace::eTransBuffer)] = MaterialSlot(vk::DescriptorType::eUniformBuffer, -1);
	}

	IMaterial::~IMaterial()
	{}

	//EngineResult IMaterial::SetSlotSrc(const BindingInfo& sBindingInfo, int64_t nSrcID)
	//{
	//	auto iter = m_mapSlots.find(sBindingInfo);
	//	if (iter != m_mapSlots.end())
	//	{
	//		iter->second.nSrcID = nSrcID;
	//		return EngineResult::eSuccess;
	//	}
	//	return EngineResult::eFailed;
	//}

	//EngineResult IMaterial::SetTransBuffer(ConstBufferHandle nHandle)
	//{
	//	m_mapSlots[BindingInfo(MTL_TRANS_BUFFER_BINDING_INDEX, ShaderStage::eVertexShader, ShaderResSpace::eTransBuffer)] = MaterialSlot(vk::DescriptorType::eUniformBuffer, nHandle);
	//	return EngineResult::eSuccess;
	//}
	//EngineResult IMaterial::SetLightBuffer(ConstBufferHandle nHandle)
	//{
	//	m_mapSlots[BindingInfo(LIGHT_UNIFORM_BUFFER_BINDING_INDEX, ShaderStage::eFragmentShader, ShaderResSpace::eLightUniformBuffer)] = MaterialSlot(vk::DescriptorType::eUniformBuffer, nHandle);
	//	return EngineResult::eSuccess;
	//}
} // namespace