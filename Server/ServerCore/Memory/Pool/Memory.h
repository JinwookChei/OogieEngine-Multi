#pragma once
#include <new>
#include <vector>
#include <utility>
#include <cstddef>
#include <memory>
#include "CoreMacro.h"
#include "Types.h"
#include "Allocator.h"
#include "StlAllocator.h"     // MakeShared가 쓴다

class MemoryPool;
class Memory
{
public:
	static constexpr Int32 MAX_ALLOC_SIZE = 4096;

public:
	Memory();
	~Memory();

	Memory(const Memory&) = delete;
	Memory& operator=(const Memory&) = delete;

	void* Allocate(Int32 size);
	void Release(void* pPtr);

private:
	void AddPool(Int32 blockSize);
	
	std::vector<MemoryPool*> pools_;
	MemoryPool* poolTable_[MAX_ALLOC_SIZE + 1] = {nullptr};
};

/*
		[xnew / xdelete]
		new/delete 대신 쓰는 생성/해제 함수.
		"메모리 할당"과 "생성자 호출"을 분리해서, 할당기를 Allocator.h의 DefaultAllocator 한 곳에서만 바꿀 수 있게 한다.
*/
template<typename Type, typename... Args>
Type* xnew(Args&&... args)
{
	// 할당기들은 16바이트 정렬을 준다 (x64 malloc, StompAllocator). 확실히 만족하는 max_align_t(MSVC는 8) 이하 정렬만 허용하고, 그보다 큰 정렬을 요구하는 타입은 컴파일 단계에서 막는다
	STATIC_ASSERT(alignof(Type) <= alignof(std::max_align_t), "over-aligned type is not supported");

	// ① 메모리만 확보
	Type* pMemory = static_cast<Type*>(DefaultAllocator::Alloc(static_cast<Int32>(sizeof(Type))));

	// ② 확보한 주소 위에서 생성자만 호출 (placement new). 인자는 받은 그대로 전달한다
	new(pMemory) Type(std::forward<Args>(args)...);
	return pMemory;
}

template<typename Type>
void xdelete(Type* pObj)
{
	// delete nullptr과 같이 아무 일도 하지 않는다
	if (pObj == nullptr)
		return;

	// ① 소멸자를 직접 호출  ② 메모리 반납
	pObj->~Type();
	DefaultAllocator::Release(pObj);
}

/*
		[MakeShared]
		std::make_shared 대신 쓰는 SharedPtr 생성 함수.
		- std::allocate_shared + StlAllocator로 컨트롤 블록(참조 카운트)과 객체를 한 덩어리로, 한 번에 DefaultAllocator에서 받는다.
		  (StlAllocator<Type>은 "컨트롤 블록 + Type" 타입용 할당기로 rebind되어 쓰인다)
		- 강한 참조가 0이 되면 소멸자가 불리고, weak_ptr까지 0이 되어야 메모리가 반납된다 (한 덩어리라 따로 돌려줄 수 없다).
		- 컨트롤 블록이 실제 타입(Type)을 기억하므로, 부모 타입 SharedPtr로 옮겨 담아도 Type의 소멸자가 불린다.
		- 표준 라이브러리 안에서 생성자를 부르므로 Type의 생성자는 public이어야 한다.
		- xnew와 같이 CoreGlobal이 살아 있는 동안에만 쓴다 (Release는 GMemory를 쓴다).
*/
template<typename Type, typename... Args>
SharedPtr<Type> MakeShared(Args&&... args)
{
	return std::allocate_shared<Type>(StlAllocator<Type>(), std::forward<Args>(args)...);
}
