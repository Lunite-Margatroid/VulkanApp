// 材质模板基类
// 提供材质属性注册/属性内存布局/描述符集/RenderPass管理等通用实现
#pragma once
#include "IMaterial.hpp"

#include "PipelineShade.hpp"
#include "ShaderResourceManager.hpp"

namespace LT {
	template<typename DerivedMaterial, MaterialType eTypeMaterial>
	class BaseMaterial : public IMaterial
	{
		friend class MaterialManager;
	protected:

		using TBaseMaterial = BaseMaterial<DerivedMaterial, eTypeMaterial>;

		std::array<BufferID, RENDERER_DEFAULT_FLIGHT_FRAME_NUM> m_arrPropBufferID;
		// 暂存材质属性的buffer
		// TODO: 优化掉
		std::unique_ptr<uint8_t[]> m_pTempBuffer;

		// 纹理属性的绑定信息
		std::map<MtlProp, ImageID> m_mapTexProp;

		BaseMaterial(MaterialID nID) :IMaterial(nID, eTypeMaterial)
		{
			m_pTempBuffer.reset(nullptr);
			m_arrPropBufferID.fill(INVALID_BUFFER_ID);
			if (GetPropBufferSize() > 0)
			{
				//m_nPropBufferHandle = ShaderResourceManager::CreateMtlPropBufferHandle<TBaseMaterial>();
				for (BufferID& id : m_arrPropBufferID)
				{
					id = BufferManager::CreateConstBuffer(GetPropBufferSize(), nullptr)->GetBufferID();
				}
				m_pTempBuffer = std::make_unique<uint8_t[]>(GetPropBufferSize());
			}

			for (const auto& [eProp, nBindingIndex] : s_setImage)
			{
				m_mapTexProp[eProp] = INVALID_IMAGE_ID;
			}

			// Mtl Prop Buffer
			//m_mapSlots[BindingInfo(MTL_PROP_BINDING_INDEX, MTL_PROP_BINDING_SPACE, ShaderResSpace::eMtlProp)] = MaterialSlot(vk::DescriptorType::eUniformBuffer, static_cast<int64_t>(m_nPropBufferHandle));
			// Mtl Prop tex
			//for (const auto& [eProp, nBinding] : s_setImage) {
			//	m_mapSlots[BindingInfo(nBinding, MTL_TEX_BINDING_SPACE, ShaderResSpace::eMtlProp)] = MaterialSlot(vk::DescriptorType::eCombinedImageSampler, INVALID_IMAGE_ID);
			//}
		}

		~BaseMaterial() {
			//ShaderResourceManager::ReleaseMtlPropBufferHandle<TBaseMaterial>(m_nPropBufferHandle);
			for (BufferID& id : m_arrPropBufferID)
			{
				BufferManager::DeleteBuffer(id);
				id = INVALID_BUFFER_ID;
			}
			
		}

		void RegisterStage(RenderStageType eStage) override
		{
			if (s_mapRenderPasses.find(eStage) == s_mapRenderPasses.end())
			{
				s_mapRenderPasses[eStage] = _RenderPassMap();
			}
		}

		//void UpdateMtlResource(RenderStageType eStage, RenderPassFlag nFlag) override
		//{
		//	GraphicPass* pRenderPass = dynamic_cast<GraphicPass*>(GetRenderPass(eStage, nFlag));
		//	if (pRenderPass) {
		//		for (const auto& [bindingInfo, mtlSlot] : m_mapSlots)
		//		{
		//			if (mtlSlot.nSrcID >= 0)
		//			{
		//				switch (mtlSlot.eDescType)
		//				{
		//				case vk::DescriptorType::eUniformBuffer:
		//					pRenderPass->BindConstBuffer(mtlSlot.nSrcID, bindingInfo.eSpace, bindingInfo.nIndex);
		//					break;
		//				case vk::DescriptorType::eCombinedImageSampler:
		//					pRenderPass->BindImage2D(mtlSlot.nSrcID, bindingInfo.eSpace, bindingInfo.nIndex);
		//					break;
		//				default:
		//					break;
		//				};
		//			}
		//		}
		//	}
		//}

	public:
		EngineResult SetMtlProp(MtlProp eProp, const MtlPropVar& value) override {
			MtlPropDataType eDataType = GetMtlPropDataType(eProp);
			// 纹理类型的属性
			if (eDataType >= MtlPropDataType::eImage && eDataType < MtlPropDataType::MtlPropDataTypeCount)
			{
				auto iter = s_setImage.find(eProp);
				if (iter == s_setImage.end())
				{
					return EngineResult::eInvalidParam;
				}
				ImageID nImageID = std::get<ImageID>(value);

				//m_mapSlots[BindingInfo(iter->second, MTL_TEX_BINDING_SPACE, ShaderResSpace::eMtlProp)] = MaterialSlot(vk::DescriptorType::eCombinedImageSampler, nImageID);

				// 更新flag
				SetMtlPropTex(m_nMtlFlag, MtlPropEnum2TexIndex(eProp), nImageID != INVALID_IMAGE_ID);

				m_mapTexProp[eProp] = nImageID;

			}
			else
			{
				auto iter = s_mapMtlPropDataLayout.find(eProp);
				if (iter == s_mapMtlPropDataLayout.end())
				{
					return EngineResult::eInvalidParam;
				}

				// 变量类型的属性
				//ShaderResourceManager::UpdateMtlPropBuffer<TBaseMaterial>(m_nPropBufferHandle, &value, s_mapMtlPropDataLayout[eProp], SizeOf(eProp));
				// 写入暂存缓冲
				const void* pPropData = GetPropValuePtr(eProp, value);
				if (pPropData)
				{
					memcpy(m_pTempBuffer.get() + iter->second, pPropData, SizeOf(eProp));
				}
				else
				{
					LOG_ERROR("%s. Prop Data Error", __FUNCTION__);
				}

			}
			return EngineResult::eSuccess;
		}

		GraphicPass* GetRenderPass(RenderStageType eStage, RenderPassFlag flag) {
			GraphicPass* pPass = nullptr;

			auto iterPasses = s_mapRenderPasses.find(eStage);
			if (iterPasses == s_mapRenderPasses.end())
			{
				return nullptr;
			}
			auto& mapPass = iterPasses->second;

			RenderPassFlag nFlag = static_cast<uint64_t>(flag) & (~MTL_PROP_TEX_MASK) | static_cast<uint64_t>(m_nMtlFlag) & MTL_PROP_TEX_MASK;
			nFlag = nFlag | m_nMtlFlag & static_cast<uint64_t>(RenderPassFlagBits::eLighting);
			bool bLighting = m_nMtlFlag & static_cast<uint64_t>(RenderPassFlagBits::eLighting);

			auto iterPass = mapPass.find(nFlag);
			if (iterPass == mapPass.end())
			{
				pPass = new GraphicPass();
				pPass->SetRenderPassFlag(nFlag);
				// 注册的属性列表用于生成MTL_PROP_宏
				pPass->SetMtlProps(s_vecMtlPropDataLayout);

				InitShaderModule(pPass);

				std::vector<vk::DescriptorSetLayout> vecSetLayout = GetContextDescriptorSetLayout(eStage);

				//跟 enum ShaderResSpace 的顺序保持一致
				//	eTransBuffer = 0,
				//	eMtlProp = 1,

				//// 0 Trans Buffer
				//auto vkTransBufferSetLayout = ShaderResourceManager::GetTransBufferDescriptorSetLayout();
				//vecSetLayout.push_back(vkTransBufferSetLayout);
				//// 1 Mtl Prop
				//auto vkMtlPropDescSet = GetMtlPropDescriptorSetLayout();
				//vecSetLayout.push_back(vkMtlPropDescSet);
				//// 2 Light Uniform Buffer
				//if (bLighting)
				//{
				//	vecSetLayout.push_back(ShaderResourceManager::GetLightBufferDescriptorSetLayout());
				//	vecSetLayout.push_back(ShaderResourceManager::GetFragBuiltInLayout());
				//}

				if (!pPass->Init(vecSetLayout))
				{
					delete pPass;
					pPass = nullptr;
				}

				mapPass[nFlag] = pPass;
			}
			else
			{
				pPass = reinterpret_cast<GraphicPass*>(iterPass->second);
			}

			return pPass;
		}

		void BindShaderResource(const MaterialBindInfo& sMtlBindInfo) override{
			GraphicPass* pPass = GetRenderPass(sMtlBindInfo.eStage, sMtlBindInfo.nFlag);
			FlightFrameIndex nFlightFrameIndex = sMtlBindInfo.nFlightIndex;
			bool bLighting = m_nMtlFlag & static_cast<uint64_t>(RenderPassFlagBits::eLighting);
			//BindShaderResource(sMtlBindInfo);
			if (pPass) {
				std::vector<DescriptorSetWrapper*> vecDescriptors = GetContextDescriptorSet(sMtlBindInfo.eStage, nFlightFrameIndex);

				if (bLighting && sMtlBindInfo.pPipeline)
				{
					//vecDescriptors.push_back(sMtlBindInfo.pPipeline->GetLightBufferDescriptorSet());
				}
				pPass->SetDescriptorSets(vecDescriptors);
				if (bLighting)
				{
					//pPass->SetDescriptorSet(&ShaderResourceManager::GetFragBuiltInDescriptorSet(nFlightFrameIndex), static_cast<uint32_t>(ShaderResSpace::eFragmentBuiltIn));
				}

				// 更新材质属性缓冲到Device
				ConstBuffer* pBuffer = BufferManager::GetBuffer<ConstBuffer>(m_arrPropBufferID[nFlightFrameIndex]);
				if (pBuffer)
				{
					pBuffer->UpdateConstBuffer(m_pTempBuffer.get(), 0, GetPropBufferSize());
					pBuffer->UpdateConstBuffer();
				}
				// 更新DescritporSet
				DescriptorSetWrapper& mtlPropDescSet = s_sDescriptorSets.GetDescriptorSet(nFlightFrameIndex);

				std::vector<vk::WriteDescriptorSet> writes;
				if (GetPropBufferSize() > 0)
				{
					// 绑定prop buffer
					vk::DescriptorBufferInfo bufferInfo = {};
					bufferInfo
						.setBuffer(BufferManager::GetNativeDeviceBuffer(m_arrPropBufferID[nFlightFrameIndex]))
						.setOffset(0)
						.setRange(GetPropBufferSize())
						;

					vk::WriteDescriptorSet write = {};
					write
						.setBufferInfo(bufferInfo)
						.setDescriptorCount(1)
						.setDescriptorType(vk::DescriptorType::eUniformBuffer)
						.setDstArrayElement(0)
						.setDstBinding(MTL_PROP_BUFFER_BINDIND_INDEX)
						;
					writes.push_back(std::move(write));
				}

				// 绑定Image
				for (const auto& [eProp, nImageID] : m_mapTexProp)
				{
					if (nImageID == INVALID_IMAGE_ID)
						continue;
					
					uint32_t nBindingIndex = s_setImage[eProp];
					vk::DescriptorImageInfo imageInfo = {};
					imageInfo
						.setImageView(ImageManager::GetNativeDeviceImageView(nImageID))
						.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal)
						.setSampler(SamplerManager::GetDefaultImageSampler()->GetNativeSampler())
						;
					vk::WriteDescriptorSet write = {};
					write
						.setImageInfo(imageInfo)
						.setDescriptorCount(1)
						.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
						.setDstArrayElement(0)
						.setDstBinding(nBindingIndex)
						;
					writes.push_back(std::move(write));

				}
				mtlPropDescSet.UpdateDescriptorSets(writes);


				//for (auto& [bindings, mtlSlot] : m_mapSlots) {

				//	int32_t nSetIndex = 0;
				//	switch (bindings.eResSpace)
				//	{
				//		case ShaderResSpace::eTransBuffer:
				//		{
				//			nSetIndex = 0;
				//			break;
				//		}
				//		case ShaderResSpace::eMtlProp:
				//		{
				//			nSetIndex = 1;
				//			break;
				//		}
				//		// 前向渲染的灯光
				//		case ShaderResSpace::eLightUniformBuffer: {
				//			nSetIndex = 2;
				//			break;
				//		}
				//		default:
				//			break;
				//	}

				//	switch (mtlSlot.eDescType) {
				//		case vk::DescriptorType::eUniformBuffer:
				//		{
				//			pPass->BindConstBuffer(mtlSlot.nSrcID, bindings.nIndex, nSetIndex, bindings.eSpace);
				//		}
				//		break;
				//		case vk::DescriptorType::eCombinedImageSampler:
				//		{
				//			pPass->BindImage(mtlSlot.nSrcID, bindings.nIndex, nSetIndex, bindings.eSpace);
				//		}
				//		break;
				//		default:
				//			break;
				//	}
				//}
				//pPass->UpdateDescriptorSet();
			}

			return;
		}

		RenderPass* Bind(const MaterialBindInfo& sMtlBindInfo) override
		{
			GraphicPass* pPass = nullptr;
			pPass = GetRenderPass(sMtlBindInfo.eStage, sMtlBindInfo.nFlag);

			//auto iterPasses = s_mapRenderPasses.find(sMtlBindInfo.eStage);
			//if (iterPasses == s_mapRenderPasses.end())
			//{
			//	return nullptr;
			//}
			//auto& mapPass = iterPasses->second;

			//RenderPassFlag nFlag = static_cast<uint64_t>(sMtlBindInfo.nFlag) & (~MTL_PROP_TEX_MASK) | static_cast<uint64_t>(m_nMtlFlag) & MTL_PROP_TEX_MASK;
			//nFlag = nFlag | m_nMtlFlag & static_cast<uint64_t>(RenderPassFlagBits::eLighting);
			//bool bLighting = m_nMtlFlag & static_cast<uint64_t>(RenderPassFlagBits::eLighting);



			//auto iterPass = mapPass.find(nFlag);
			//if (iterPass == mapPass.end())
			//{
			//	pPass = new GraphicPass();
			//	pPass->SetRenderPassFlag(nFlag);
			//	// 注册的属性列表用于生成MTL_PROP_宏
			//	pPass->SetMtlProps(s_vecMtlPropDataLayout);

			//	InitShaderModule(pPass);

			//	std::vector<vk::DescriptorSetLayout> vecSetLayout;

			//	//跟 enum ShaderResSpace 的顺序保持一致
			//	//	eTransBuffer = 0,
			//	//	eMtlProp = 1,

			//	// 0 Trans Buffer
			//	auto vkTransBufferSetLayout = ShaderResourceManager::GetTransBufferDescriptorSetLayout();
			//	vecSetLayout.push_back(vkTransBufferSetLayout);
			//	// 1 Mtl Prop
			//	auto vkMtlPropDescSet = GetMtlPropDescriptorSetLayout();
			//	vecSetLayout.push_back(vkMtlPropDescSet);
			//	// 2 Light Uniform Buffer
			//	if (bLighting)
			//	{
			//		vecSetLayout.push_back(ShaderResourceManager::GetLightBufferDescriptorSetLayout());
			//		vecSetLayout.push_back(ShaderResourceManager::GetFragBuiltInLayout());
			//	}

			//	if (!pPass->Init(vecSetLayout))
			//	{
			//		delete pPass;
			//		pPass = nullptr;
			//	}

			//	mapPass[nFlag] = pPass;
			//}
			//else
			//{
			//	pPass = reinterpret_cast<GraphicPass*>(iterPass->second);
			//}

			//BindShaderResource(sMtlBindInfo);
			if (pPass)
			{
				//std::vector<DescriptorSetWrapper*> vecDescriptors{ &ShaderResourceManager::GetTransBufferDescriptorSet(sMtlBindInfo.nFlightIndex), &s_sDescriptorSets.GetDescriptorSet(sMtlBindInfo.nFlightIndex) };

				//if (bLighting && sMtlBindInfo.pPipeline)
				//{
				//	vecDescriptors.push_back(sMtlBindInfo.pPipeline->GetLightBufferDescriptorSet());
				//}
				//pPass->SetDescriptorSets(vecDescriptors);
				pPass->Bind(sMtlBindInfo.pCmdBuffer);
			}
			return pPass;
		}

		// -------------------------------------------------------- static ----------------------------------------------------------------
	public:
		// 声明材质属性变量的着色器代码
		static std::string GenMtlPropShaderModule(RenderPassFlag nTexDefFlag) {
			std::ostringstream oss;
			if (s_vecMtlPropDataLayout.size() > 0)
			{
				oss
					<< "struct MtlProps {" << std::endl;

				int paddingCounter = 0;

				for (MtlProp eProp : s_vecMtlPropDataLayout) {
					if (eProp == MtlProp::Padding)
					{
						oss << "float padding" << paddingCounter++ << ";" << std::endl;
					}
					else
					{
						oss << ToString(GetMtlPropDataType(eProp)) << " " << ToString(eProp) << ";" << std::endl;
					}
				}


				oss << "};" << std::endl
					<< "[[vk::binding(" << MTL_PROP_BUFFER_BINDIND_INDEX << ", " << MTL_RES_SET_INDEX << ")]]" << std::endl
					<< "ConstantBuffer<MtlProps, Std140DataLayout> " << MTL_PROP_UNIFORM_NAME << "; " << std::endl;
			}

			for (const auto& [eProp, bindingIndex] : s_setImage)
			{
				if (HasMtlPropTex(nTexDefFlag, MtlPropEnum2TexIndex(eProp)))
				{
					oss << "[[vk::binding(" << bindingIndex << ", " << MTL_RES_SET_INDEX << ")]]" << std::endl
						<< "Sampler2D " << ToString(eProp) << ";" << std::endl;
				}
			}

			return oss.str();
		}
	protected:

		// ------------------------------ 静态变量 ------------------------------------
		static RenderPassMap s_mapRenderPasses;
		// 属性在数据块中的offset /字节
		static MaterialPropDataLayout s_mapMtlPropDataLayout;
		// 按照内存顺序记录的属性
		static std::vector<MtlProp> s_vecMtlPropDataLayout;
		// 纹理类型的属性和binding index
		static std::map<MtlProp, uint32_t> s_setImage;
		// 材质属性内存块的大小
		static size_t s_nPropBufferSize;
		// 材质属性相关的DescriptorSetLayout
		static vk::DescriptorSetLayout s_vkMtlPropDescriptorSetLayout;
		// 材质属性相关的Desc Set
		static MtlPropDescriptorSets s_sDescriptorSets;

		// -----------------------------------------------------------------------------

		// 加载Shader代码 创建RenderPass
		static void InitShaderModule(GraphicPass* pPass);

		// 获取材质属性描述符的绑定索引
		static void GetDescriptorBindings(std::vector<std::pair<vk::DescriptorType, BindingInfo>>& bindings) {
			// Mtl Prop
			bindings.emplace_back(vk::DescriptorType::eUniformBuffer, BindingInfo(MTL_PROP_BUFFER_BINDIND_INDEX, MTL_RES_SET_INDEX));
			// Mtl Prop Texture
			for (const auto& [eProp, nBindingIndex] : s_setImage)
			{
				bindings.emplace_back(vk::DescriptorType::eCombinedImageSampler, BindingInfo(nBindingIndex, MTL_RES_SET_INDEX));
			}
		}

		// 注册材质属性 由子类实现
		static void RegisterMaterialProp();
		// 添加属性 属性集合初始化后`InitMaterialPropDataLayout`处理布局
		static void AddMaterialProp(MtlProp eProp) {
			s_mapMtlPropDataLayout[eProp] = 0;
		}
		// 初始化材质属性内存布局
		static void InitMaterialPropDataLayout() {
			std::map<MtlPropDataType, std::set<MtlProp>> mapType2Props;
			for (const auto& [eProp, offset] : s_mapMtlPropDataLayout)
			{
				mapType2Props[GetMtlPropDataType(eProp)].insert(eProp);
			}
			s_mapMtlPropDataLayout.clear();

			size_t nOffset = 0;

			// int4
			if (mapType2Props.find(MtlPropDataType::eInt4) != mapType2Props.end())
			{
				auto& setProp = mapType2Props[MtlPropDataType::eInt4];
				for (MtlProp eProp : setProp)
				{
					s_mapMtlPropDataLayout[eProp] = nOffset;
					s_vecMtlPropDataLayout.push_back(eProp);
					nOffset += 16;
				}
			}
			// float4
			if (mapType2Props.find(MtlPropDataType::eFloat4) != mapType2Props.end())
			{
				auto& setProp = mapType2Props[MtlPropDataType::eFloat4];
				for (MtlProp eProp : setProp)
				{
					s_mapMtlPropDataLayout[eProp] = nOffset;
					s_vecMtlPropDataLayout.push_back(eProp);
					nOffset += 16;
				}
			}
			// int3 float3 int float bool
			// int2 float2
			{
				std::set<MtlProp> setd3;
				std::set<MtlProp> setd2;
				std::set<MtlProp> setd1;
				setd3.insert(mapType2Props[MtlPropDataType::eInt3].begin(), mapType2Props[MtlPropDataType::eInt3].end());
				setd3.insert(mapType2Props[MtlPropDataType::eFloat3].begin(), mapType2Props[MtlPropDataType::eFloat3].end());

				setd2.insert(mapType2Props[MtlPropDataType::eInt2].begin(), mapType2Props[MtlPropDataType::eInt2].end());
				setd2.insert(mapType2Props[MtlPropDataType::eFloat2].begin(), mapType2Props[MtlPropDataType::eFloat2].end());

				setd1.insert(mapType2Props[MtlPropDataType::eInt].begin(), mapType2Props[MtlPropDataType::eInt].end());
				setd1.insert(mapType2Props[MtlPropDataType::eFloat].begin(), mapType2Props[MtlPropDataType::eFloat].end());
				setd1.insert(mapType2Props[MtlPropDataType::eBool].begin(), mapType2Props[MtlPropDataType::eBool].end());

				// 先塞vec2
				for (MtlProp eProp : setd2)
				{
					s_mapMtlPropDataLayout[eProp] = nOffset;
					s_vecMtlPropDataLayout.push_back(eProp);
					nOffset += 8;
				}

				auto funcPad16 = [&]() {
					while (nOffset % 16 != 0)
					{
						if (setd1.size() > 0)
						{
							auto iter = setd1.begin();
							s_mapMtlPropDataLayout[*iter] = nOffset;
							s_vecMtlPropDataLayout.push_back(*iter);
							setd1.erase(iter);
							nOffset += 4;
						}
						else
						{
							s_vecMtlPropDataLayout.push_back(MtlProp::Padding);
							nOffset += 4;
						}
					}
					};

				// 再塞vec3
				for (MtlProp eProp : setd3)
				{
					// 对齐16字节
					funcPad16();
					s_mapMtlPropDataLayout[eProp] = nOffset;
					s_vecMtlPropDataLayout.push_back(eProp);
					nOffset += 12;
				}

				// 最后处理标量
				while (!setd1.empty())
				{
					auto iter = setd1.begin();
					s_mapMtlPropDataLayout[*iter] = nOffset;
					s_vecMtlPropDataLayout.push_back(*iter);
					nOffset += 4;
					setd1.erase(iter);
				}
				// 补齐到16字节
				funcPad16();

			}


			s_nPropBufferSize = nOffset;

			// Image
			s_setImage.clear();
			uint32_t imageBindingCounter = MTL_TEX_BINDING_INDEX_BEDIN;
			for (MtlProp eProp : mapType2Props[MtlPropDataType::eImage])
			{
				s_setImage[eProp] = imageBindingCounter++;
			}

			// Log
			{
				std::ostringstream oss;
				oss << "=========== Variant ===========\n";
				for (MtlProp eProp : s_vecMtlPropDataLayout)
				{
					if (eProp == MtlProp::Padding)
					{
						oss << "Padding 4 bytes\n";
					}
					else
					{
						oss << ToString(GetMtlPropDataType(eProp)) << '\t' << ToString(eProp) << "\toffset: " << s_mapMtlPropDataLayout[eProp] << std::endl;
					}
				}
				oss << "============ Image ============\n";
				for (const auto& [eProp, bindingIndex] : s_setImage)
				{
					oss << ToString(eProp) << std::endl;
				}

				oss << "======== Shader Define ========\n";
				oss << GenMtlPropShaderModule(MTL_PROP_TEX_MASK) << std::endl;

				LOG_INFO("Init Material Prop Buffer Layout:\n%s", oss.str().c_str());
			}
		}

		static vk::DescriptorSetLayout GetMtlPropDescriptorSetLayout() {

			if (!s_vkMtlPropDescriptorSetLayout)
			{

				std::vector<std::pair<vk::DescriptorType, BindingInfo>> vecDescriptors;
				vk::Device& device = vkContext::GetVkDevice();

				// 收集MtlProp描述符
				GetDescriptorBindings(vecDescriptors);

				std::vector<vk::DescriptorSetLayoutBinding> vecLayoutBindings;

				for (const auto& [eType, sBinding] : vecDescriptors)
				{
					vk::DescriptorSetLayoutBinding dslb = {};
					dslb
						.setBinding(sBinding.m_nIndex)
						.setDescriptorType(eType)
						.setStageFlags(vk::ShaderStageFlagBits::eFragment)
						.setDescriptorCount(1)
						;

					vecLayoutBindings.push_back(dslb);
				}



				vk::DescriptorSetLayoutCreateInfo dslci = {};
				dslci.setBindings(vecLayoutBindings);
				s_vkMtlPropDescriptorSetLayout = device.createDescriptorSetLayout(dslci);

			}
			return s_vkMtlPropDescriptorSetLayout;
		}

		static void InitMtlPropDescriptorSet() {
			s_sDescriptorSets.Init(GetMtlPropDescriptorSetLayout());
		}

		static void UnresigterMaterial() {
			s_sDescriptorSets.Release();

			vk::Device& device = vkContext::GetVkDevice();
			device.destroyDescriptorSetLayout(s_vkMtlPropDescriptorSetLayout);
		}

		static std::vector<vk::DescriptorSetLayout> GetContextDescriptorSetLayout(RenderStageType eRenderStage) {
			std::vector<vk::DescriptorSetLayout> vecDescriptorSetLayout;
			switch (eRenderStage) {
				case RenderStageType::eOpaqueForward:
					vecDescriptorSetLayout.reserve(3);
					vecDescriptorSetLayout.push_back(GetMtlPropDescriptorSetLayout());
					vecDescriptorSetLayout.push_back(ShaderResourceManager::GetCommon3DFrameResSetLayout());
					vecDescriptorSetLayout.push_back(ShaderResourceManager::GetCommon3DRendererResSetLayout());
					break;
				case RenderStageType::eLog:
					vecDescriptorSetLayout.reserve(3);
					vecDescriptorSetLayout.push_back(VK_NULL_HANDLE);
					vecDescriptorSetLayout.push_back(ShaderResourceManager::GetCommon2DFrameResSetLayout());
					vecDescriptorSetLayout.push_back(ShaderResourceManager::GetCommon2DRendererResSetLayout());
					break;
				default:
					break;
			}
			return vecDescriptorSetLayout;
		}

		static std::vector<DescriptorSetWrapper*> GetContextDescriptorSet(RenderStageType eRenderStage, FlightFrameIndex nFlightIndex) {
			std::vector<DescriptorSetWrapper*> vecDescriptorSet;
			switch (eRenderStage) {
				case RenderStageType::eOpaqueForward:
					vecDescriptorSet.reserve(3);
					vecDescriptorSet.push_back(&s_sDescriptorSets.GetDescriptorSet(nFlightIndex));
					vecDescriptorSet.push_back(&ShaderResourceManager::GetCommon3DFrameResSet(nFlightIndex));
					vecDescriptorSet.push_back(&ShaderResourceManager::GetCommon3DRendererResSet(nFlightIndex));
					break;
				case RenderStageType::eLog:
					vecDescriptorSet.reserve(3);
					vecDescriptorSet.push_back(nullptr);
					vecDescriptorSet.push_back(&ShaderResourceManager::GetCommon2DFrameResSet(nFlightIndex));
					vecDescriptorSet.push_back(&ShaderResourceManager::GetCommon2DRendererResSet(nFlightIndex));
					break;
				default:
					break;
			}
			return vecDescriptorSet;
		}

	public:
		static MaterialType GetMaterialType() { return eTypeMaterial; }
		static size_t GetPropBufferSize() { return s_nPropBufferSize; }

	};

	// 双重map [RenderStage][Flag]->RenderPass
	// 每一个RenderPass包含一个vkPipeline对象
	template<typename DerivedMaterial, MaterialType eTypeMaterial>
	IMaterial::RenderPassMap BaseMaterial<DerivedMaterial, eTypeMaterial>::s_mapRenderPasses;

	// map: 数值型属性->属性在Buffer内的offset
	template<typename DerivedMaterial, MaterialType eTypeMaterial>
	MaterialPropDataLayout BaseMaterial<DerivedMaterial, eTypeMaterial>::s_mapMtlPropDataLayout;
	// map: 纹理型属性->纹理的binding index [MTL_TEX_BINDING_INDEX_BEDIN, MTL_TEX_BINDING_INDEX_BEDIN + MTL_PROP_TEX_MAX_COUNT]
	template<typename DerivedMaterial, MaterialType eTypeMaterial>
	std::map<MtlProp, uint32_t> BaseMaterial<DerivedMaterial, eTypeMaterial>::s_setImage;
	// 按照内存顺序排列的值类型的属性
	template<typename DerivedMaterial, MaterialType eTypeMaterial>
	std::vector<MtlProp> BaseMaterial<DerivedMaterial, eTypeMaterial>::s_vecMtlPropDataLayout;
	// 储存值类型的属性的buffer的大小 包括padding
	template<typename DerivedMaterial, MaterialType eTypeMaterial>
	size_t BaseMaterial<DerivedMaterial, eTypeMaterial>::s_nPropBufferSize = 0;
	// 材质属性的DescriptorSet
	template<typename DerivedMaterial, MaterialType eTypeMaterial>
	MtlPropDescriptorSets BaseMaterial<DerivedMaterial, eTypeMaterial>::s_sDescriptorSets;
	// 材质属性的DescriptorSetLayout
	template<typename DerivedMaterial, MaterialType eTypeMaterial>
	vk::DescriptorSetLayout BaseMaterial<DerivedMaterial, eTypeMaterial>::s_vkMtlPropDescriptorSetLayout;
} // namespace LT
