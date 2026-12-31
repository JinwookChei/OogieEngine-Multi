#pragma once
#include <new>
#include "Types.h"
#include "CoreMacro.h"
#include "LockFreeStack.h"     // SListNode

// MemoryPool.h와 같이 ServerCore 내부 전용이다. 공개 헤더(Memory.h)에서 include하지 않는다

// 블록과 데이터 주소의 정렬. x64 Linux의 malloc과 같은 16바이트
constexpr Int32 BLOCK_ALIGNMENT = 16;

/*
				[MemoryHeader]
				풀이 나눠 주는 블록의 맨 앞에 붙는 머리말.
				  [MemoryHeader][Data ...]
				  ^ 블록 시작    ^ 사용자에게 돌려주는 주소
				- 사용 중  : allocSize_에 헤더 포함 블록 크기를 적어 둔다 → 해제할 때 포인터만 받아도 어느 풀로 돌려보낼지 안다
				- 풀 안에서: SListNode의 pNext_로 다음 빈 블록을 가리킨다 → 노드를 따로 만들지 않는 연결 리스트
*/
struct alignas(BLOCK_ALIGNMENT) MemoryHeader : public SListNode
{
	MemoryHeader(Int32 size) : allocSize_(size) {}

	// 블록에 크기를 적고, 헤더 바로 뒤(데이터 시작) 주소를 돌려준다
	// 헤더는 메모리를 새로 받은 곳에서 이미 만들어 두었다. 여기서 생성자를 다시 부르면 pNext_까지 새로 써서,
	// LockFreeStack::Pop에서 늦게 pNext_를 읽는 다른 스레드와 부딪힌다 (data race)
	static void* AttachHeader(MemoryHeader* pHeader, Int32 size)
	{
		pHeader->allocSize_ = size;
		return pHeader + 1;     // MemoryHeader 1개(= sizeof(MemoryHeader) 바이트) 뒤
	}

	// 데이터 주소에서 MemoryHeader 1개만큼 앞으로 돌아가 헤더를 되찾는다
	static MemoryHeader* DetachHeader(void* pPtr)
	{
		return static_cast<MemoryHeader*>(pPtr) - 1;
	}

	Int32 allocSize_ = 0;
};

// 데이터 시작 주소(pHeader + 1)도 16바이트 정렬이 되려면 헤더 크기가 16의 배수여야 한다
STATIC_ASSERT(sizeof(MemoryHeader) % BLOCK_ALIGNMENT == 0, "MemoryHeader size must be a multiple of BLOCK_ALIGNMENT");
