#pragma once
#include <new>
#include "Types.h"
#include "CoreMacro.h"
#include "LockFreeStack.h"

/*
				MemoryPool.h는 ServerCore 내부 전용이다 (Memory.cpp, ObjectPool.cpp, 풀 구현 파일에서만 include).
				공개 헤더(Memory.h)에서 include하지 않아서 풀의 내부 구조가 바깥(GameServer)으로 퍼지지 않게 한다.
*/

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
STATIC_ASSERT(sizeof(MemoryHeader) % BLOCK_ALIGNMENT == 0, "MemoryHeader size must be a multiple of BLOCK_ALIGNMENT");


// 풀이 빈 블록을 다루는 방법. MemoryPool::Create에서 고른다
enum class MemoryPoolType
{
	Malloc,      // 보관하지 않는다. 매번 할당하고 해제한다 (비교 기준)
	Mutex,       // 빈 블록 리스트를 Mutex로 보호한다
};

// Memory와 ObjectPool이 쓰는 종류. 이 값만 바꾸면 서버 전체의 풀이 바뀐다
constexpr MemoryPoolType DEFAULT_MEMORY_POOL_TYPE = MemoryPoolType::Mutex;

/*
				[MemoryPool]
				같은 크기(allocSize_)의 블록만 나눠 주는 풀의 부모 클래스.
				- Pop : 보관 중인 블록을 하나 꺼낸다. 없으면 새로 할당한다
				- Push: 다 쓴 블록을 돌려받는다. 보관하지 않는 종류면 바로 해제한다
				이중 해제 검사, 개수 세기, 할당과 해제는 여기에서 한 번만 구현한다.
				"빈 블록을 어떻게 보관하는가"만 종류마다 달라서 자식 클래스가 PushBlock/PopBlock으로 구현한다.

				⚠️ 보관 중인 블록은 자식의 소멸자가 해제한다.
				   부모 소멸자가 실행될 때는 자식이 이미 소멸되어 PopBlock을 부를 수 없다.
*/
class MemoryPool
{
public:
	// allocSize: 블록 하나의 전체 크기 (MemoryHeader 포함). 만든 풀은 delete로 해제한다
	static MemoryPool* Create(MemoryPoolType type, Int32 allocSize);

	virtual ~MemoryPool() = default;

	MemoryPool(const MemoryPool&) = delete;
	MemoryPool& operator=(const MemoryPool&) = delete;

	// 사용하는 쪽에서 AttachHeader로 헤더를 붙인 블록만 받는다
	void Push(MemoryHeader* pPtr);

	// 헤더가 아직 붙지 않은 블록을 돌려준다 (사용하는 쪽에서 AttachHeader)
	MemoryHeader* Pop();

	Int32 GetAllocSize() const { return allocSize_; }
	Int32 GetUseCount() const { return useCount_.load(); }
	Int32 GetReserveCount() const { return reserveCount_.load(); }

protected:
	explicit MemoryPool(Int32 allocSize);

	// 블록을 보관하면 true. false를 돌려주면 부모가 블록을 해제한다
	virtual bool PushBlock(MemoryHeader* pBlock) = 0;

	// 보관 중인 블록을 하나 꺼낸다. 없으면 nullptr → 부모가 새로 할당한다
	virtual MemoryHeader* PopBlock() = 0;

	MemoryHeader* AllocateBlock() const;
	static void FreeBlock(MemoryHeader* pBlock);

private:
	Int32 allocSize_ = 0;
	Atomic<Int32> useCount_ = 0;       // 밖에서 사용 중인 블록 수
	Atomic<Int32> reserveCount_ = 0;   // 풀 안에서 쉬는 블록 수
};
