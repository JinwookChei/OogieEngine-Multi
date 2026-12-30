#include "pch.h"
#include "MemoryPool.h"
#include "Memory.h"
#include <cstdlib>       // std::aligned_alloc, std::free

Memory::Memory()
{
	pools_.reserve(48);
	for (Int32 blockSize = 32; blockSize <= 1024; blockSize+=32)
		AddPool(blockSize);

	for (Int32 blockSize = 1152; blockSize <= 2048; blockSize += 128)
		AddPool(blockSize);

	for (Int32 blockSize = 2304; blockSize <= 4096; blockSize += 256)
		AddPool(blockSize);

	// 마지막 풀이 MAX_ALLOC_SIZE여야 poolTable_의 끝까지 빈칸 없이 채워진다
	ASSERT_CRASH(pools_.back()->GetAllocSize() == MAX_ALLOC_SIZE);
}

Memory::~Memory()
{
	for (MemoryPool* pPool : pools_)
		delete pPool;
}

void* Memory::Allocate(Int32 size)
{
	ASSERT_CRASH(size > 0);
	const Int32 headerSize = static_cast<Int32>(sizeof(MemoryHeader));
	ASSERT_CRASH(size <= INT32_MAX - headerSize);

	MemoryHeader* pHeader = nullptr;
	Int32 blockSize = size + headerSize;

	// 풀 크기를 넘는 블록은 직접 할당한다.
	if (blockSize > MAX_ALLOC_SIZE)
	{
		// 데이터 주소의 16바이트 정렬을 지키려고 같은 정렬로 받는다
		// aligned_alloc은 크기가 정렬의 배수여야 하므로 올려서 요청한다 (USize로 계산해 Int32를 넘지 않는다)
		const USize alignment = BLOCK_ALIGNMENT;
		const USize requestSize = (blockSize + alignment - 1) / alignment * alignment;
		pHeader = static_cast<MemoryHeader*>(std::aligned_alloc(alignment, requestSize));
		ASSERT_CRASH(pHeader != nullptr);
	}
	else
	{
		pHeader = poolTable_[blockSize]->Pop();
	}

	return MemoryHeader::AttachHeader(pHeader, blockSize);
}

void Memory::Release(void* pPtr)
{
	ASSERT_CRASH(pPtr != nullptr);

	MemoryHeader* pHeader = MemoryHeader::DetachHeader(pPtr);
	Int32 blockSize = pHeader->allocSize_;
	ASSERT_CRASH(blockSize > 0);

	// Allocate와 같은 기준으로 경로를 고른다. 할당한 곳으로 돌려줘야 한다
	if (blockSize > MAX_ALLOC_SIZE)
	{
		// aligned_alloc이 준 주소는 데이터가 아니라 헤더 주소다
		std::free(pHeader);
	}
	else
	{
		poolTable_[blockSize]->Push(pHeader);
	}
}

void Memory::AddPool(Int32 blockSize)
{
	Int32 startIndex = 1;
	if (!pools_.empty())
		startIndex = pools_.back()->GetAllocSize()+1;

	MemoryPool* pPool = MemoryPool::Create(DEFAULT_MEMORY_POOL_TYPE, blockSize);
	pools_.push_back(pPool);

	for (Int32 index = startIndex; index <= blockSize; ++index)
		poolTable_[index] = pPool;
}
