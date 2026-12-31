#include "pch.h"
#include "LockFreeMemoryPool.h"

LockFreeMemoryPool::~LockFreeMemoryPool()
{
	while (true)
	{
		MemoryHeader* pBlock = static_cast<MemoryHeader*>(stack_.Pop());
		if(pBlock == nullptr) 
			break;
		FreeBlock(pBlock);
	}
}

bool LockFreeMemoryPool::PushBlock(MemoryHeader* pBlock)
{
	// pBlock 널 체크;
	ASSERT_CRASH(pBlock != nullptr);
	stack_.Push(pBlock);
	return true;
}

MemoryHeader* LockFreeMemoryPool::PopBlock()
{
	return static_cast<MemoryHeader*>(stack_.Pop());
}
