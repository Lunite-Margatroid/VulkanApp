// 渲染视图 单相机 2D
#pragma once
#include "RenderView.hpp"
#include "EngineCommon.h"

namespace LT {
	class RenderViewSingleCamera2D : public RenderView
	{
	private:
		// std140
		VPMatrixBuffer2D m_VPMatBuf;

		std::array<BufferID, RENDERER_DEFAULT_FLIGHT_FRAME_NUM> m_arrViewTransBuffer;
	public:
		RenderViewSingleCamera2D();
		~RenderViewSingleCamera2D();

		// 五法则:删除拷贝和移动
		RenderViewSingleCamera2D(const RenderViewSingleCamera2D&) = delete;
		RenderViewSingleCamera2D& operator=(const RenderViewSingleCamera2D&) = delete;
		RenderViewSingleCamera2D(RenderViewSingleCamera2D&&) = delete;
		RenderViewSingleCamera2D& operator=(RenderViewSingleCamera2D&&) = delete;

		void SetVPMat(const glm::mat2& matVP);
		void SetOffset(const glm::vec2& vec2Offset);

		const VPMatrixBuffer2D* GetTransBuffer();

		ConstBufferHandle GetViewTransBufferID(FlightFrameIndex nFlightIndex);
	};
} // namespace LT
