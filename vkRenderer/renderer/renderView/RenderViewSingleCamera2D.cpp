// 渲染视图 单相机 2D
#include "vkRendererCommon.h"
#include "EngineCommon.h"
#include "RenderViewSingleCamera2D.hpp"
#include "BufferManager.h"
#include "vkRendererUtil.hpp"
#include "ShaderResourceManager.hpp"

namespace LT {
	RenderViewSingleCamera2D::RenderViewSingleCamera2D()
	{
		for (auto& nBufferHandle : m_arrViewTransBuffer)
		{
			nBufferHandle = BufferManager::CreateConstBuffer(sizeof(VPMatrixBuffer2D), &m_VPMatBuf)->GetBufferID();
		}
	}
	RenderViewSingleCamera2D::~RenderViewSingleCamera2D()
	{
		for (ConstBufferHandle& nBufferID : m_arrViewTransBuffer)
		{
			BufferManager::DeleteBuffer(nBufferID);
			nBufferID = INVALID_CONST_BUFFER_HANDLE;
		}
	}
	void RenderViewSingleCamera2D::SetVPMat(const glm::mat2& matVP)
	{
		m_VPMatBuf.vpMat = matVP;
	}
	void RenderViewSingleCamera2D::SetOffset(const glm::vec2& vec2Offset)
	{
		m_VPMatBuf.offset = vec2Offset;
	}
	const VPMatrixBuffer2D* RenderViewSingleCamera2D::GetTransBuffer()
	{
		return &m_VPMatBuf;
	}

	ConstBufferHandle RenderViewSingleCamera2D::GetViewTransBufferID(FlightFrameIndex nFlightIndex) {
		BufferID nID = m_arrViewTransBuffer[nFlightIndex];
		ConstBuffer* pBuffer = BufferManager::GetBuffer<ConstBuffer>(nID);
		pBuffer->UpdateConstBuffer(&m_VPMatBuf, 0, sizeof(VPMatrixBuffer2D));
		pBuffer->UpdateConstBuffer();
		return nID;
	}

} // namespace LT
