#pragma once
#include "Buffer.h"
#include "IBindable.h"

namespace LT {
	class ConstBuffer : public Buffer , public IBindable{
		friend class BufferManager;

	protected:
		// 通过Device::mapMemory获取的指针
		void* m_pMapped;

	protected:
		ConstBuffer(BufferID id);
		ConstBuffer(BufferID id, size_t nSize, const void* pBuffer);

		ConstBuffer(const ConstBuffer&) = delete;
		ConstBuffer(ConstBuffer&&) = delete;

		ConstBuffer& operator = (const ConstBuffer&) = delete;
		ConstBuffer& operator = (ConstBuffer&&) = delete;
		
		~ConstBuffer();

	public:

		void UpdateDataToGPU() override;

		// 内存数据同步到GPU
		void UpdateConstBuffer();
		// 写数据到CPU的缓存备份
		void UpdateConstBuffer(const void* pData);
		// 写数据到CPU的缓存备份
		void UpdateConstBuffer(const void* pData, size_t nOffset, size_t nSize);
		void SetBufferData(const void* pData, size_t nSize, size_t nOffset) override;
		// 如果尺寸不同 则重建
		// 更新CPU数据并同步到Device
		void RebuildBuffer(const void* pData, size_t nSize) override;
	public:
		// IBindable

		void Bind(BindTarget nTarget) override;
		void Unbind() override;
	};


} // namespace LT
