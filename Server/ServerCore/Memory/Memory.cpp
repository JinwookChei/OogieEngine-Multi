#include "pch.h"
#include "MemoryPool.h"
#include "Memory.h"
#include <cstdlib>       // std::aligned_alloc, std::free

// 크기별 풀 48개를 만든다. 작은 크기는 촘촘하게, 큰 크기는 넓은 간격으로 둔다
Memory::Memory()
{
	pools_.reserve(48);

	// ① 32 ~ 1024 : 32바이트 간격 (32개)
	for (Int32 blockSize = 32; blockSize <= 1024; blockSize+=32)
		AddPool(blockSize);

	// ② 1152 ~ 2048 : 128바이트 간격 (8개)
	for (Int32 blockSize = 1152; blockSize <= 2048; blockSize += 128)
		AddPool(blockSize);

	// ③ 2304 ~ 4096 : 256바이트 간격 (8개)
	for (Int32 blockSize = 2304; blockSize <= 4096; blockSize += 256)
		AddPool(blockSize);

	// ④ 마지막 풀이 MAX_ALLOC_SIZE여야 poolTable_의 끝까지 빈칸 없이 채워진다
	ASSERT_CRASH(pools_.back()->GetAllocSize() == MAX_ALLOC_SIZE);
}

Memory::~Memory()
{
	// poolTable_에는 같은 풀이 여러 번 들어 있으므로, 풀이 하나씩만 있는 pools_로 해제한다
	for (MemoryPool* pPool : pools_)
		delete pPool;
}

// size바이트를 쓸 수 있는 메모리를 돌려준다. 실제로는 앞에 헤더를 붙인 블록을 받는다
//   [MemoryHeader][Data ... size바이트]
//   ^ pHeader      ^ 돌려주는 주소
void* Memory::Allocate(Int32 size)
{
	// ① 크기 검사. 헤더를 더했을 때 Int32를 넘는 크기도 막는다
	ASSERT_CRASH(size > 0);
	const Int32 headerSize = static_cast<Int32>(sizeof(MemoryHeader));
	ASSERT_CRASH(size <= INT32_MAX - headerSize);

	// ② 블록 크기 = 헤더 + 데이터. 풀은 이 크기로 고른다
	MemoryHeader* pHeader = nullptr;
	Int32 blockSize = size + headerSize;

	// ③ 블록을 받는다
	if (blockSize > MAX_ALLOC_SIZE)
	{
		// ③-1 풀 크기를 넘는 블록은 직접 할당한다
		// 데이터 주소의 16바이트 정렬을 지키려고 같은 정렬로 받는다
		// aligned_alloc은 크기가 정렬의 배수여야 하므로 올려서 요청한다 (USize로 계산해 Int32를 넘지 않는다)
		const USize alignment = BLOCK_ALIGNMENT;
		const USize requestSize = (blockSize + alignment - 1) / alignment * alignment;
		pHeader = static_cast<MemoryHeader*>(std::aligned_alloc(alignment, requestSize));
		ASSERT_CRASH(pHeader != nullptr);

		// 풀을 거치지 않으므로 헤더를 여기서 만든다 (placement new)
		new(pHeader) MemoryHeader(0);
	}
	else
	{
		// ③-2 크기에 맞는 풀에서 꺼낸다 (풀이 비어 있으면 풀이 새로 할당한다)
		pHeader = poolTable_[blockSize]->Pop();
	}

	// ④ 헤더에 블록 크기를 적고, 헤더 바로 뒤의 데이터 주소를 돌려준다
	return MemoryHeader::AttachHeader(pHeader, blockSize);
}

// Allocate가 돌려준 주소를 반납한다. 크기는 받지 않고 헤더에서 읽는다
void Memory::Release(void* pPtr)
{
	ASSERT_CRASH(pPtr != nullptr);

	// ① 데이터 주소에서 헤더만큼 앞으로 가서 헤더를 찾고, 적어 둔 블록 크기를 읽는다
	MemoryHeader* pHeader = MemoryHeader::DetachHeader(pPtr);
	Int32 blockSize = pHeader->allocSize_;
	ASSERT_CRASH(blockSize > 0);   // 0이면 이미 풀에 반납한 블록이다 (이중 해제)

	// ② Allocate와 같은 기준으로 경로를 고른다. 할당한 곳으로 돌려줘야 한다
	if (blockSize > MAX_ALLOC_SIZE)
	{
		// ②-1 직접 할당한 블록은 바로 해제한다
		// aligned_alloc이 준 주소는 데이터가 아니라 헤더 주소다
		std::free(pHeader);
	}
	else
	{
		// ②-2 꺼냈던 풀에 돌려준다
		poolTable_[blockSize]->Push(pHeader);
	}
}

// blockSize짜리 풀을 하나 만들고, 이 풀이 맡을 크기를 poolTable_에 적는다
//   예: 32짜리 다음에 64짜리를 추가하면 poolTable_[33] ~ [64]가 64짜리 풀을 가리킨다
void Memory::AddPool(Int32 blockSize)
{
	// ① 맡을 범위의 시작 = 바로 앞 풀의 크기 + 1 (첫 풀은 1부터)
	Int32 startIndex = 1;
	if (!pools_.empty())
		startIndex = pools_.back()->GetAllocSize()+1;

	// ② 풀을 만들어 목록에 넣는다. 해제는 소멸자가 pools_로 한다
	MemoryPool* pPool = MemoryPool::Create(DEFAULT_MEMORY_POOL_TYPE, blockSize);
	pools_.push_back(pPool);

	// ③ 시작부터 blockSize까지 모든 칸이 이 풀을 가리키게 한다
	for (Int32 index = startIndex; index <= blockSize; ++index)
		poolTable_[index] = pPool;
}
