#pragma once
#include <new>
#include "Types.h"
#include "CoreMacro.h"

/*
				MemoryPool.h는 ServerCore 내부 전용이다 (Memory.cpp, MemoryPool.cpp에서만 include).
				공개 헤더(Memory.h)에서 include하지 않아서 풀의 내부 구조가 바깥(GameServer)으로 퍼지지 않게 한다.
*/

// 블록과 데이터 주소의 정렬. x64 malloc과 같은 16바이트
constexpr Int32 SLIST_ALIGNMENT = 16;

// 풀 안에서 쉬는 블록끼리 잇는 단일 연결 리스트의 노드
struct SListNode
{
	SListNode* pNext_ = nullptr;
};

/*
				[MemoryHeader]
				풀이 나눠 주는 블록의 맨 앞에 붙는 머리말.
				  [MemoryHeader][Data ...]
				  ^ 블록 시작    ^ 사용자에게 돌려주는 주소
				- 사용 중  : allocSize_에 헤더 포함 블록 크기를 적어 둔다 → 해제할 때 포인터만 받아도 어느 풀로 돌려보낼지 안다
				- 풀 안에서: SListNode의 pNext_로 다음 빈 블록을 가리킨다 → 노드를 따로 만들지 않는 연결 리스트
*/
struct alignas(SLIST_ALIGNMENT) MemoryHeader : public SListNode
{
	explicit MemoryHeader(Int32 size) : allocSize_(size) {}

	// 블록 시작 주소에 헤더를 만들고, 헤더 바로 뒤(데이터 시작) 주소를 돌려준다
	static void* AttachHeader(MemoryHeader* pHeader, Int32 size)
	{
		new(pHeader) MemoryHeader(size);   // 메모리는 이미 있으므로 생성자만 호출 (placement new)
		return pHeader + 1;                // MemoryHeader 1개(= sizeof(MemoryHeader) 바이트) 뒤
	}

	// 데이터 주소에서 MemoryHeader 1개만큼 앞으로 돌아가 헤더를 되찾는다
	static MemoryHeader* DetachHeader(void* pPtr)
	{
		return static_cast<MemoryHeader*>(pPtr) - 1;
	}

	Int32 allocSize_ = 0;
};

// 데이터 시작 주소(pHeader + 1)도 16바이트 정렬이 되려면 헤더 크기가 16의 배수여야 한다
STATIC_ASSERT(sizeof(MemoryHeader) % SLIST_ALIGNMENT == 0, "MemoryHeader size must be a multiple of SLIST_ALIGNMENT");


/*
				[MemoryPool]
				같은 크기(allocSize_)의 블록만 모아 두는 풀.
				- Pop : 풀에서 쉬는 블록을 하나 꺼낸다. 없으면 새로 할당한다
				- Push: 다 쓴 블록을 해제하지 않고 풀에 넣어 다음 Pop에서 재사용한다
				리스트 조작을 Mutex로 보호하므로 여러 스레드가 동시에 Push/Pop 할 수 있다.
				TODO(Linux 이식): Windows의 lock-free SLIST를 임시로 Mutex로 대신했다. 직접 만든 lock-free 스택으로 교체한다.
*/
class MemoryPool
{
public:
	// allocSize: 블록 하나의 전체 크기 (MemoryHeader 포함)
	explicit MemoryPool(Int32 allocSize);
	~MemoryPool();

	// 사용하는 쪽에서 AttachHeader로 헤더를 붙인 블록만 받는다
	void Push(MemoryHeader* pPtr);

	// 헤더가 아직 붙지 않은 블록을 돌려준다 (사용하는 쪽에서 AttachHeader)
	MemoryHeader* Pop();

	Int32 GetAllocSize() const { return allocSize_; }
	Int32 GetUseCount() const { return useCount_.load(); }
	Int32 GetReserveCount() const { return reserveCount_.load(); }

private:
	Mutex lock_;                       // pTop_ 리스트 보호
	SListNode* pTop_ = nullptr;        // 빈 블록 리스트의 맨 위
	Int32 allocSize_ = 0;
	Atomic<Int32> useCount_ = 0;       // 밖에서 사용 중인 블록 수
	Atomic<Int32> reserveCount_ = 0;   // 풀 안에서 쉬는 블록 수
};
