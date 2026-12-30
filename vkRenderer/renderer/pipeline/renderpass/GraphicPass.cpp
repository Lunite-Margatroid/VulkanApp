// 编码utf-8
#include "vkRendererCommon.h"
#include "EngineCommon.h"
#include "GraphicPass.hpp"
#include "vkContext.h"
#include "SlangCompiler.hpp"

#include "VertexBuffer.h"
#include "SwapChain.h"

#include "ImageManager.h"
#include "BufferManager.h"
#include "SamplerManager.h"

#include "ShaderResourceManager.hpp"

// RenderEntity
#include "EntityRender.hpp"
#include "EntityRenderMesh.hpp"

namespace LT {
	GraphicPass::GraphicPass()
		:m_nFlag(0)
		, m_vkShaderModule(VK_NULL_HANDLE)
	{

	}
	GraphicPass::~GraphicPass()
	{
		vk::Device& device = vkContext::GetVkDevice();

		if (m_vkShaderModule)
		{
			device.destroyShaderModule(m_vkShaderModule);
		}

		if (m_vkPipeline)
		{
			device.destroyPipeline(m_vkPipeline);
		}

		if (m_vkPipelineLayout) {
			device.destroyPipelineLayout(m_vkPipelineLayout);
		}

	}
	bool GraphicPass::Init(
		const std::vector<vk::DescriptorSetLayout>& vecVkDescSetLayout,
		const std::vector<vk::PushConstantRange>& vecPushConst) {

		vk::Device& device = vkContext::GetVkDevice();

		// 创建着色器
		{
			m_sShaderModuleInfo.Clear();


			std::vector<BYTE> binShader = SlangCompiler::GetInstance().CompileShader(m_sShaderSrc, GenGraphicPPMacroDesc(m_nFlag, m_vecMtlProps), m_sShaderModuleInfo);
			if(binShader.size() <= 0)
			{
				LOG_ERROR("GraphicPass: Compile shader failed.");
				return false;
			}
			vk::ShaderModuleCreateInfo smci(
				{},
				static_cast<uint32_t>(binShader.size()),
				reinterpret_cast<uint32_t*>(binShader.data()),
				nullptr
			);

			m_vkShaderModule = device.createShaderModule(smci);
		}



		vk::PipelineShaderStageCreateInfo pssciVert = {};
		pssciVert
			.setModule(m_vkShaderModule)
			.setStage(vk::ShaderStageFlagBits::eVertex)
			.setPName("VertMain")
			;
		vk::PipelineShaderStageCreateInfo pssciFrag = {};
		pssciFrag
			.setModule(m_vkShaderModule)
			.setStage(vk::ShaderStageFlagBits::eFragment)
			.setPName("FragMain")
			;
		std::array<vk::PipelineShaderStageCreateInfo, 2> psscis = { pssciVert, pssciFrag };


		// 顶点状态
		std::vector<vk::VertexInputBindingDescription> vecInputBindDesc;
		std::vector<vk::VertexInputAttributeDescription> vecVertInputDesc;
		// 低11位是顶点输入标志
		VertexChannelFlag nVertexChannelFlag = static_cast<uint32_t>(m_nFlag & ((1 << 11) - 1));
		GenVertexAttributeDesc(nVertexChannelFlag, vecInputBindDesc, vecVertInputDesc);

		vk::PipelineVertexInputStateCreateInfo pvisci = {};
		pvisci
			.setVertexAttributeDescriptions(vecVertInputDesc)
			.setVertexBindingDescriptions(vecInputBindDesc)
			;

		// 顶点装配状态
		vk::PipelineInputAssemblyStateCreateInfo piasci = {};

		// 图元类型
		piasci.setTopology(GetPrimitiveTopology(m_nFlag));

		// 指定动态状态
		std::array<vk::DynamicState, 2> dss = {
			vk::DynamicState::eViewport , vk::DynamicState::eScissor
		};
		vk::PipelineDynamicStateCreateInfo pdsci = {};
		pdsci
			.setPDynamicStates(dss.data())
			.setDynamicStateCount(dss.size())
			;

		// Viewport
		vk::PipelineViewportStateCreateInfo pvsci = {};
		pvsci
			.setViewportCount(1)
			.setScissorCount(1)
			;

		// 光栅化状态
		vk::PipelineRasterizationStateCreateInfo prsci = {};
		prsci
			.setDepthClampEnable(vk::False)
			.setRasterizerDiscardEnable(vk::False)
			.setPolygonMode(GetPolygonMode(m_nFlag))
			.setCullMode(IsBackCull(m_nFlag) ? vk::CullModeFlagBits::eBack : vk::CullModeFlagBits::eNone)
			.setFrontFace(IsClockwiseFront(m_nFlag) ? vk::FrontFace::eClockwise : vk::FrontFace::eCounterClockwise)
			.setDepthBiasEnable(vk::False)
			.setLineWidth(GetLineWidth(m_nFlag))
			;

		// 超采样
		vk::PipelineMultisampleStateCreateInfo pmsci = {};
		pmsci
			.setRasterizationSamples(vk::SampleCountFlagBits::e1)
			.setSampleShadingEnable(vk::False)
			;

		// 混合状态
		vk::PipelineColorBlendAttachmentState pcbas = {};
		pcbas
			.setBlendEnable(IsBlendEnabled(m_nFlag) ? vk::True : vk::False)
			.setColorWriteMask(vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG | vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA)
			.setSrcColorBlendFactor(vk::BlendFactor::eSrcAlpha)
			.setDstColorBlendFactor(vk::BlendFactor::eOneMinusSrcAlpha)
			.setColorBlendOp(vk::BlendOp::eAdd)
			.setSrcAlphaBlendFactor(vk::BlendFactor::eOne)
			.setDstAlphaBlendFactor(vk::BlendFactor::eZero)
			.setAlphaBlendOp(vk::BlendOp::eAdd)
			;
		vk::PipelineColorBlendStateCreateInfo pcbsci = {};
		pcbsci
			.setLogicOpEnable(vk::False)
			.setAttachmentCount(1)
			.setPAttachments(&pcbas)
			;

		// ------------- Pipeline Layout ------------------
		//{
		//	std::vector<vk::DescriptorSetLayoutBinding> bindingsVert;
		//	std::vector<vk::DescriptorSetLayoutBinding> bindingsFrag;
		//	std::vector<vk::DescriptorSetLayoutBinding> bindingsVertAndFrag;

		//	auto funcAddToBindingSet = [&](ShaderStage eSpace, const vk::DescriptorSetLayoutBinding& vkBindings) {
		//		
		//		SlotKey key;
		//		key.eSpace = eSpace;
		//		key.nBindingIndex = vkBindings.binding;
		//		key.eType = vkBindings.descriptorType;
		//		m_mapSlots[key] = INVALID_ITEM_ID;

		//		switch (eSpace) {
		//			case ShaderStage::eVertexShader:
		//				bindingsVert.push_back(vkBindings);
		//				break;
		//			case ShaderStage::eFragmentShader:
		//				bindingsFrag.push_back(vkBindings);
		//				break;
		//			case ShaderStage::eVertAndFragShader:
		//				bindingsVertAndFrag.push_back(vkBindings);
		//				break;
		//			default:break;
		//		};
		//	};

		//	// const buffer
		//	for (const auto& bindingInfo : m_sShaderModuleInfo.m_vecConstBufferBindingInfo) {

		//		vk::DescriptorSetLayoutBinding dslb;
		//		dslb
		//			.setBinding(bindingInfo.nIndex)
		//			.setDescriptorType(vk::DescriptorType::eUniformBuffer)
		//			.setDescriptorCount(1)
		//			.setStageFlags(GetShaderStageFlag(bindingInfo.eSpace))
		//			;

		//		funcAddToBindingSet(bindingInfo.eSpace, dslb);
		//	}

		//	// Texture2D
		//	for (const auto& bindingInfo : m_sShaderModuleInfo.m_vecTexture2DBindingInfo) {
		//		vk::DescriptorSetLayoutBinding dslb;
		//		dslb
		//			.setBinding(bindingInfo.nIndex)
		//			.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
		//			.setDescriptorCount(1)
		//			.setStageFlags(GetShaderStageFlag(bindingInfo.eSpace))
		//			;
		//		funcAddToBindingSet(bindingInfo.eSpace, dslb);
		//	}


		//	vk::DescriptorSetLayoutCreateInfo dslciVert;
		//	dslciVert.setBindings(bindingsVert);
		//	vk::DescriptorSetLayoutCreateInfo dslciFrag;
		//	dslciFrag.setBindings(bindingsFrag);
		//	vk::DescriptorSetLayoutCreateInfo dslciVertAndFrag;
		//	dslciVertAndFrag.setBindings(bindingsVertAndFrag);

		//	m_vecVkDescSetLayout.resize(3);
		//	m_vecVkDescSetLayout[static_cast<size_t>(ShaderStage::eVertexShader)] = device.createDescriptorSetLayout(dslciVert);
		//	m_vecVkDescSetLayout[static_cast<size_t>(ShaderStage::eFragmentShader)] = device.createDescriptorSetLayout(dslciFrag);
		//	m_vecVkDescSetLayout[static_cast<size_t>(ShaderStage::eVertAndFragShader)] = device.createDescriptorSetLayout(dslciVertAndFrag);
		//}
		vk::PipelineLayoutCreateInfo plci;
		plci
			.setSetLayoutCount(vecVkDescSetLayout.size())
			.setPSetLayouts(vecVkDescSetLayout.data())
			.setPushConstantRanges(0)
			;

		// Push Const
		if (vecPushConst.size() > 0)
		{

			vk::PushConstantRange pcr = {};
			pcr
				.setOffset(0)
				.setSize(sizeof(ModelNormalMat))
				.setStageFlags(vk::ShaderStageFlagBits::eVertex)
				;

			plci.setPushConstantRanges(vecPushConst);
		}

		m_vkPipelineLayout = device.createPipelineLayout(plci);

		//// Allocate Descriptor Set
		//std::vector<vk::DescriptorSetLayout> setlayouts;
		//setlayouts.insert(setlayouts.end(), m_vecVkDescSetLayout.begin(), m_vecVkDescSetLayout.end());
		//vk::DescriptorSetAllocateInfo dsai;
		//dsai
		//	.setDescriptorPool(vkContext::GetDescriptorPool())
		//	.setDescriptorSetCount(setlayouts.size())
		//	.setPSetLayouts(setlayouts.data())
		//	;

		//// Frame0
		//m_vecDescriptorSets0 = device.allocateDescriptorSets(dsai);
		//// Frame1
		//m_vecDescriptorSets1 = device.allocateDescriptorSets(dsai);

		// 深度模板测试
		vk::Bool32 bDepthTestEnabled = IsDepthTestEnable(m_nFlag) ? vk::True : vk::False;

		vk::PipelineDepthStencilStateCreateInfo pdssci = {};
		pdssci
			.setDepthTestEnable(bDepthTestEnabled)
			.setDepthWriteEnable(bDepthTestEnabled)
			.setDepthCompareOp(vk::CompareOp::eLess)
			.setDepthBoundsTestEnable(vk::False)
			.setStencilTestEnable(vk::False)
			;

		vk::GraphicsPipelineCreateInfo gpci = {};
		gpci
			.setStages(psscis)
			.setPVertexInputState(&pvisci)
			.setPInputAssemblyState(&piasci)
			.setPViewportState(&pvsci)
			.setPRasterizationState(&prsci)
			.setPMultisampleState(&pmsci)
			.setPColorBlendState(&pcbsci)
			.setPDepthStencilState(&pdssci)
			.setPDynamicState(&pdsci)
			.setLayout(m_vkPipelineLayout)
			.setRenderPass(VK_NULL_HANDLE)
			.setPDepthStencilState(&pdssci)
			;
		
		std::array<vk::Format, 1> arrColorAttachmentFormats = { SWAPCHAIN_DEFAULT_PIXEL_FORMAT };
		vk::Format eDepthStencilFormat = vk::Format::eD32Sfloat;
		vk::PipelineRenderingCreateInfo prci = {};
		prci
			.setColorAttachmentCount(arrColorAttachmentFormats.size())
			.setPColorAttachmentFormats(arrColorAttachmentFormats.data())
			.setDepthAttachmentFormat(eDepthStencilFormat)
			;

		gpci.setPNext(&prci);

		auto result = device.createGraphicsPipeline(nullptr, gpci);
		RENDERER_ASSERT(result.result == vk::Result::eSuccess, "create graphics pipeline failed");

		m_vkPipeline = result.value;

		return true;
	}

	void GraphicPass::SetDescriptorSets(const std::vector<DescriptorSetWrapper*>& vecDescriptorSets)
	{
		m_vecDescriptorSets = vecDescriptorSets;
	}

	void GraphicPass::SetDescriptorSet(DescriptorSetWrapper* pDescriptorSet, int32_t nSetIndex)
	{
		if (m_vecDescriptorSets.size() <= nSetIndex)
		{
			m_vecDescriptorSets.resize(nSetIndex + 1, nullptr);
		}

		m_vecDescriptorSets[nSetIndex] = pDescriptorSet;
	}

	void GraphicPass::BindImage(ImageID nImage, int32_t nBindingIndex, int32_t nSetIndex, ShaderStage eSpace)
	{
		if (nImage != INVALID_IMAGE_ID)
		{
			m_mapSlots[SlotKey(eSpace, nBindingIndex, nSetIndex, vk::DescriptorType::eCombinedImageSampler)] = nImage;
		}
		else
		{
			m_mapSlots.erase(SlotKey(eSpace, nBindingIndex, nSetIndex, vk::DescriptorType::eCombinedImageSampler));
		}
	}

	void GraphicPass::BindConstBuffer(ConstBufferHandle nHandle, int32_t nBindingIndex, int32_t nSetIndex, ShaderStage eSpace)
	{
		if (nHandle != INVALID_CONST_BUFFER_HANDLE)
		{
			m_mapSlots[SlotKey(eSpace, nBindingIndex, nSetIndex, vk::DescriptorType::eUniformBuffer)] = nHandle;
		}
		else
		{
			m_mapSlots.erase(SlotKey(eSpace, nBindingIndex, nSetIndex, vk::DescriptorType::eUniformBuffer));
		}
	}

	void GraphicPass::UpdateDescriptorSet()
	{
		//std::vector<std::vector<vk::WriteDescriptorSet>> vecDesctWrite(m_vecDescriptorSets.size(), {});

		//union DescriptorResrouceInfo {
		//	vk::DescriptorBufferInfo bufferInfo;
		//	vk::DescriptorImageInfo imageInfo;
		//	DescriptorResrouceInfo() {
		//		bufferInfo = vk::DescriptorBufferInfo{};
		//	}
		//};

		//std::vector<DescriptorResrouceInfo> vecDescResInfo(m_mapSlots.size());

		//

		//int32_t nDescResInfoCount = 0;
		//for (auto& [key, source] : m_mapSlots)
		//{
		//	if (key.eType == vk::DescriptorType::eUniformBuffer && source == INVALID_CONST_BUFFER_HANDLE)
		//		continue;
		//	if (key.eType == vk::DescriptorType::eCombinedImageSampler && source == INVALID_IMAGE_ID)
		//		continue;

		//	vk::WriteDescriptorSet wds;
		//	bool bInvalidSrc = true;

		//	switch (key.eType) {
		//		case vk::DescriptorType::eUniformBuffer:
		//		{
		//			BufferBinding binding = ShaderResourceManager::GetConstBufferBinding(source);
		//			Buffer* pBuffer = BufferManager::GetBuffer(binding.nBufferID);

		//			RENDERER_ASSERT(pBuffer, "Invalid Const Buffer Handle");
		//			vk::DescriptorBufferInfo& bufferInfo = vecDescResInfo[nDescResInfoCount ++].bufferInfo;
		//			bufferInfo
		//				.setBuffer(pBuffer->GetNativeBuffer())
		//				.setOffset(binding.nOffset)
		//				.setRange(binding.nSize)
		//				;
		//			// BufferInfo不能使用临时对象
		//			wds.setPBufferInfo(&bufferInfo);
		//		}
		//		break;
		//		case vk::DescriptorType::eCombinedImageSampler:
		//		{
		//			vk::DescriptorImageInfo& imageInfo = vecDescResInfo[nDescResInfoCount++].imageInfo;
		//			imageInfo
		//				.setImageView(ImageManager::GetNativeDeviceImageView(source))
		//				.setSampler(SamplerManager::GetDefaultImageSampler()->GetNativeSampler())
		//				.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal)
		//				;
		//			// ImageInfo不能使用临时对象
		//			wds.setPImageInfo(&imageInfo);
		//		}
		//		break;
		//		default:
		//			bInvalidSrc = false;
		//			break;
		//	}

		//	if (bInvalidSrc)
		//	{
		//		wds
		//			.setDstBinding(key.nBindingIndex)
		//			.setDstArrayElement(0)
		//			.setDescriptorCount(1)
		//			.setDescriptorType(key.eType)
		//			;

		//		vecDesctWrite[key.nSetIndex].push_back(std::move(wds));
		//	}
		//}

		//for (int i = 0; i < m_vecDescriptorSets.size(); ++i)
		//{
		//	if (vecDesctWrite[i].size() > 0)
		//	{
		//		m_vecDescriptorSets[i]->UpdateDescriptorSets(vecDesctWrite[i]);
		//	}
		//}
	}

	void GraphicPass::AddShaderModule(const char* strShaderModule, const std::vector<std::string>& vecDepMod)
	{
		ShaderModuleSrc sModSrc;
		sModSrc.eSrcType = ShaderSrcType::ePath;
		sModSrc.strModuleName = strShaderModule;
		sModSrc.strModulePath = std::string("./slang/") + strShaderModule + ".slang";
		sModSrc.strSrcCode;
		sModSrc.vecDepModule = vecDepMod;
		m_sShaderSrc.vecShaderModuleSrc.push_back(std::move(sModSrc));

	}

	void GraphicPass::AddShaderModule(const std::string& strName, const std::string& strCode, const std::vector<std::string>& vecDepMod)
	{
		ShaderModuleSrc sModSrc;
		sModSrc.eSrcType = ShaderSrcType::eSrcCode;
		sModSrc.strModuleName = strName;
		sModSrc.strModulePath = strName + ".slang";
		sModSrc.strSrcCode = strCode;
		sModSrc.vecDepModule = vecDepMod;
		m_sShaderSrc.vecShaderModuleSrc.push_back(std::move(sModSrc));
	}

	void GraphicPass::SetRenderPassFlag(RenderPassFlag nFlag)
	{
		m_nFlag = nFlag;
	}

	RenderPassFlag GraphicPass::GetRenderPassFlag() const
	{
		return m_nFlag;
	}

	void GraphicPass::SetMtlProps(const std::vector<MtlProp>& vecMtlProps)
	{
		m_vecMtlProps = vecMtlProps;
	}

	void GraphicPass::GenVertexAttributeDesc(VertexChannelFlag nVertexChannelFlag, std::vector<vk::VertexInputBindingDescription>& vecInputBindDesc, std::vector<vk::VertexInputAttributeDescription>& vertDesc)
	{
		vecInputBindDesc.clear();
		vertDesc.clear();

		vk::Format arrFormats[5] = {
			vk::Format::eUndefined, vk::Format::eR32Sfloat, vk::Format::eR32G32Sfloat, vk::Format::eR32G32B32Sfloat, vk::Format::eR32G32B32A32Sfloat 
		};

		uint32_t nBindingIndex = 0;
		for (uint32_t i = 0; i < VERTEX_CHANNEL_TOTAL_COUNT; i++)
		{
			if (nVertexChannelFlag & (1 << i))
			{
				vk::VertexInputBindingDescription binding = {};
				binding
					.setBinding(nBindingIndex)
					.setStride(VERTEX_DIMENSION[i] * sizeof(float))
					.setInputRate(vk::VertexInputRate::eVertex)
					;
				vecInputBindDesc.push_back(binding);

				vk::VertexInputAttributeDescription viabd = {};
				viabd
					.setBinding(nBindingIndex)
					.setFormat(arrFormats[VERTEX_DIMENSION[i]])
					.setOffset(0)
					.setLocation(nBindingIndex)
					;

				vertDesc.push_back(viabd);

				nBindingIndex += 1;
			}
		}
	}

	//void GraphicPass::RecordCommand(const RecordCommandInfo& sRecordInfo)
	//{
	//	CommandBufferWrapper& cmdBuffer = vkContext::GetCmdBuffer(sRecordInfo.nFlightFrameIndex);
	//	vk::Extent2D extent = { sRecordInfo.nWidth , sRecordInfo.nHeight};
	//	uint32_t nFlightFrameIndex = sRecordInfo.nFlightFrameIndex;


	//	vk::CommandBufferBeginInfo cbbi = {};
	//	cmdBuffer.Begin(cbbi);

	//	// 绑定渲染目标

	//	// 颜色
	//	vk::ClearValue clearColor = vk::ClearColorValue(0.0f, 0.0f, 0.0f, 1.0f);
	//	vk::RenderingAttachmentInfo rai;
	//	rai
	//		.setImageView(ImageManager::GetInstance().GetNativeDeviceImageView(sRecordInfo.vecImageIDColor[0]))
	//		.setImageLayout(vk::ImageLayout::eColorAttachmentOptimal)
	//		.setLoadOp(sRecordInfo.eColorLoadOp)
	//		.setStoreOp(vk::AttachmentStoreOp::eStore)
	//		.setClearValue(clearColor)
	//		;

	//	// 深度
	//	vk::ClearValue clearDepth = vk::ClearDepthStencilValue(1.0f, 0);
	//	vk::RenderingAttachmentInfo raiDepth;
	//	raiDepth
	//		.setImageView(ImageManager::GetInstance().GetNativeDeviceImageView(sRecordInfo.nDepthStencilID))
	//		.setImageLayout(vk::ImageLayout::eDepthAttachmentOptimal)
	//		.setLoadOp(sRecordInfo.eDepthLoadOp)
	//		.setStoreOp(vk::AttachmentStoreOp::eDontCare)
	//		.setClearValue(clearDepth)
	//		;

	//	// 录入渲染命令
	//	vk::RenderingInfo ri;
	//	
	//	vk::Rect2D renderArea({ 0, 0 }, { sRecordInfo.nWidth, sRecordInfo.nHeight });
	//	ri
	//		.setRenderArea(renderArea)
	//		.setLayerCount(1)
	//		.setColorAttachmentCount(1)
	//		.setPColorAttachments(&rai)
	//		.setPDepthAttachment(&raiDepth)
	//		;

	//	cmdBuffer.BeginRendering(ri);

	//	// 绑定渲染管线
	//	cmdBuffer.BindPipeline(vk::PipelineBindPoint::eGraphics, m_vkPipeline);

	//	// 绑定
	//	// const buffer
	//	// texture resource

	//	cmdBuffer.BindDescriptorSets(
	//		vk::PipelineBindPoint::eGraphics,
	//		m_vkPipelineLayout,
	//		0,
	//		m_vecDescriptorSets,
	//		{}
	//	);




	//	// 创建并绑定Viewport Scissor State
	//	vk::Viewport viewport;
	//	viewport
	//		.setX(0)
	//		.setY(0)
	//		.setWidth(sRecordInfo.nWidth)
	//		.setHeight(sRecordInfo.nHeight)
	//		.setMinDepth(0.f)
	//		.setMaxDepth(1.f)
	//		;

	//	// Scissor
	//	vk::Rect2D scissor;
	//	scissor
	//		.setOffset(vk::Offset2D(0, 0))
	//		.setExtent(vk::Extent2D(sRecordInfo.nWidth, sRecordInfo.nHeight))
	//		;

	//	cmdBuffer.SetViewport(0, std::vector<vk::Viewport>{viewport});
	//	cmdBuffer.SetScissor(0, std::vector<vk::Rect2D>{scissor});

	//	// 绘制各个Mesh
	//	for (size_t i = 0; i < sRecordInfo.vecVertexBufferID.size(); ++i)
	//	{
	//		const std::vector<BufferID> &vecVertexBufferID = sRecordInfo.vecVertexBufferID[i];
	//		// 绑定顶点缓冲
	//		std::vector<vk::Buffer> vecVertexBuffer;
	//		std::vector<vk::DeviceSize> vecVertexBufferOffset;
	//		vecVertexBuffer.reserve(vecVertexBufferID.size());
	//		vecVertexBufferOffset.reserve(vecVertexBufferID.size());
	//		size_t nVertexCount = 0;
	//		for (BufferID nID : vecVertexBufferID)
	//		{
	//			VertexBuffer* pVertexBuffer = BufferManager::GetBuffer<VertexBuffer>(nID);

	//			vecVertexBuffer.push_back(pVertexBuffer->GetNativeBuffer());
	//			vecVertexBufferOffset.push_back(0);

	//			nVertexCount += pVertexBuffer->GetVertexCount();
	//		}
	//		cmdBuffer.BindVertexBuffers(0, vecVertexBuffer, vecVertexBufferOffset);

	//		// 绑定索引缓冲
	//		if (IsIndexed(m_nFlag))
	//		{
	//			const BufferID nIndexBufferID = sRecordInfo.vecIndexBufferID[i];
	//			cmdBuffer.BindIndexBuffer(BufferManager::GetNativeDeviceBuffer(nIndexBufferID), 0, vk::IndexType::eUint32);
	//			const auto nIndexCount = BufferManager::GetIndexBuffer(nIndexBufferID)->GetIndexCount();
	//			cmdBuffer.DrawIndexed(nIndexCount, 1, 0, 0, 0);
	//		}
	//		else
	//		{
	//			cmdBuffer.Draw(nVertexCount, 1, 0, 0);
	//		}
	//	}

	//	cmdBuffer.EndRendering();

	//	cmdBuffer.End();

	//}

	void GraphicPass::Submit(GraphicSubmitInfo& sInOutSubmitInfo) {
		vk::Device& device = vkContext::GetVkDevice();
		CommandBufferWrapper & cmdBuffer = vkContext::GetCmdBuffer(sInOutSubmitInfo.nFlightFrameIndex);

		CmdSubmitInfo sCmdSubmitInfo;

		
		// 需要等待的信号量
		if (sInOutSubmitInfo.vecSemToWait.size() > 0)
		{
			sCmdSubmitInfo.vecSemToWait = sInOutSubmitInfo.vecSemToWait;
			sCmdSubmitInfo.vecSemWaitMasks = sInOutSubmitInfo.vecSemWaitMasks;
		}
		// 需要发射的信号量
		if (sInOutSubmitInfo.vecSemToSignal.size() > 0)
		{
			sCmdSubmitInfo.vecSemToSignal = sInOutSubmitInfo.vecSemToSignal;
		}


		FenceRef fence = cmdBuffer.Submit(sCmdSubmitInfo);


		// 本次Submit的Fence
		sInOutSubmitInfo.refFence = fence;

		// 为DescriptorSet设置一个Fence
		for (auto& pDescriptorSet : m_vecDescriptorSets)
		{
			pDescriptorSet->SetFenceDrawing(fence);
		}

	}
	void GraphicPass::Bind(CommandBufferWrapper* pCmdBuffer)
	{
		// 绑定渲染管线
		pCmdBuffer->BindPipeline(vk::PipelineBindPoint::eGraphics, m_vkPipeline);

		pCmdBuffer->BindDescriptorSets(
			vk::PipelineBindPoint::eGraphics,
			m_vkPipelineLayout,
			0,
			m_vecDescriptorSets,
			{}
		);
	}
	vk::PipelineLayout GraphicPass::GetPipelineLayout() const
	{
		return m_vkPipelineLayout;
	}
} // namespace LT
