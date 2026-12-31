#pragma once
#include "MemoryPool.h"

class LockFreeMemoryPool : public MemoryPool
{
public:
	LockFreeMemoryPool(Int32 allocSize) : MemoryPool(allocSize) {}
	~LockFreeMemoryPool() override;

protected:
	bool PushBlock(MemoryHeader* pBlock) override;
	MemoryHeader* PopBlock() override;

private:
	LockFreeStack stack_;
};
