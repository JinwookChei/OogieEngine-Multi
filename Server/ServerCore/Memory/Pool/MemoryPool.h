#pragma once
#include "Types.h"
#include "CoreMacro.h"
#include "MemoryHeader.h"

/*
				MemoryPool.h는 ServerCore 내부 전용이다 (Memory.cpp, ObjectPool.cpp, 풀 구현 파일에서만 include).
				공개 헤더(Memory.h)에서 include하지 않아서 풀의 내부 구조가 바깥(GameServer)으로 퍼지지 않게 한다.
*/

// 풀이 빈 블록을 다루는 방법. MemoryPool::Create에서 고른다
enum class MemoryPoolType
{
	Malloc,      // 보관하지 않는다. 매번 할당하고 해제한다 (보관은 malloc에 맡긴다)
	Mutex,       // 빈 블록 리스트를 Mutex로 보호한다
	LockFree,    // 빈 블록 리스트를 락 없이 CAS로 관리한다 (LockFreeStack)
};

// Memory와 ObjectPool이 쓰는 종류. 이 값만 바꾸면 서버 전체의 풀이 바뀐다
// 측정에서 Malloc이 셋 중 가장 빨랐다. 다른 두 종류는 모든 스레드가 맨 위 포인터 하나를 함께 고쳐서 느리다
constexpr MemoryPoolType DEFAULT_MEMORY_POOL_TYPE = MemoryPoolType::Malloc;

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

	// 개수는 Debug에서만 센다. 모든 스레드가 함께 고치는 변수라 Release에서는 속도를 크게 떨어뜨린다
	// Release에는 이 함수가 없다. 항상 0을 돌려주면 "누수 없음"으로 잘못 읽을 수 있기 때문이다
#ifdef _DEBUG
	Int32 GetUseCount() const { return useCount_.load(); }
	Int32 GetReserveCount() const { return reserveCount_.load(); }
#endif

protected:
	MemoryPool(Int32 allocSize);

	// 블록을 보관하면 true. false를 돌려주면 부모가 블록을 해제한다
	virtual bool PushBlock(MemoryHeader* pBlock) = 0;

	// 보관 중인 블록을 하나 꺼낸다. 없으면 nullptr → 부모가 새로 할당한다
	virtual MemoryHeader* PopBlock() = 0;

	MemoryHeader* AllocateBlock() const;
	static void FreeBlock(MemoryHeader* pBlock);

private:
	Int32 allocSize_ = 0;
#ifdef _DEBUG
	Atomic<Int32> useCount_ = 0;       // 밖에서 사용 중인 블록 수
	Atomic<Int32> reserveCount_ = 0;   // 풀 안에서 쉬는 블록 수
#endif
};
