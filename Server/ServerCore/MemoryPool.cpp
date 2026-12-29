#include "pch.h"
#include "MemoryPool.h"
#include <cstdlib>       // std::aligned_alloc, std::free

MemoryPool::MemoryPool(Int32 allocSize) : allocSize_(allocSize)
{
	// 블록 안에 최소한 헤더는 들어가야 한다
	ASSERT_CRASH(allocSize >= static_cast<Int32>(sizeof(MemoryHeader)));
}

MemoryPool::~MemoryPool()
{
	// 풀에서 쉬고 있는 블록만 해제한다 (사용 중인 블록은 Push되기 전까지 풀이 알 수 없다)
	while (pTop_ != nullptr)
	{
		MemoryHeader* pMemory = static_cast<MemoryHeader*>(pTop_);
		pTop_ = pTop_->pNext_;
		std::free(pMemory);
	}
}

void MemoryPool::Push(MemoryHeader* pPtr)
{
	// 사용 중인 블록은 allocSize_ > 0이다. 0이면 이미 풀에 있는 블록을 또 넣는 것(이중 해제)
	ASSERT_CRASH(pPtr->allocSize_ > 0);

	// "풀 안에 있음" 표시
	pPtr->allocSize_ = 0;

	{
		LockGuard guard(lock_);
		pPtr->pNext_ = pTop_;
		pTop_ = pPtr;
	}

	useCount_.fetch_sub(1);
	reserveCount_.fetch_add(1);
}

MemoryHeader* MemoryPool::Pop()
{
	MemoryHeader* pMemory = nullptr;
	{
		LockGuard guard(lock_);
		if (pTop_ != nullptr)
		{
			pMemory = static_cast<MemoryHeader*>(pTop_);
			pTop_ = pTop_->pNext_;
		}
	}

	if (pMemory == nullptr)
	{
		// 풀이 비었으면 새로 만든다. aligned_alloc은 크기가 정렬의 배수여야 하므로 올려서 요청한다
		const USize alignment = SLIST_ALIGNMENT;
		const USize requestSize = (allocSize_ + alignment - 1) / alignment * alignment;
		pMemory = static_cast<MemoryHeader*>(std::aligned_alloc(alignment, requestSize));
		ASSERT_CRASH(pMemory != nullptr);
	}
	else
	{
		// 풀에서 꺼낸 블록은 Push에서 0으로 표시해 둔 상태여야 한다
		ASSERT_CRASH(pMemory->allocSize_ == 0);
		reserveCount_.fetch_sub(1);
	}

	useCount_.fetch_add(1);
	return pMemory;
}
