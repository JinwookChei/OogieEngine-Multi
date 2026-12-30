#include "pch.h"
#include "MutexMemoryPool.h"

MutexMemoryPool::~MutexMemoryPool()
{
	// 풀에서 쉬고 있는 블록만 해제한다 (사용 중인 블록은 Push되기 전까지 풀이 알 수 없다)
	while (pTop_ != nullptr)
	{
		MemoryHeader* pBlock = static_cast<MemoryHeader*>(pTop_);
		pTop_ = pTop_->pNext_;
		FreeBlock(pBlock);
	}
}

bool MutexMemoryPool::PushBlock(MemoryHeader* pBlock)
{
	LockGuard guard(lock_);
	pBlock->pNext_ = pTop_;
	pTop_ = pBlock;
	return true;
}

MemoryHeader* MutexMemoryPool::PopBlock()
{
	LockGuard guard(lock_);
	if (pTop_ == nullptr)
		return nullptr;

	MemoryHeader* pBlock = static_cast<MemoryHeader*>(pTop_);
	pTop_ = pTop_->pNext_;
	return pBlock;
}
