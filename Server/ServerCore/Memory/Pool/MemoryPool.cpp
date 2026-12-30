#include "pch.h"
#include "MemoryPool.h"
#include "MallocMemoryPool.h"
#include "MutexMemoryPool.h"
#include <cstdlib>       // std::aligned_alloc, std::free

MemoryPool* MemoryPool::Create(MemoryPoolType type, Int32 allocSize)
{
	switch (type)
	{
	case MemoryPoolType::Malloc:
		return new MallocMemoryPool(allocSize);
	case MemoryPoolType::Mutex:
		return new MutexMemoryPool(allocSize);
	}

	CRASH("UNKNOWN_MEMORY_POOL_TYPE");
	return nullptr;
}

MemoryPool::MemoryPool(Int32 allocSize) : allocSize_(allocSize)
{
	// 블록 안에 최소한 헤더는 들어가야 한다
	ASSERT_CRASH(allocSize >= static_cast<Int32>(sizeof(MemoryHeader)));
}

void MemoryPool::Push(MemoryHeader* pPtr)
{
	// 사용 중인 블록은 allocSize_ > 0이다. 0이면 이미 풀에 있는 블록을 또 넣는 것(이중 해제)
	ASSERT_CRASH(pPtr->allocSize_ > 0);

	// "풀 안에 있음" 표시. 보관하는 순간 다른 스레드가 가져갈 수 있으므로 그 전에 적는다
	pPtr->allocSize_ = 0;

	if (PushBlock(pPtr))
		reserveCount_.fetch_add(1);
	else
		FreeBlock(pPtr);

	useCount_.fetch_sub(1);
}

MemoryHeader* MemoryPool::Pop()
{
	MemoryHeader* pMemory = PopBlock();

	if (pMemory == nullptr)
	{
		pMemory = AllocateBlock();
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

MemoryHeader* MemoryPool::AllocateBlock() const
{
	// aligned_alloc은 크기가 정렬의 배수여야 하므로 올려서 요청한다
	const USize alignment = BLOCK_ALIGNMENT;
	const USize requestSize = (allocSize_ + alignment - 1) / alignment * alignment;
	MemoryHeader* pBlock = static_cast<MemoryHeader*>(std::aligned_alloc(alignment, requestSize));
	ASSERT_CRASH(pBlock != nullptr);
	return pBlock;
}

void MemoryPool::FreeBlock(MemoryHeader* pBlock)
{
	std::free(pBlock);
}
