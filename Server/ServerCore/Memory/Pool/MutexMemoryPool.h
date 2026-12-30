#pragma once
#include "MemoryPool.h"

/*
				[MutexMemoryPool]
				빈 블록을 단일 연결 리스트에 보관하고, 리스트를 Mutex로 보호하는 풀.
				마지막에 넣은 블록이 먼저 나온다. 한 번에 한 스레드만 리스트를 다룬다.
*/
class MutexMemoryPool : public MemoryPool
{
public:
	explicit MutexMemoryPool(Int32 allocSize) : MemoryPool(allocSize) {}
	~MutexMemoryPool() override;

protected:
	bool PushBlock(MemoryHeader* pBlock) override;
	MemoryHeader* PopBlock() override;

private:
	Mutex lock_;                       // pTop_ 리스트 보호
	SListNode* pTop_ = nullptr;        // 빈 블록 리스트의 맨 위
};
