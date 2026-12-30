#include "pch.h"
#include "Allocator.h"
#include <cstdlib>
#include <sys/mman.h>     // mmap, mprotect, munmap


void* BaseAllocator::Alloc(Int32 size)
{
	return ::malloc(size);
}

void BaseAllocator::Release(void* pPtr)
{
	::free(pPtr);
}


void* StompAllocator::Alloc(Int32 size)
{
	// 아래 올림 계산(size + PAGE_SIZE - 1 까지)이 int32를 넘지 않도록 상한도 확인한다
	ASSERT_CRASH(size > 0 && size <= INT32_MAX - PAGE_SIZE);

	// ① size를 ALIGNMENT(16)의 배수로 올린다 (값 + 단위 - 1) / 단위 * 단위
	const Int32 alignedSize = (size + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT;

	// ②③ alignedSize를 PAGE_SIZE(4096)의 배수로 올린다 = 데이터 페이지 전체 크기
	const Int32 totalSize = (alignedSize + PAGE_SIZE - 1) / PAGE_SIZE * PAGE_SIZE;

	// ④ 데이터 끝을 페이지 끝에 붙이기 위한 앞쪽 빈 공간 (항상 PAGE_SIZE 미만)
	const Int32 offset = totalSize - alignedSize;

	// ⑤ mmap에 요청할 크기. 데이터 앞뒤로 한 페이지씩 더 받는다
	//    [크기 기록 1페이지][데이터 totalSize][가드 1페이지]
	const USize mapSize = PAGE_SIZE + static_cast<USize>(totalSize) + PAGE_SIZE;

	// ⑥ 페이지 단위로 메모리를 받는다
	void* pBase = ::mmap(nullptr, mapSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	ASSERT_CRASH(pBase != MAP_FAILED);     // 실패 값은 nullptr이 아니라 MAP_FAILED((void*)-1)다

	// ⑦ 맨 앞 페이지에 전체 크기를 적는다. munmap은 크기를 직접 넘겨야 하기 때문이다
	USize* pHead = static_cast<USize*>(pBase);
	*pHead = mapSize;

	// ⑧ 데이터 바로 뒤 페이지를 접근 금지로 만든다. 옆에 다른 할당이 있어도 넘치는 순간 크래시가 난다
	void* pGuard = static_cast<Int8*>(pBase) + PAGE_SIZE + totalSize;
	Int32 ret = ::mprotect(pGuard, PAGE_SIZE, PROT_NONE);
	ASSERT_CRASH(ret == 0);

	// ⑨ 크기 기록 페이지를 건너뛰고, 데이터 끝이 가드 페이지에 닿도록 offset만큼 뒤의 주소를 돌려준다
	return PAGE_SIZE + static_cast<Int8*>(pBase) + offset;
}

void StompAllocator::Release(void* pPtr)
{
	if (pPtr == nullptr)
		return;

	// 4KB 경계에서 얼마나 떨어져 있는지 (= Alloc의 offset)
	const UIntPtr remainder = reinterpret_cast<UIntPtr>(pPtr) % PAGE_SIZE;

	// 그만큼 앞으로 돌아가면 데이터 첫 페이지의 시작 주소
	void* pBase = static_cast<Int8*>(pPtr) - remainder;

	// 한 페이지 더 앞이 크기 기록 페이지 = mmap이 돌려준 주소
	void* pHead = static_cast<Int8*>(pBase) - PAGE_SIZE;

	// 전체 크기는 munmap 전에 읽는다. 반납하면 이 페이지도 사라진다
	USize mapSize = *(static_cast<USize*>(pHead));

	// 크기 기록, 데이터, 가드 페이지를 한 번에 반납한다 (mapSize는 이미 앞뒤 페이지를 포함한 크기)
	const int res = ::munmap(pHead, mapSize);
	ASSERT_CRASH(res == 0);
}

void* PoolAllocator::Alloc(Int32 size)
{
	return GMemory->Allocate(size);
}

void PoolAllocator::Release(void* pPtr)
{
	if (pPtr == nullptr)
		return;

	GMemory->Release(pPtr);
}
