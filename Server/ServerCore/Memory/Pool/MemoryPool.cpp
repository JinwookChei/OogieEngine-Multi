#include "pch.h"
#include "MemoryPool.h"
#include "MallocMemoryPool.h"
#include "MutexMemoryPool.h"
#include "LockFreeMemoryPool.h"
#include <cstdlib>       // std::aligned_alloc, std::free
#include <new>           // placement new

// 종류에 맞는 자식 풀을 만들어 부모 포인터로 돌려준다. 쓰는 쪽은 어떤 종류인지 몰라도 된다
MemoryPool* MemoryPool::Create(MemoryPoolType type, Int32 allocSize)
{
	switch (type)
	{
	case MemoryPoolType::Malloc:
		return new MallocMemoryPool(allocSize);
	case MemoryPoolType::Mutex:
		return new MutexMemoryPool(allocSize);
	case MemoryPoolType::LockFree:
		return new LockFreeMemoryPool(allocSize);
	}
	// 새 종류를 만들고 case를 추가하지 않으면 여기로 온다
	CRASH("UNKNOWN_MEMORY_POOL_TYPE");
	return nullptr;
}

MemoryPool::MemoryPool(Int32 allocSize) : allocSize_(allocSize)
{
	// 블록 안에 최소한 헤더는 들어가야 한다
	ASSERT_CRASH(allocSize >= static_cast<Int32>(sizeof(MemoryHeader)));
}

// 다 쓴 블록을 돌려받는다
void MemoryPool::Push(MemoryHeader* pPtr)
{
	// ① 이중 해제 검사. 사용 중인 블록은 allocSize_ > 0이다. 0이면 이미 풀에 있는 블록을 또 넣는 것이다
	ASSERT_CRASH(pPtr->allocSize_ > 0);

	// ② "풀 안에 있음" 표시. 보관하는 순간 다른 스레드가 가져갈 수 있으므로 그 전에 적는다
	pPtr->allocSize_ = 0;

	// ③ 보관은 자식이 한다. 보관하지 않는 종류(false)면 여기서 해제한다
	// 보관한 뒤(true)에는 pPtr을 쓰지 않는다. 다른 스레드가 이미 가져갔을 수 있다
	const bool stored = PushBlock(pPtr);
	if (stored == false)
		FreeBlock(pPtr);

	// ④ 개수를 고친다 (Debug에서만)
#ifdef _DEBUG
	if (stored)
		reserveCount_.fetch_add(1);
	useCount_.fetch_sub(1);
#endif
}

// 블록을 하나 내준다. 크기를 적는 일(AttachHeader)은 받는 쪽이 한다
MemoryHeader* MemoryPool::Pop()
{
	// ① 보관 중인 블록이 있는지 자식에게 묻는다
	MemoryHeader* pMemory = PopBlock();

	if (pMemory == nullptr)
	{
		// ②-1 없으면 새로 할당한다
		pMemory = AllocateBlock();
	}
	else
	{
		// ②-2 있으면 그 블록을 다시 쓴다. 풀에서 꺼낸 블록은 Push에서 0으로 표시해 둔 상태여야 한다
		ASSERT_CRASH(pMemory->allocSize_ == 0);
#ifdef _DEBUG
		reserveCount_.fetch_sub(1);
#endif
	}

	// ③ 사용 중인 블록 수를 늘린다 (Debug에서만)
#ifdef _DEBUG
	useCount_.fetch_add(1);
#endif
	return pMemory;
}

// 블록 하나를 새로 할당하고 헤더를 만든다
MemoryHeader* MemoryPool::AllocateBlock() const
{
	// ① 크기를 정한다. aligned_alloc은 크기가 정렬의 배수여야 하므로 올려서 요청한다
	const USize alignment = BLOCK_ALIGNMENT;
	const USize requestSize = (allocSize_ + alignment - 1) / alignment * alignment;

	// ② 16의 배수 주소로 메모리를 받는다
	MemoryHeader* pBlock = static_cast<MemoryHeader*>(std::aligned_alloc(alignment, requestSize));
	ASSERT_CRASH(pBlock != nullptr);

	// ③ 헤더는 여기서 한 번만 만든다 (placement new). 아직 다른 스레드가 볼 수 없는 블록이라 안전하다
	new(pBlock) MemoryHeader(0);
	return pBlock;
}

// AllocateBlock으로 받은 블록을 해제한다 (aligned_alloc은 free로 해제한다)
void MemoryPool::FreeBlock(MemoryHeader* pBlock)
{
	std::free(pBlock);
}
