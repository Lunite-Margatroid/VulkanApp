// 材质Shader资源管理器
#include "vkRendererCommon.h"
#include "EngineCommon.h"
#include "BufferManager.h"
#include "ImageManager.h"
#include "SamplerManager.h"
#include "ShaderResourceManager.hpp"

namespace LT {
	ShaderResourceManager* ShaderResourceManager::s_pInstance = nullptr;

	ShaderResourceManager::BufferWithCounter::BufferWithCounter()
		: nBufferID(INVALID_BUFFER_ID)
		, bDirt(false)
	{}

	ShaderResourceManager::BufferWithCounter::BufferWithCounter(BufferID bufferID, bool dirt)
		: nBufferID(bufferID)
		, bDirt(dirt)
	{}

	ShaderResourceManager::ConstBufferPool::ConstBufferPool(size_t nSizePerBlock)
		: m_nSizePerBlock(nSizePerBlock)
		, m_nSizePerBlockAligned(util::AlignUp(nSizePerBlock, CONST_BUFFER_OFFSET_ALIGNMENT))
	{
	}

	ShaderResourceManager::ConstBufferPool::~ConstBufferPool()
	{
		for (BufferWithCounter& buffer : m_buffers) {
			if (buffer.flagRef.any())
			{
				LOG_ERROR("The Buffer is being used.");
			}
			BufferManager::DeleteBuffer(buffer.nBufferID);
		}
	}

	ShaderResourceManager::BufferWithCounter& ShaderResourceManager::ConstBufferPool::GetBuffer(BufferID nID)
	{
		for (BufferWithCounter& buffer : m_buffers)
		{
			if (buffer.nBufferID == nID)
			{
				return buffer;
			}
		}
		RENDERER_ASSERT(false, "The Buffer is not belong to this Pool.");
		return m_buffers.front();
	}

	BufferBinding ShaderResourceManager::ConstBufferPool::AllocateBuffer() {
		BufferBinding binding;
		binding.nSize = m_nSizePerBlock;
		bool bNeedAllocate = true;
		for (BufferWithCounter& buffer : m_buffers)
		{
			if (!buffer.flagRef.all()) {
				bNeedAllocate = false;
				for (size_t i = 0; i < buffer.flagRef.size(); ++i)
				{
					if (!buffer.flagRef.test(i))
					{
						binding.nBufferID = buffer.nBufferID;
						binding.nOffset = i * m_nSizePerBlockAligned;
						buffer.flagRef.set(i);
						buffer.bDirt = true;
						break;
					}
				}
				break;
			}
		}

		if (bNeedAllocate)
		{
			BufferWithCounter buffer(
				BufferManager::CreateConstBuffer(BLOCK_COUNT_PER_BUFFER_HEAP * m_nSizePerBlockAligned, nullptr)->GetBufferID(),
				true
			);

			binding.nBufferID = buffer.nBufferID;
			binding.nOffset = 0;
			buffer.flagRef.set(0);
			buffer.bDirt = true;

			m_buffers.push_back(std::move(buffer));
		}

		return binding;
	}

	void ShaderResourceManager::ConstBufferPool::ReleaseBuffer(const BufferBinding& binding) {

		RENDERER_ASSERT(m_nSizePerBlock == binding.nSize, "unexpected const buffer size.");

		bool bFound = false;
		for (BufferWithCounter& buffer : m_buffers)
		{
			if (buffer.nBufferID == binding.nBufferID) {
				size_t nIndex = binding.nOffset / m_nSizePerBlockAligned;
				RENDERER_ASSERT(buffer.flagRef.test(nIndex), "The Buffer is not used.");
				buffer.flagRef.reset(nIndex);
				bFound = true;
				break;
			}
		}

		if (!bFound)
		{
			LOG_WARNING("%s: Can't find the Buffer.", __FUNCTION__);
		}
	}

	void ShaderResourceManager::ConstBufferPool::UpdateConstBuffer(const BufferBinding& binding, const void* pData, size_t nOffset, size_t nSize)
	{
		BufferWithCounter& buffer = GetBuffer(binding.nBufferID);
		buffer.bDirt = true;

		ConstBuffer* pBuffer = dynamic_cast<ConstBuffer*>(BufferManager::GetBuffer(binding.nBufferID));
		if (pBuffer)
		{
			RENDERER_ASSERT(binding.nSize - nOffset >= nSize, "Out of bounds");
			nOffset = binding.nOffset + nOffset;
			pBuffer->UpdateConstBuffer(pData, nOffset, nSize);
		}
	}

	void ShaderResourceManager::ConstBufferPool::UpdateConstBuffer(const BufferBinding& binding, const void* pData)
	{
		UpdateConstBuffer(binding, pData, 0, m_nSizePerBlock);
	}

	void ShaderResourceManager::ConstBufferPool::UpdateDeviceConstBuffer() {
		for (BufferWithCounter& buffer : m_buffers)
		{
			if (buffer.bDirt)
			{
				ConstBuffer* pBuffer = dynamic_cast<ConstBuffer*>(BufferManager::GetBuffer(buffer.nBufferID));
				if (pBuffer)
				{
					pBuffer->UpdateConstBuffer();
				}
				else
				{
					LOG_ERROR("The Buffer is not Const Buffer.");
				}
				buffer.bDirt = false;
			}
		}
	}

	ShaderResourceManager::ShaderResourceManager()
		: m_nConstBufferHandleCounter(0)
		, m_sVPTransBufferPool(sizeof(VPMatrixBuffer))
		, m_vkDescriptorPool(VK_NULL_HANDLE)
	{
	
	}

	ShaderResourceManager::~ShaderResourceManager()
	{
		vk::Device& device = vkContext::GetVkDevice();


		// Fragment Built-in
		// 0 - GGX LTC Buffer
		ImageManager::DeleteImage(m_nGGXLTCBuffer);


		if(m_vkLightBufferLayout) {
			device.destroyDescriptorSetLayout(m_vkLightBufferLayout);
		}

		m_vecLightManagers.clear();

		if (m_mapHandle.size() > 0) {
			LOG_ERROR("%s, ConstBuffers did not release.", __FUNCTION__);
		}


		for (int i = 0; i < m_arrTransBufferDescriptorSet.size(); ++i)
		{
			if (m_arrTransBufferDescriptorSet[i])
			{
				m_arrTransBufferDescriptorSet[i].Destroy(m_vkDescriptorPool);
			}

			// Fragment Built-in
			if (m_arrFragBuiltInDescriptorSet[i])
			{
				m_arrFragBuiltInDescriptorSet[i].Destroy(m_vkDescriptorPool);
			}
		}



		if (m_vkTransBufferDescriptorSetLayout) {
			device.destroyDescriptorSetLayout(m_vkTransBufferDescriptorSetLayout);
		}

		// Fragment Built-in
		if (m_vkFragBuiltInLayout)
		{
			device.destroyDescriptorSetLayout(m_vkFragBuiltInLayout);
		}

		if (m_vkDescriptorPool)
		{
			device.destroyDescriptorPool(m_vkDescriptorPool);
		}

		if (m_vkMtlPropDescriptorPool)
		{
			device.destroyDescriptorPool(m_vkMtlPropDescriptorPool);
		}

		if (m_vkBuiltInDescriptorPool)
		{
			device.destroyDescriptorPool(m_vkBuiltInDescriptorPool);
		}

	}

	void ShaderResourceManager::Init() {
		if (!s_pInstance)
		{
			s_pInstance = new ShaderResourceManager();
		}
		s_pInstance->InitBuiltInResource();
	}

	void ShaderResourceManager::Release() {
		if (s_pInstance)
		{
			delete s_pInstance;
		}
		s_pInstance = nullptr;
	}

	void ShaderResourceManager::CreateDescriptorPool(const std::map<vk::DescriptorType, uint32_t>& mapDescriptorCount) {
		
		// 材质属性描述符
		{
			// 每个材质 每个FlightFrame有ShaderResSpace::ShaderResSpaceCount个DscriptorSetWrapper 
			// 每个Wrapper有 RENDERER_DESCRIPTOR_SET_COUNT个DescriptorSet
		
			std::vector<vk::DescriptorPoolSize> vecDPS;
			for (const auto& [eType, nCount] : mapDescriptorCount)
			{
				// nCount 每个材质的Descriptor数量
				vk::DescriptorPoolSize dps;
				dps
					.setType(eType)
					.setDescriptorCount(RENDERER_DEFAULT_FLIGHT_FRAME_NUM * nCount * RENDERER_DESCRIPTOR_SET_COUNT)
					;
				vecDPS.push_back(dps);
			}
			
			vk::DescriptorPoolCreateInfo dpci;
			dpci
				.setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
				.setMaxSets(RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT * static_cast<int>(ShaderResSpace::ShaderResSpaceCount) * static_cast<int>(MaterialType::MaterialTypeCount))
				.setPoolSizeCount(vecDPS.size())
				.setPPoolSizes(vecDPS.data())
				;

			GetInstance().m_vkMtlPropDescriptorPool = vkContext::GetVkDevice().createDescriptorPool(dpci);
		}

		// 其他描述符
		{
			uint32_t nMaxSize = 0;

			uint32_t nDescriptorCount = 0;
			// Trans Buffer 
			nDescriptorCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
			// Light Buffer
			nDescriptorCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
			// Trans Buffer 2D
			nDescriptorCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
			
			std::array<vk::DescriptorPoolSize, 2> arrDescriptorPoolSize;


			arrDescriptorPoolSize[0]
				.setType(vk::DescriptorType::eUniformBuffer)
				.setDescriptorCount(nDescriptorCount)
				;
			nMaxSize += nDescriptorCount;

			nDescriptorCount = 0;
			// Log Pass ASCII Text texture
			nDescriptorCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;
			

			arrDescriptorPoolSize[1]
				.setType(vk::DescriptorType::eCombinedImageSampler)
				.setDescriptorCount(nDescriptorCount)
				;
			nMaxSize += nDescriptorCount;

			vk::DescriptorPoolCreateInfo dpci;
			dpci
				.setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
				.setMaxSets(nMaxSize)
				.setPoolSizes(arrDescriptorPoolSize)
				;
			GetInstance().m_vkDescriptorPool = vkContext::GetVkDevice().createDescriptorPool(dpci);
		}
	}

	vk::DescriptorPool ShaderResourceManager::GetDescriptorPool() {
		return GetInstance().m_vkDescriptorPool;
	}

	vk::DescriptorPool ShaderResourceManager::GetMtlPropDescriptorPool() {
		return GetInstance().m_vkMtlPropDescriptorPool;
	}

	std::shared_ptr<LightManager> ShaderResourceManager::CreateLightManager()
	{
		ShaderResourceManager& mgr = ShaderResourceManager::GetInstance();

		mgr.m_vecLightManagers.push_back(std::make_shared<LightManager>(mgr.GetDescriptorPool()));

		return mgr.m_vecLightManagers.back();
	}

	vk::DescriptorSetLayout ShaderResourceManager::GetFragBuiltInLayout()
	{
		ShaderResourceManager& mgr = ShaderResourceManager::GetInstance();
		if (!mgr.m_vkFragBuiltInLayout)
		{
			VK_CONTEXT_DEVICE;

			std::array<vk::DescriptorSetLayoutBinding, 1> bindings = {};
			bindings[0]
				.setBinding(LTC_BUFFER_BINDING_INDEX)
				.setDescriptorCount(1)
				.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
				.setStageFlags(GetShaderStageFlag(LTC_BUFFER_BINDING_SPACE))
				;

			vk::DescriptorSetLayoutCreateInfo dslci = {};
			dslci
				.setBindings(bindings)
				;

			mgr.m_vkFragBuiltInLayout = device.createDescriptorSetLayout(dslci);

		}
		return mgr.m_vkFragBuiltInLayout;
	}

	vk::DescriptorSetLayout ShaderResourceManager::GetVertBuiltInLayout()
	{
		return vk::DescriptorSetLayout(VK_NULL_HANDLE);
	}

	DescriptorSetWrapper& ShaderResourceManager::GetFragBuiltInDescriptorSet(FlightFrameIndex nFlightIndex)
	{
		auto& mgr = GetInstance();
		return mgr.m_arrFragBuiltInDescriptorSet[nFlightIndex];
	}

	ShaderResourceManager& ShaderResourceManager::GetInstance() {
		RENDERER_ASSERT(s_pInstance, "ShaderResourceManager Did not init.");
		return *s_pInstance;
	}

	BufferBinding ShaderResourceManager::GetConstBufferBinding(ConstBufferHandle nHandle) {
		auto& mgr = GetInstance();
		auto iter = mgr.m_mapHandle.find(nHandle);
		if (iter != mgr.m_mapHandle.end())
		{
			return iter->second;
		}
		return BufferBinding{ INVALID_BUFFER_ID, 0, 0 };
	}

	ConstBufferHandle ShaderResourceManager::GenConstBufferHandle() {
		return m_nConstBufferHandleCounter++;
	}

	void ShaderResourceManager::InitBuiltInResource()
	{	
		VK_CONTEXT_DEVICE;

		uint32_t nDescCount = 0;
		// Fragment Built-in GGX LTC Buffer
		nDescCount += RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT;

		std::array<vk::DescriptorPoolSize, 1> dps = {};
		dps[0]
			.setDescriptorCount(RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT)
			.setType(vk::DescriptorType::eCombinedImageSampler)
			;


		vk::DescriptorPoolCreateInfo dpci = {};
		dpci
			.setPoolSizes(dps)
			.setMaxSets(RENDERER_DEFAULT_FLIGHT_FRAME_NUM * RENDERER_DESCRIPTOR_SET_COUNT)
			.setFlags(vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet)
			;
		m_vkBuiltInDescriptorPool = device.createDescriptorPool(dpci);


		// -------------- Fragment Built-in -----------------
		// 0 - GGX LTC Buffer
		{
			std::unique_ptr<uint16_t[]> pGGXLTCBuffer(new uint16_t[LTC_BUFFER_HEIGHT * LTC_BUFFER_WIDTH * 4]);
			std::ifstream inFile("./TestAsset/phong_ltc_128x128.dat", std::ios::binary);
			inFile.read(reinterpret_cast<char*>(pGGXLTCBuffer.get()), LTC_BUFFER_HEIGHT * LTC_BUFFER_WIDTH * 4 * sizeof(uint16_t));
			auto* pImg = ImageManager::CreateImage2DShaderResource(vk::Format::eR16G16B16A16Sfloat, LTC_BUFFER_WIDTH, LTC_BUFFER_HEIGHT);
			pImg->AssignMemory(pGGXLTCBuffer.get(), LTC_BUFFER_HEIGHT * LTC_BUFFER_WIDTH * 4 * sizeof(uint16_t));
			m_nGGXLTCBuffer = pImg->GetImageID();
		}

		vk::SamplerCreateInfo sci = {};
		sci
			.setAddressModeU(vk::SamplerAddressMode::eClampToEdge)
			.setAddressModeV(vk::SamplerAddressMode::eClampToEdge)
			.setAddressModeW(vk::SamplerAddressMode::eClampToEdge)
			.setMagFilter(vk::Filter::eLinear)
			.setMinFilter(vk::Filter::eLinear)
			;

		ImageSampler* pSample = SamplerManager::GetImageSampler(sci);

		vk::DescriptorImageInfo imgInfo = {};
		imgInfo
			.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal)
			.setImageView(ImageManager::GetNativeDeviceImageView(m_nGGXLTCBuffer))
			.setSampler(pSample->GetNativeSampler())
			;
		vk::WriteDescriptorSet wds = {};
		wds
			.setPImageInfo(&imgInfo)
			.setDescriptorCount(1)
			.setDstBinding(LTC_BUFFER_BINDING_INDEX)
			.setDstArrayElement(0)
			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
			;


		for (int i = 0; i < RENDERER_DEFAULT_FLIGHT_FRAME_NUM; ++i)
		{

			std::vector<vk::WriteDescriptorSet> vecFragBuiltInWrite;
			vecFragBuiltInWrite.push_back(wds);

			m_arrFragBuiltInDescriptorSet[i].Init(
				m_vkBuiltInDescriptorPool,
				GetFragBuiltInLayout()
			);

			m_arrFragBuiltInDescriptorSet[i].UpdateAllDescriptorSets(vecFragBuiltInWrite);
		}


	}

	ConstBufferHandle ShaderResourceManager::CreateTransBufferHandle()
	{
		auto& mgr = GetInstance();
		ConstBufferHandle nHandle = mgr.GenConstBufferHandle();
		mgr.m_mapHandle[nHandle] = mgr.m_sVPTransBufferPool.AllocateBuffer();

		return nHandle;
	}

	void ShaderResourceManager::ReleaseTransBufferHandle(ConstBufferHandle nHandle)
	{
		auto& mgr = GetInstance();
		auto iter = mgr.m_mapHandle.find(nHandle);
		if (iter != mgr.m_mapHandle.end())
		{
			mgr.m_sVPTransBufferPool.ReleaseBuffer(iter->second);
			mgr.m_mapHandle.erase(iter);
		}
		else
		{
			LOG_WARNING("invalid const buffer Handle");
		}

	}

	void ShaderResourceManager::UpdateTransBuffer(ConstBufferHandle nHandle, const void* pData)
	{
		auto& mgr = GetInstance();
		auto iter = mgr.m_mapHandle.find(nHandle);
		if (iter != mgr.m_mapHandle.end())
		{
			mgr.m_sVPTransBufferPool.UpdateConstBuffer(iter->second, pData);
		}
		else
		{
			LOG_WARNING("invalid const buffer Handle");
		}
	}

	void ShaderResourceManager::UpdateDeviceTransBuffer()
	{
		auto& mgr = GetInstance();
		mgr.m_sVPTransBufferPool.UpdateDeviceConstBuffer();
	}

	ConstBufferHandle ShaderResourceManager::CreateLightBufferHandle()
	{
		auto& mgr = GetInstance();
		BufferID nBuffer = BufferManager::CreateConstBuffer(sizeof(LightUniformBuffer) * LIGHT_GROUP_MAX_COUNT * LIGHT_MAX_COUNT_PER_GROUP_FORWARD, nullptr)->GetBufferID();
		ConstBufferHandle nHandle = mgr.GenConstBufferHandle();
		mgr.m_mapHandle[nHandle] = BufferBinding{ nBuffer, 0, sizeof(LightUniformBuffer) * LIGHT_GROUP_MAX_COUNT * LIGHT_MAX_COUNT_PER_GROUP_FORWARD };

		return nHandle;
	}

	void ShaderResourceManager::ReleaseLightBufferHandle(ConstBufferHandle nHandle)
	{
		auto& mgr = GetInstance();
		auto iter = mgr.m_mapHandle.find(nHandle);
		if (iter != mgr.m_mapHandle.end())
		{
			BufferManager::DeleteBuffer(iter->second.nBufferID);
			mgr.m_mapHandle.erase(iter);
		}
		else
		{
			LOG_WARNING("invalid light buffer Handle");
		}
	}

	ConstBufferHandle ShaderResourceManager::CreateCommonConstBuffer(size_t nSize, const void* pData)
	{
		auto& mgr = GetInstance();
		BufferID nBuffer = BufferManager::CreateConstBuffer(nSize, pData)->GetBufferID();
		ConstBufferHandle nHandle = mgr.GenConstBufferHandle();
		mgr.m_mapHandle[nHandle] = BufferBinding{ nBuffer, 0, nSize };
		return nHandle;
	}

	void ShaderResourceManager::ReleaseCommonConstBuffer(ConstBufferHandle nHandle)
	{
		auto& mgr = GetInstance();
		auto iter = mgr.m_mapHandle.find(nHandle);
		if (iter != mgr.m_mapHandle.end())
		{
			BufferManager::DeleteBuffer(iter->second.nBufferID);
			mgr.m_mapHandle.erase(iter);
		}
		else
		{
			LOG_WARNING("invalid common const buffer Handle");
		}
	}

	void ShaderResourceManager::UpdateCommonConstBuffer(ConstBufferHandle nHandle, const void* pData)
	{
		auto& mgr = GetInstance();
		auto iter = mgr.m_mapHandle.find(nHandle);
		if (iter != mgr.m_mapHandle.end())
		{
			Buffer* pBuffer = BufferManager::GetBuffer(iter->second.nBufferID);
			if (ConstBuffer* pConstBuffer = dynamic_cast<ConstBuffer*>(pBuffer))
			{
				pConstBuffer->UpdateConstBuffer(pData, iter->second.nOffset, iter->second.nSize);
				pConstBuffer->UpdateConstBuffer();
			}

		}
	}

	vk::DescriptorSetLayout ShaderResourceManager::GetTransBufferDescriptorSetLayout() {

		ShaderResourceManager& mgr = GetInstance();

		if (!mgr.m_vkTransBufferDescriptorSetLayout)
		{
			vk::Device& device = vkContext::GetVkDevice();

			std::array<vk::DescriptorSetLayoutBinding, 1> bindings;
			bindings[0]
				.setBinding(MTL_TRANS_BUFFER_BINDING_INDEX)
				.setDescriptorCount(1)
				.setDescriptorType(vk::DescriptorType::eUniformBuffer)
				.setStageFlags(GetShaderStageFlag(MTL_TRANS_BUFFER_BINDING_SPACE))
				;

			vk::DescriptorSetLayoutCreateInfo dslci = {};
			dslci
				.setBindings(bindings)
				;

			mgr.m_vkTransBufferDescriptorSetLayout = device.createDescriptorSetLayout(dslci);

		}

		return mgr.m_vkTransBufferDescriptorSetLayout;
	}


	// 获取Trans Buffer描述符
	DescriptorSetWrapper& ShaderResourceManager::GetTransBufferDescriptorSet(FlightFrameIndex nFlightIndex) {
		ShaderResourceManager& mgr = GetInstance();

		if (!mgr.m_arrTransBufferDescriptorSet[0])
		{
			for (int i = 0; i < mgr.m_arrTransBufferDescriptorSet.size(); i++)
			{
				mgr.m_arrTransBufferDescriptorSet[i].Init(mgr.m_vkDescriptorPool, GetTransBufferDescriptorSetLayout());
			}
		}

		return mgr.m_arrTransBufferDescriptorSet[nFlightIndex];
	}

	vk::DescriptorSetLayout ShaderResourceManager::GetLightBufferDescriptorSetLayout()
	{
		ShaderResourceManager& mgr = GetInstance();
		if (!mgr.m_vkLightBufferLayout) {
		
			
			std::array<vk::DescriptorSetLayoutBinding, 1> arrLayoutBindings = {};
			// Light Uniform Buffer
			arrLayoutBindings[0]
				.setBinding(LIGHT_UNIFORM_BUFFER_BINDING_INDEX)
				.setDescriptorCount(1)
				.setDescriptorType(vk::DescriptorType::eUniformBuffer)
				.setStageFlags(LIGHT_UNIFORM_BUFFER_STAGE_FLAG)
				;
			vk::DescriptorSetLayoutCreateInfo dslci = {};
			dslci
				.setBindingCount(1)
				.setBindings(arrLayoutBindings)
				;

			mgr.m_vkLightBufferLayout = vkContext::GetVkDevice().createDescriptorSetLayout(dslci);
		}


		return mgr.m_vkLightBufferLayout;
	}

	void ShaderResourceManager::UpdateDeviceMtlPropBuffer() {
		auto& mgr = GetInstance();
		for (auto& [eMaterialType, pool] : mgr.m_mapBuffers) {
			pool.UpdateDeviceConstBuffer();
		}
	}




} // namespace LT