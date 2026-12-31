#include "pch.h"
#include "LockFreeStack.h"


void LockFreeStack::Push(SListNode *pNode)
{
    StackHead expected = head_.load();
    StackHead desired;
    desired.pNode_ = pNode;

    do
    {
        // CAS가 실패하면 expected가 최신 맨 위로 바뀌므로, 연결과 순번을 다시 맞춘다
        pNode->pNext_ = expected.pNode_;
        desired.tag_ = expected.tag_ + 1;
    } while (!head_.compare_exchange_weak(expected, desired));
}

SListNode *LockFreeStack::Pop()
{
    StackHead expected = head_.load();

    while (expected.pNode_ != nullptr)
    {
        StackHead desired;
        desired.pNode_ = expected.pNode_->pNext_;
        desired.tag_ = expected.tag_ + 1;

        if (head_.compare_exchange_weak(expected, desired))
        {
            return expected.pNode_;
        }
    }

    return nullptr;
}


/*
				[예전 버전: ABA 문제가 있는 코드] 비교용으로 남겨 둔다. 사용하지 않는다.
				CAS가 맨 위의 주소만 비교해서, A가 나갔다가 돌아온 것을 알아채지 못한다.
				  1. 스레드 1: Pop에서 맨 위 A와 다음 B를 읽고, CAS 직전에 멈춘다
				  2. 스레드 2: A와 B를 꺼내고 A만 다시 넣는다 (이제 A의 다음은 C)
				  3. 스레드 1: 맨 위가 A이므로 CAS가 성공하고, 스레드 2가 쓰는 B를 맨 위로 올린다
				  → 다음 Pop이 B를 또 내줘서 두 스레드가 같은 노드를 가진다
				해결: 아래 버전은 주소와 순번(tag_)을 함께 비교한다.
*/
// void LockFreeStack::Push(SListNode *pNode)
// {
//     SListNode *pExpected = pHead_.load();
//     do
// 	   {
// 	        pNode->pNext_ = pExpected;
// 	   } while (!pHead_.compare_exchange_weak(pExpected, pNode));
// }

// SListNode* LockFreeStack::Pop()
// {
//     SListNode *pExpected = pHead_.load();

//     while (pExpected != nullptr)
//     {
//         if(pHead_.compare_exchange_weak(pExpected, pExpected->pNext_))
//         {
//             return pExpected;
//         }
//     } 
// 
//     return nullptr;
// }