#pragma once
#include "Types.h"
#include "CoreMacro.h"

// 풀 안에서 쉬는 블록끼리 잇는 단일 연결 리스트의 노드
struct SListNode
{
	// 한 스레드가 Pop에서 읽는 동안 다른 스레드가 같은 노드를 Push하며 쓸 수 있어서 Atomic이다
	Atomic<SListNode*> pNext_ = nullptr;
};

// 스택의 맨 위. 주소와 순번을 한 번의 CAS로 함께 비교하고 바꾼다
// 맨 위가 바뀔 때마다 tag_를 1 올려서, 같은 주소가 돌아와도 그사이 바뀐 것을 알아챈다 (ABA 방지)
struct StackHead
{
	SListNode* pNode_ = nullptr;
	UInt64 tag_ = 0;
};

STATIC_ASSERT_SIZE(StackHead, 16);

/*
				[LockFreeStack]
				여러 스레드가 락 없이 Push/Pop 하는 스택 (마지막에 넣은 노드가 먼저 나온다).
				- 노드를 만들거나 해제하지 않는다. 노드의 메모리는 넣는 쪽이 관리한다
				- 다른 스레드가 Pop 하는 동안 노드의 메모리를 해제하면 안 된다 (Pop이 pNext_를 읽는다)
*/

class LockFreeStack
{
public:
	void Push(SListNode* pNode);

	// 비어 있으면 nullptr을 돌려준다
	SListNode* Pop();

private:
	Atomic<StackHead> head_;
};

// [예전 버전: ABA 문제가 있는 코드] 맨 위의 주소만 저장한다. 설명은 LockFreeStack.cpp에 있다
// class LockFreeStack
// {
// public:
//     void Push(SListNode* pNode);
//     SListNode* Pop();

// private:
//     Atomic<SListNode*> pHead_ = nullptr;
// };