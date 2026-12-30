#include "vkRendererCommon.h"
#include "EngineCommon.h"
#include "vkContext.h"
#include "PipelineLog.hpp"

#include "ShaderResourceManager.hpp"

#include "EntityRenderLogLine.hpp"

namespace LT {

	PipelineLog::PipelineLog()
		: m_nTextTable(INVALID_IMAGE_ID)
		, m_bLogLineDirt(true)
	{

		vk::Device& device = vkContext::GetVkDevice();

		// Init TextTable
		std::vector<char> ascii;
		for (char c = 32; c < 127; ++c)
		{
			ascii.push_back(c);
		}

		LTIO::TextTable<char> textTable(ascii, LOG_PASS_DEFAULT_RESOLUTION);
		const LIIO::ImgRes& img = textTable.GetImage();
		Image2DShaderRes* pImg = ImageManager::CreateImage2DShaderResource(vk::Format::eR8Unorm, img.GetWidth(), img.GetHeight());
		pImg->AssignMemory(img.GetDataPtr(), img.GetPixelCount() * LIIO::GetBytesPerPixel(img.GetFormat()));
		m_nTextTable = pImg->GetImageID();
		m_vecMetrics = textTable.GetGlyphsMetrics();

		float fCellWidth = 1.f / textTable.GetColCount();
		float fCellHeight = 1.f / textTable.GetRowCount();
		for (int i = 0; i < ascii.size(); ++i)
		{
			m_mapGlyphs[ascii[i]] = i;

			int col = i % textTable.GetColCount();
			int row = i / textTable.GetColCount();

			TextRect rect;
			rect.x = col * fCellWidth;
			rect.y = row * fCellHeight;
			rect.width = m_vecMetrics[i].width / img.GetWidth();
			rect.height = m_vecMetrics[i].height / img.GetHeight();
			m_vecTextRects.push_back(rect);
		}
		// 每行文本的高度(像素)
		m_fCellHeight = textTable.GetCellHeight();

		// 把ascii 绑定到DescriptorSet
		{
			std::array<vk::WriteDescriptorSet, 1> writes = {};
			vk::DescriptorImageInfo imageInfo = {};
			imageInfo
				.setImageView(ImageManager::GetNativeDeviceImageView(m_nTextTable))
				.setImageLayout(vk::ImageLayout::eShaderReadOnlyOptimal)
				.setSampler(SamplerManager::GetDefaultImageSampler()->GetNativeSampler())
				;
			writes[0]
				.setImageInfo(imageInfo)
				.setDescriptorCount(1)
				.setDescriptorType(vk::DescriptorType::eCombinedImageSampler)
				.setDstBinding(ASCII_TEX_BINDING_INDEX)
				;


			for (int i = 0; i < RENDERER_DEFAULT_FLIGHT_FRAME_NUM; ++i)
			{
				ShaderResourceManager::GetCommon2DRendererResSet(i).UpdateAllDescriptorSets(writes);
			}
		}


		SetPrimitiveTopology(m_nLogLineFlag, vk::PrimitiveTopology::eTriangleList);
		SetPolygonMode(m_nLogLineFlag, vk::PolygonMode::eFill);
		SetBackCull(m_nLogLineFlag, false);
		SetBlendEnable(m_nLogLineFlag, true);
		SetLineWidth(m_nLogLineFlag, 1.f);
		// UV0 2维
		m_nLogLineFlag = m_nLogLineFlag | (static_cast<uint64_t>(VertexChannel::UV) << 0);
		// UV1 2维
		m_nLogLineFlag = m_nLogLineFlag | (static_cast<uint64_t>(VertexChannel::UV) << 1);

		PushLog("Hello World!");
		PushLog("The quick brown fox jumps over the lazy dog.");

		//m_stageLog.SetASCIITex(m_nTextTable);

		//m_stageLog.UpdateCamera(m_nWidth, m_nHeight);

		logger::GetInstance().RegisterOnLog(std::bind(&PipelineLog::RenderOnLog, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3), nullptr);
	}

	PipelineLog::~PipelineLog()
	{
		logger::GetInstance().UnregisterOnLog();

		for (auto& [bufferID, refEntity] : m_listLogLine)
		{
			BufferManager::DeleteBuffer(bufferID);
		}
		m_listLogLine.clear();
		ImageManager::DeleteImage(m_nTextTable);
	}

	void PipelineLog::PushLog(std::string_view strLine)
	{
		m_bLogLineDirt = true;

		size_t nCharCount = std::min(strLine.size(), static_cast<size_t>(LOG_PASS_MAX_CHAR_COUNT));
		struct TexPos {
			float posX;
			float posY;
		};

		struct TexUV {
			float uvX;
			float uvY;
		};


		std::vector<float> vecBuffer(nCharCount * 6 * 4);
		TexPos* pPosBuffer = reinterpret_cast<TexPos*>(vecBuffer.data());
		TexUV* pUVBuffer = reinterpret_cast<TexUV*>(vecBuffer.data() + 6 * 2 * nCharCount);

		float cursorX = 0.f;
		float cursorY = m_fCellHeight / 3.f;

		const uint32_t nStridePerChar = 6;
		for (size_t i = 0; i < nCharCount; ++i)
		{
			// Process each character
			char c = strLine[i];
			uint32_t index = m_mapGlyphs[c];
			TextRect& rect = m_vecTextRects[index];
			LTIO::GlyphsMetrics& metrics = m_vecMetrics[index];

			float uvLeft = rect.x;
			float uvBottom = rect.y + rect.height;
			float uvRight = rect.x + rect.width;
			float uvTop = rect.y;

			float posLeft = cursorX + metrics.horiBearingX;
			float posRight = cursorX + metrics.horiBearingX + metrics.width;
			float posBottom = cursorY - (metrics.height - metrics.horiBearingY);
			float posTop = cursorY + metrics.horiBearingY;

			// 6 vertices for the quad
			// leftBottom
			{
				TexPos& pos = pPosBuffer[i * nStridePerChar];
				TexUV& uv = pUVBuffer[i * nStridePerChar];
				pos.posX = posLeft;
				pos.posY = posBottom;
				uv.uvX = uvLeft;
				uv.uvY = uvBottom;
			}
			// RightTop
			{
				TexPos& pos = pPosBuffer[i * nStridePerChar + 1];
				TexUV& uv = pUVBuffer[i * nStridePerChar + 1];
				pos.posX = posRight;
				pos.posY = posTop;
				uv.uvX = uvRight;
				uv.uvY = uvTop;
			}
			// LeftTop
			{
				TexPos& pos = pPosBuffer[i * nStridePerChar + 2];
				TexUV& uv = pUVBuffer[i * nStridePerChar + 2];
				pos.posX = posLeft;
				pos.posY = posTop;
				uv.uvX = uvLeft;
				uv.uvY = uvTop;
			}
			// leftBottom
			{
				TexPos& pos = pPosBuffer[i * nStridePerChar + 3];
				TexUV& uv = pUVBuffer[i * nStridePerChar + 3];
				pos.posX = posLeft;
				pos.posY = posBottom;
				uv.uvX = uvLeft;
				uv.uvY = uvBottom;
			}
			// RightBottom
			{
				TexPos& pos = pPosBuffer[i * nStridePerChar + 4];
				TexUV& uv = pUVBuffer[i * nStridePerChar + 4];
				pos.posX = posRight;
				pos.posY = posBottom;
				uv.uvX = uvRight;
				uv.uvY = uvBottom;
			}
			// RightTop
			{
				TexPos& pos = pPosBuffer[i * nStridePerChar + 5];
				TexUV& uv = pUVBuffer[i * nStridePerChar + 5];
				pos.posX = posRight;
				pos.posY = posTop;
				uv.uvX = uvRight;
				uv.uvY = uvTop;
			}

			cursorX += metrics.horiAdvance;
		}

		VertexBuffer* pVertexBuffer = BufferManager::CreateVertexBuffer(vecBuffer.size() * sizeof(float), vecBuffer.data(), nCharCount * 6);
		BufferID nVertexBuffer = pVertexBuffer->GetBufferID();
		EntityRef refEntity = EntityManager::CreateEntityRenderLogLine();
		auto* pEntity = reinterpret_cast<EntityRenderLogLine*>(refEntity.GetPtr());
		pEntity->SetVertexBuffer(pVertexBuffer);
		pEntity->SetRenderPassFlag(m_nLogLineFlag);
		m_listLogLine.emplace_back(nVertexBuffer, refEntity);


		if (m_listLogLine.size() > LOG_PASS_MAX_LINE)
		{
			BufferManager::DeleteBuffer(m_listLogLine.front().first);
			m_listLogLine.pop_front();
		}
	}

	void PipelineLog::Resize(uint32_t nWidth, uint32_t nHeight) {
		if (m_nWidth != nWidth || m_nHeight != nHeight)
		{
			m_nWidth = nWidth;
			m_nHeight = nHeight;
			//m_stageLog.UpdateCamera(nWidth, nHeight);
		}
	}

	void PipelineLog::Execute(PipelineExecuteInfo& sInOutPipelineInfo) {
		PIPELINE_SCOPE("Pipeline Log");

		FlightFrameIndex nFlightFrameIndex = sInOutPipelineInfo.nFightFrameIndex;

		if (m_bLogLineDirt)
		{
			m_vecLogLine.clear();
			for (auto& [nBufferID, refEntity] : m_listLogLine)
			{
				m_vecLogLine.push_back(reinterpret_cast<EntityRender*>(refEntity.GetPtr()));
			}
			m_bLogLineDirt = false;
		}

		StageExecuteInfo sStageExecuteInfo;
		sStageExecuteInfo.nWidth = m_nWidth;
		sStageExecuteInfo.nHeight = m_nHeight;
		sStageExecuteInfo.nFlightFrameIndex = nFlightFrameIndex;
		sStageExecuteInfo.nDepthBufferID = INVALID_IMAGE_ID;
		sStageExecuteInfo.vecRenderTarget = sInOutPipelineInfo.vecRenderTargets;
		sStageExecuteInfo.mapRenderEntity[MATERIAL_ID_2D_0] = m_vecLogLine;
		sStageExecuteInfo.pRenderView = nullptr;

		sStageExecuteInfo.pPipeline = this;
		
		sStageExecuteInfo.vecColorClear  = sInOutPipelineInfo.vecColorClear;

		sStageExecuteInfo.bDepthClear = false;

		sStageExecuteInfo.refFence = sInOutPipelineInfo.refFence;

		m_stageLog.Execute(sStageExecuteInfo);

		sInOutPipelineInfo.refFence = sStageExecuteInfo.refFence;
		sInOutPipelineInfo.vecColorClear = sStageExecuteInfo.vecColorClear;
	}

	void PipelineLog::SetColorInType(const std::vector<PipelineIOType>& vecColorInType)
	{
		Pipeline::SetColorInType(vecColorInType);
		m_stageLog.SetColorInType(vecColorInType);
	}

	void PipelineLog::SetColorOutType(const std::vector<PipelineIOType>&vecColorOutType)
	{
		Pipeline::SetColorOutType(vecColorOutType);
		m_stageLog.SetColorOutType(vecColorOutType);
	}

	void PipelineLog::SetDepthInType(PipelineIOType eDepthInType)
	{
		Pipeline::SetDepthInType(eDepthInType);
		m_stageLog.SetDepthInType(eDepthInType);
	}

	void PipelineLog::SetDepthOutType(PipelineIOType eDepthOutType)
	{
		Pipeline::SetDepthOutType(eDepthOutType);
		m_stageLog.SetDepthOutType(eDepthOutType);
	}

	void PipelineLog::RenderOnLog(int nLogLevel, std::string_view strLog, void* pUserData)
	{
		char strLogBuffer[512] = { '\0' };

		std::time_t curTime = std::time(nullptr);
		std::tm* pLocalTime = std::localtime(&curTime);

		memcpy(strLogBuffer, strLog.data(), strLog.size());

		const char* strLogLevel = "";
		if (nLogLevel == LOG_LEVEL_TRACING)
		{
			strLogLevel = STR_LOG_LEVEL_TRACING;
		}
		else if (nLogLevel == LOG_LEVEL_INFO)
		{
			strLogLevel = STR_LOG_LEVEL_INFO;
		}
		else if (nLogLevel == LOG_LEVEL_WARNING)
		{
			strLogLevel = STR_LOG_LEVEL_WARNING;
		}
		else if (nLogLevel == LOG_LEVEL_ERROR)
		{
			strLogLevel = STR_LOG_LEVEL_ERROR;
		}

		snprintf(strLogBuffer, sizeof(strLogBuffer),
			"[%s][%02d:%02d:%02d]%.*s",
			strLogLevel,
			pLocalTime->tm_hour,
			pLocalTime->tm_min,
			pLocalTime->tm_sec,
			static_cast<int>(strLog.size()),
			strLog.empty() ? "" : strLog.data()
		);

		PushLog(strLogBuffer);
	}

} // namespace LT
