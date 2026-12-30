#pragma once
#include "MemoryPool.h"

/*
				[MallocMemoryPool]
				블록을 보관하지 않는 풀. Pop마다 새로 할당하고 Push마다 바로 해제한다.
				풀에 보관하는 방식이 실제로 이득인지 비교하는 기준으로 쓴다.
*/
class MallocMemoryPool : public MemoryPool
{
public:
	explicit MallocMemoryPool(Int32 allocSize) : MemoryPool(allocSize) {}

protected:
	// 보관하지 않으므로 부모가 바로 해제한다
	bool PushBlock(MemoryHeader*) override { return false; }

	// 보관한 블록이 없으므로 부모가 항상 새로 할당한다
	MemoryHeader* PopBlock() override { return nullptr; }
};
