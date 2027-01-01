#include "pch.h"
#include <thread>
#include <chrono>
#include <algorithm>      // count
#include <vector>
#include <map>
#include <fstream>
#include <csignal>        // signal, SIGSEGV
#include <unistd.h>       // fork, _exit
#include <sys/wait.h>     // waitpid
#include <cerrno>
#include <fcntl.h>        // fcntl
#include <sys/resource.h> // setrlimit
#include <sys/socket.h>   // getsockopt
#include <netinet/in.h>   // IPPROTO_TCP, sockaddr_in
#include <netinet/tcp.h>  // TCP_NODELAY
#include <poll.h>         // poll
#include <sys/epoll.h>    // EPOLLIN
#include <cstdio>         // sscanf
#include <sys/time.h>     // setitimer
#include "ThreadManager.h"
#include "Lock.h"
#include "Memory.h"
#include "LockFreeStack.h"
#include "MemoryPool.h"
#include "MutexMemoryPool.h"
#include "ObjectPool.h"
#include "SocketUtils.h"
#include "NetAddress.h"
#include "EpollCore.h"
#include "Listener.h"
#include "Session.h"
#include "Test.h"


void ThreadRace()
{
	int threadNum = 4;
	int repeatCnt = 1000000;

	Int32 v1 = 0;
	Int32 v2 = 0;
	Mutex m;

	for (int i = 0; i < threadNum; ++i)
	{
		GThreadManager->Launch([&]() 
			{
				for(int j = 0; j < repeatCnt; ++j)
				{ 
					LockGuard lg(m);
					v1 += 1;
					v2 += 1;
				}
			});
	}
	GThreadManager->Join();
	
	std::cout << v1 << " " << v2 << std::endl;
}

void WriteLockCounter()
{
	Lock lck1;
	lck1.WriteLock("Hello1");
	lck1.WriteLock("Hello2");


	lck1.WriteUnlock("Bye");
	lck1.WriteUnlock("Bye");
}


/*
	[Lock / DeadLockProfiler 테스트]
*/
void LockReentrancy()
{
	Lock lock;

	// Lock과 Unlock에는 같은 이름을 넘긴다 (Profiler가 이름으로 락을 구분한다)
	lock.WriteLock("Reentrancy");
	lock.WriteLock("Reentrancy");     // Write 재진입 → writeCount_ = 2
	lock.ReadLock("Reentrancy");      // Write → Read 허용

	// 잡은 역순으로 해제한다
	lock.ReadUnlock("Reentrancy");
	lock.WriteUnlock("Reentrancy");
	lock.WriteUnlock("Reentrancy");   // writeCount_ = 0 → EMPTY

	// 완전히 풀렸다면 다른 스레드가 바로 잡을 수 있어야 한다 (안 풀렸으면 10초 뒤 LOCK_TIMEOUT)
	GThreadManager->Launch([&lock]()
		{
			lock.WriteLock("Reentrancy");
			lock.WriteUnlock("Reentrancy");
		});
	GThreadManager->Join();

	std::cout << "[LockReentrancy] OK" << std::endl;
}


namespace
{
	// 1, 2, 3, ... 을 순서대로 Push한다. 락이 제대로 동작하면
	// 어느 순간에 읽어도 sum == size * (size + 1) / 2 가 성립해야 한다.
	class SharedNumbers
	{
	public:
		void Push(Int32 value)
		{
			WRITE_LOCK;
			numbers_.push_back(value);
		}

		// size와 sum을 같은 READ_LOCK 안에서 읽어야 서로 맞는 값이 된다
		void Snapshot(OUT Int64& size, OUT Int64& sum)
		{
			READ_LOCK;
			size = static_cast<Int64>(numbers_.size());
			sum = 0;
			for (Int32 value : numbers_)
				sum += value;
		}

	private:
		USE_LOCK;
		std::vector<Int32> numbers_;
	};
}

void LockContention()
{
	constexpr Int32 PUSH_COUNT = 10'000;
	constexpr Int32 READER_COUNT = 3;
	constexpr Int32 READ_COUNT = 1'000;

	SharedNumbers shared;
	Atomic<Int32> badReadCount{ 0 };

	// Writer 1개
	GThreadManager->Launch([&shared]()
		{
			for (Int32 i = 1; i <= PUSH_COUNT; ++i)
				shared.Push(i);
		});

	// Reader 3개
	for (Int32 r = 0; r < READER_COUNT; ++r)
	{
		GThreadManager->Launch([&shared, &badReadCount]()
			{
				for (Int32 i = 0; i < READ_COUNT; ++i)
				{
					Int64 size = 0;
					Int64 sum = 0;
					shared.Snapshot(OUT size, OUT sum);

					if (sum != size * (size + 1) / 2)
						badReadCount.fetch_add(1);
				}
			});
	}

	GThreadManager->Join();

	Int64 finalSize = 0;
	Int64 finalSum = 0;
	shared.Snapshot(OUT finalSize, OUT finalSum);

	std::cout << "[LockContention] size : " << finalSize << " (expected " << PUSH_COUNT << ")" << std::endl;
	std::cout << "[LockContention] bad reads : " << badReadCount.load() << " (expected 0)" << std::endl;

	ASSERT_CRASH(finalSize == PUSH_COUNT);
	ASSERT_CRASH(badReadCount.load() == 0);

	std::cout << "[LockContention] OK" << std::endl;
}

void NoCycleLock()
{
	Lock lockX;
	Lock lockY;
	Lock lockZ;
	Lock lockC;
	Lock lockD;

	// ◇ 모양: X → Y, X → Z, Z → Y
	// 갈라졌다 다시 만나지만 되돌아오는 길은 없다 → Visited 노드에 도착하는 경로를 검증
	GThreadManager->Launch([&lockX, &lockY, &lockZ]()
		{
			lockX.WriteLock("NoCycle_X");
			lockY.WriteLock("NoCycle_Y");     // 간선 X → Y
			lockY.WriteUnlock("NoCycle_Y");

			lockZ.WriteLock("NoCycle_Z");     // 간선 X → Z
			lockY.WriteLock("NoCycle_Y");     // 스택 top이 Z이므로 간선 Z → Y
			lockY.WriteUnlock("NoCycle_Y");
			lockZ.WriteUnlock("NoCycle_Z");

			lockX.WriteUnlock("NoCycle_X");
		});
	GThreadManager->Join();

	// 서로 연결되지 않은 덩어리: C → D (모든 노드를 시작점 후보로 순회하는지 검증)
	GThreadManager->Launch([&lockC, &lockD]()
		{
			lockC.WriteLock("NoCycle_C");
			lockD.WriteLock("NoCycle_D");     // 간선 C → D
			lockD.WriteUnlock("NoCycle_D");
			lockC.WriteUnlock("NoCycle_C");
		});
	GThreadManager->Join();

	std::cout << "[NoCycleLock] OK" << std::endl;
}


/*
	[크래시 테스트] 한 번에 하나만 호출한다
*/
void CrashInvalidUnlockOrder()
{
	Lock lockA;
	Lock lockB;

	lockA.WriteLock("A");
	lockB.WriteLock("B");

	// B를 먼저 풀어야 하는데 A를 먼저 푼다 → Profiler: INVALID_UNLOCK_ORDER
	lockA.WriteUnlock("A");

	std::cout << "[CrashInvalidUnlockOrder] FAIL : 크래시가 나지 않았다" << std::endl;
}

void CrashUnknownLock()
{
	Lock lock;

	lock.WriteLock("Known");

	// 한 번도 Lock에 쓰인 적 없는 이름 → Profiler: UNKNOWN_LOCK
	lock.WriteUnlock("NeverLocked");

	std::cout << "[CrashUnknownLock] FAIL : 크래시가 나지 않았다" << std::endl;
}

void CrashThreadIdZero()
{
	Lock lock;

	// GThreadManager가 아닌 std::thread로 직접 만든 스레드는 InitTLS를 거치지 않는다 → LThreadId == 0
	std::thread t([&lock]()
		{
			lock.WriteLock("ThreadIdZero");   // ASSERT_CRASH(LThreadId != 0 ...)
			lock.WriteUnlock("ThreadIdZero");
		});
	t.join();

	std::cout << "[CrashThreadIdZero] FAIL : 크래시가 나지 않았다" << std::endl;
}

void CrashDeadLockCycle()
{
	Lock lockP;
	Lock lockQ;
	Lock lockR;

	// 스레드 1: P → Q
	GThreadManager->Launch([&lockP, &lockQ]()
		{
			lockP.WriteLock("Cycle_P");
			lockQ.WriteLock("Cycle_Q");       // 간선 P → Q
			lockQ.WriteUnlock("Cycle_Q");
			lockP.WriteUnlock("Cycle_P");
		});

	// 스레드 1이 락을 모두 푼 뒤에 시작한다 (실행 시간이 겹치지 않아도 검출되는지 확인)
	GThreadManager->Join();

	// 스레드 2: Q → R → P
	GThreadManager->Launch([&lockP, &lockQ, &lockR]()
		{
			lockQ.WriteLock("Cycle_Q");
			lockR.WriteLock("Cycle_R");       // 간선 Q → R
			lockP.WriteLock("Cycle_P");       // 간선 R → P → 사이클 P → Q → R → P → DEADLOCK_DETECTED
			lockP.WriteUnlock("Cycle_P");
			lockR.WriteUnlock("Cycle_R");
			lockQ.WriteUnlock("Cycle_Q");
		});
	GThreadManager->Join();

	std::cout << "[CrashDeadLockCycle] FAIL : 크래시가 나지 않았다" << std::endl;
}


class MemoryTestKnight
{
public:
	MemoryTestKnight(Int32 hp, Int32 attack) : hp_(hp), attack_(attack) 
	{
		++SConstructCount;
	}
	~MemoryTestKnight()
	{
		++SDestructCount;
	}

	inline static Int32 SConstructCount = 0;
	inline static Int32 SDestructCount = 0;

	Int32 hp_;
	Int32 attack_;
};

void XnewXdelete()
{
	// 다른 테스트가 먼저 MemoryTestKnight를 써도 기댓값이 틀어지지 않게 초기화한다
	MemoryTestKnight::SConstructCount = 0;
	MemoryTestKnight::SDestructCount = 0;

	// 1) 생성: 생성자가 한 번 호출되고, 인자가 그대로 전달되어야 한다
	MemoryTestKnight* pKnight = xnew<MemoryTestKnight>(100, 10);
	if (MemoryTestKnight::SConstructCount != 1 || MemoryTestKnight::SDestructCount != 0)
	{
		std::cout << "[XnewXdelete] FAIL : xnew 후 생성자/소멸자 호출 횟수 (construct "
			<< MemoryTestKnight::SConstructCount << ", destruct " << MemoryTestKnight::SDestructCount << ")" << std::endl;
		return;
	}
	if (pKnight->hp_ != 100 || pKnight->attack_ != 10)
	{
		std::cout << "[XnewXdelete] FAIL : 생성자 인자 전달 (hp " << pKnight->hp_ << ", attack " << pKnight->attack_ << ")" << std::endl;
		return;
	}

	// 2) 해제: 소멸자가 한 번 호출되어야 한다
	xdelete(pKnight);
	if (MemoryTestKnight::SDestructCount != 1)
	{
		std::cout << "[XnewXdelete] FAIL : xdelete 후 소멸자 호출 횟수 (destruct " << MemoryTestKnight::SDestructCount << ")" << std::endl;
		return;
	}

	// 3) nullptr 해제: 크래시 없이 아무 일도 하지 않아야 한다 (소멸자 호출 X)
	// nullptr만 넘기면 Type을 추론할 수 없으므로 타입이 있는 포인터 변수로 넘긴다
	MemoryTestKnight* pNullKnight = nullptr;
	xdelete(pNullKnight);
	if (MemoryTestKnight::SDestructCount != 1)
	{
		std::cout << "[XnewXdelete] FAIL : xdelete(nullptr)가 소멸자를 호출함 (destruct " << MemoryTestKnight::SDestructCount << ")" << std::endl;
		return;
	}

	std::cout << "[XnewXdelete] OK" << std::endl;
}

void StompAllocFree()
{
	// StompAllocator의 PAGE_SIZE, ALIGNMENT는 private이라 테스트에서 같은 값을 따로 둔다
	constexpr UIntPtr PAGE = 4096;
	constexpr UIntPtr ALIGN = 16;

	// 8: 1페이지 안의 작은 객체 / 4096: 딱 1페이지 (앞쪽 빈 공간 0) / 5000: 2페이지에 걸침
	const Int32 sizes[] = { 8, 4096, 5000 };

	for (Int32 size : sizes)
	{
		void* pPtr = StompAllocator::Alloc(size);
		const UIntPtr address = reinterpret_cast<UIntPtr>(pPtr);
		const UIntPtr alignedSize = (static_cast<UIntPtr>(size) + ALIGN - 1) / ALIGN * ALIGN;

		// 1) 정렬: 반환 주소가 16의 배수
		const bool aligned = (address % ALIGN == 0);

		// 2) 페이지 끝에 붙었는지: 데이터 끝(올림한 크기 기준)이 페이지 경계와 일치
		const bool atPageEnd = ((address + alignedSize) % PAGE == 0);

		// 3) 받은 메모리 전체를 쓰고 다시 읽는다 (접근할 수 없는 바이트가 있으면 여기서 크래시)
		Int8* pBytes = static_cast<Int8*>(pPtr);
		for (Int32 i = 0; i < size; ++i)
			pBytes[i] = static_cast<Int8>(i);

		bool dataOk = true;
		for (Int32 i = 0; i < size; ++i)
		{
			if (pBytes[i] != static_cast<Int8>(i))
				dataOk = false;
		}

		// 4) 해제: munmap이 실패하면 Release 안의 ASSERT_CRASH에서 멈춘다
		StompAllocator::Release(pPtr);

		if (aligned == false || atPageEnd == false || dataOk == false)
		{
			std::cout << "[StompAllocFree] FAIL : size " << size << " (address 0x" << std::hex << address << std::dec
				<< ", aligned " << aligned << ", atPageEnd " << atPageEnd << ", dataOk " << dataOk << ")" << std::endl;
			return;
		}
	}

	// 5) nullptr 해제: 아무 일도 하지 않아야 한다 (free(nullptr)과 같은 규칙)
	StompAllocator::Release(nullptr);

	std::cout << "[StompAllocFree] OK" << std::endl;
}

// 이 프로세스가 받은 가상 메모리 전체 크기 (페이지 수). 읽지 못하면 0
static Int64 GetVirtualPageCount()
{
	std::ifstream file("/proc/self/statm");
	Int64 pageCount = 0;
	file >> pageCount;
	return pageCount;
}

void StompNoLeak()
{
	constexpr Int32 SIZE = 5000;            // 데이터만 2페이지
	constexpr Int32 REPEAT_COUNT = 1000;
	constexpr Int64 ALLOWED_PAGES = 100;    // 다른 할당 때문에 조금 늘어나는 것은 허용한다

	const Int64 before = GetVirtualPageCount();

	for (Int32 i = 0; i < REPEAT_COUNT; ++i)
	{
		void* pPtr = StompAllocator::Alloc(SIZE);
		StompAllocator::Release(pPtr);
	}

	const Int64 after = GetVirtualPageCount();

	// 한 번에 1페이지만 새도 1000페이지가 늘어난다
	const Int64 leaked = after - before;
	if (before == 0 || leaked > ALLOWED_PAGES)
	{
		std::cout << "[StompNoLeak] FAIL : before " << before << ", after " << after << " (늘어난 페이지 " << leaked << ")" << std::endl;
		return;
	}

	std::cout << "[StompNoLeak] OK" << std::endl;
}

// 자식 프로세스에서 pAddress에 1바이트를 쓴다. SIGSEGV가 나면 true
// 부모는 크래시의 영향을 받지 않으므로 여러 주소를 이어서 검사할 수 있다
static bool IsWriteBlocked(Int8* pAddress)
{
	constexpr int EXIT_WRITTEN = 0;      // 쓰기가 성공함
	constexpr int EXIT_BLOCKED = 42;     // SIGSEGV로 막힘

	const pid_t pid = ::fork();
	ASSERT_CRASH(pid >= 0);

	if (pid == 0)
	{
		// 자식: 코어 덤프를 남기지 않도록 SIGSEGV를 받으면 정해 둔 코드로 끝낸다
		::signal(SIGSEGV, [](int) { ::_exit(EXIT_BLOCKED); });

		// volatile: 컴파일러가 쓰기를 지우지 못하게 한다
		*static_cast<volatile Int8*>(pAddress) = 1;
		::_exit(EXIT_WRITTEN);
	}

	// 부모: 자식이 끝날 때까지 기다린다
	int status = 0;
	const pid_t waited = ::waitpid(pid, &status, 0);
	ASSERT_CRASH(waited == pid);

	return WIFEXITED(status) && WEXITSTATUS(status) == EXIT_BLOCKED;
}

void StompGuardPage()
{
	constexpr Int32 COUNT = 100;

	// 16의 배수만 쓴다. 정렬 여분이 없어서 [size]가 바로 가드 페이지다
	// 16: 작은 객체 / 4096: 딱 1페이지 / 5008: 2페이지에 걸침
	const Int32 sizes[] = { 16, 4096, 5008 };

	for (Int32 size : sizes)
	{
		// 모두 살려 둔 채로 검사한다. 하나만 할당하면 옆이 우연히 비어 있어 가드가 없어도 통과할 수 있다
		std::vector<Int8*> blocks;
		for (Int32 i = 0; i < COUNT; ++i)
			blocks.push_back(static_cast<Int8*>(StompAllocator::Alloc(size)));

		Int32 overflowBlocked = 0;    // 1바이트 넘친 쓰기가 막힌 수 (COUNT여야 정상)
		Int32 validBlocked = 0;       // 마지막 바이트에 쓴 것까지 막힌 수 (0이어야 정상)
		for (Int8* pBlock : blocks)
		{
			if (IsWriteBlocked(pBlock + size))
				++overflowBlocked;
			if (IsWriteBlocked(pBlock + size - 1))
				++validBlocked;
		}

		for (Int8* pBlock : blocks)
			StompAllocator::Release(pBlock);

		if (overflowBlocked != COUNT || validBlocked != 0)
		{
			std::cout << "[StompGuardPage] FAIL : size " << size << " (오버플로 검출 " << overflowBlocked << "/" << COUNT
				<< ", 정상 쓰기가 막힘 " << validBlocked << ")" << std::endl;
			return;
		}
	}

	std::cout << "[StompGuardPage] OK" << std::endl;
}


/*
	[크래시 테스트] 한 번에 하나만 호출한다
*/
void CrashStompUseAfterFree()
{
	MemoryTestKnight* pKnight = xnew<MemoryTestKnight>(100, 10);
	xdelete(pKnight);

	// 해제된 객체에 쓴다 → Debug(StompAllocator): 페이지가 OS에 반납되어 이 줄에서 SIGSEGV
	pKnight->hp_ = 50;

	std::cout << "[CrashStompUseAfterFree] FAIL : 크래시가 나지 않았다 (Release는 PoolAllocator라 정상)" << std::endl;
}

void CrashStompOverflow()
{
	// 데이터 끝이 정확히 페이지 끝에 오는 크기를 쓴다
	constexpr Int32 SIZE = 16;

	// xnew를 거치지 않고 StompAllocator를 직접 쓰므로 Release 빌드에서도 크래시가 나야 한다
	Int8* pBytes = static_cast<Int8*>(StompAllocator::Alloc(SIZE));

	pBytes[SIZE - 1] = 1;   // 마지막 바이트: 정상
	pBytes[SIZE] = 1;       // 한 바이트 넘어감 → 가드 페이지 → 이 줄에서 SIGSEGV

	std::cout << "[CrashStompOverflow] FAIL : 크래시가 나지 않았다" << std::endl;
	StompAllocator::Release(pBytes);
}


/*
	[Memory 테스트] MemoryHeader
*/
void MemoryHeaderAttachDetach()
{
	constexpr Int32 DATA_SIZE = 64;
	const Int32 headerSize = static_cast<Int32>(sizeof(MemoryHeader));

	// 블록 = [MemoryHeader][Data 64B]. malloc은 16바이트 정렬을 주므로 MemoryHeader의 정렬 조건을 만족한다
	void* pMemory = BaseAllocator::Alloc(headerSize + DATA_SIZE);
	MemoryHeader* pBlock = new(pMemory) MemoryHeader(0);   // AttachHeader는 이미 만들어진 헤더에 크기만 적는다
	void* pData = MemoryHeader::AttachHeader(pBlock, DATA_SIZE);

	// 1) 데이터 주소 = 블록 시작 + 헤더 크기 (바이트 차이는 Int8*로 빼서 구한다)
	const Int32 offset = static_cast<Int32>(static_cast<Int8*>(pData) - static_cast<Int8*>(pMemory));
	const bool offsetOk = (offset == headerSize);

	// 2) 데이터 주소도 16바이트 정렬
	const bool aligned = (reinterpret_cast<UIntPtr>(pData) % BLOCK_ALIGNMENT == 0);

	// 3) 데이터 영역 전체에 써도 헤더가 그대로인지 (데이터가 헤더를 덮지 않는다)
	Int8* pBytes = static_cast<Int8*>(pData);
	for (Int32 i = 0; i < DATA_SIZE; ++i)
		pBytes[i] = static_cast<Int8>(0x7F);
	const bool headerIntact = (pBlock->allocSize_ == DATA_SIZE);

	// 4) 데이터 주소에서 되찾은 헤더 = 블록 시작
	const bool detachOk = (MemoryHeader::DetachHeader(pData) == pBlock);

	// 5) 해제는 데이터 주소가 아니라 블록 시작으로 한다 (malloc이 돌려준 주소)
	BaseAllocator::Release(pMemory);

	if (offsetOk == false || aligned == false || headerIntact == false || detachOk == false)
	{
		std::cout << "[MemoryHeaderAttachDetach] FAIL : offset " << offset << " (expected " << headerSize << ")"
			<< ", aligned " << aligned << ", headerIntact " << headerIntact << ", detachOk " << detachOk << std::endl;
		return;
	}

	std::cout << "[MemoryHeaderAttachDetach] OK (sizeof(MemoryHeader) = " << headerSize << ")" << std::endl;
}

/*
	[Memory 테스트] LockFreeStack
*/
// 지금 누가 갖고 있는지 표시할 수 있는 노드
struct StackTestNode : public SListNode
{
	Atomic<bool> inUse_ = false;
};

// 노드 몇 개를 스레드들이 계속 꺼냈다 넣는다. 같은 노드가 금방 맨 위로 돌아와서 ABA가 일어나기 쉽다
// 순번(tag_)이 없는 스택이면 두 스레드가 같은 노드를 갖거나 노드가 사라진다
void LockFreeStackAba()
{
	constexpr Int32 THREAD_COUNT = 4;
	constexpr Int32 HOLD_COUNT = 2;                             // 스레드 하나가 동시에 갖는 노드 수
	constexpr Int32 NODE_COUNT = THREAD_COUNT * HOLD_COUNT;     // 모두 가져가도 모자라지 않는 가장 작은 수
	constexpr Int32 REPEAT_COUNT = 100'000;

	StackTestNode nodes[NODE_COUNT];
	LockFreeStack stack;
	for (StackTestNode& node : nodes)
		stack.Push(&node);

	Atomic<Int32> duplicateCount = 0;   // 다른 스레드가 쓰는 노드를 또 받은 횟수
	Atomic<Int32> emptyCount = 0;       // 노드가 남아 있어야 하는데 비었다고 한 횟수

	for (Int32 t = 0; t < THREAD_COUNT; ++t)
	{
		GThreadManager->Launch([&]()
			{
				for (Int32 i = 0; i < REPEAT_COUNT; ++i)
				{
					StackTestNode* held[HOLD_COUNT] = {};

					// 1) 꺼내면서 "사용 중"으로 표시한다. 이미 표시되어 있으면 다른 스레드와 같은 노드를 받은 것이다
					for (Int32 j = 0; j < HOLD_COUNT; ++j)
					{
						held[j] = static_cast<StackTestNode*>(stack.Pop());
						if (held[j] == nullptr)
							emptyCount.fetch_add(1);
						else if (held[j]->inUse_.exchange(true))
							duplicateCount.fetch_add(1);
					}

					// 2) 표시를 지우고 다시 넣는다
					for (Int32 j = 0; j < HOLD_COUNT; ++j)
					{
						if (held[j] == nullptr)
							continue;
						held[j]->inUse_.store(false);
						stack.Push(held[j]);
					}
				}
			});
	}
	GThreadManager->Join();

	// 3) 모두 꺼내 본다. 처음에 넣은 노드가 한 번씩만 나와야 한다
	// 목록이 고리로 망가지면 끝없이 나오므로 NODE_COUNT + 1개에서 멈춘다
	Int32 remainCount = 0;
	while (remainCount <= NODE_COUNT)
	{
		StackTestNode* pNode = static_cast<StackTestNode*>(stack.Pop());
		if (pNode == nullptr)
			break;

		++remainCount;
		if (pNode->inUse_.exchange(true))
			duplicateCount.fetch_add(1);
	}

	if (duplicateCount.load() != 0 || emptyCount.load() != 0 || remainCount != NODE_COUNT)
	{
		std::cout << "[LockFreeStackAba] FAIL : duplicate " << duplicateCount.load() << " (expected 0), empty " << emptyCount.load()
			<< " (expected 0), remain " << remainCount << " (expected " << NODE_COUNT << ")" << std::endl;
		return;
	}

	std::cout << "[LockFreeStackAba] OK" << std::endl;
}

/*
	[Memory 테스트] MemoryPool
*/
// 풀이 센 개수가 기대한 값인지 확인한다. 개수는 Debug에서만 세므로 Release에서는 검사하지 않고 통과시킨다
static bool IsPoolCount([[maybe_unused]] const MemoryPool& pool, [[maybe_unused]] Int32 useCount, [[maybe_unused]] Int32 reserveCount)
{
#ifdef _DEBUG
	return pool.GetUseCount() == useCount && pool.GetReserveCount() == reserveCount;
#else
	return true;
#endif
}

void MemoryPoolReuse()
{
	constexpr Int32 DATA_SIZE = 64;
	const Int32 blockSize = static_cast<Int32>(sizeof(MemoryHeader)) + DATA_SIZE;

	MutexMemoryPool pool(blockSize);

	// 1) 처음 Pop: 풀이 비어 있으므로 새로 할당된다
	MemoryHeader* pFirst = pool.Pop();
	void* pData = MemoryHeader::AttachHeader(pFirst, blockSize);
	const bool aligned = (reinterpret_cast<UIntPtr>(pFirst) % BLOCK_ALIGNMENT == 0);
	const bool countAfterPop = IsPoolCount(pool, 1, 0);

	// 2) Push: 해제하지 않고 풀에 보관된다
	pool.Push(MemoryHeader::DetachHeader(pData));
	const bool countAfterPush = IsPoolCount(pool, 0, 1);

	// 3) 다시 Pop: 방금 넣은 블록이 그대로 다시 나와야 한다 (LIFO 재사용)
	MemoryHeader* pSecond = pool.Pop();
	const bool reused = (pSecond == pFirst);
	const bool countAfterReuse = IsPoolCount(pool, 1, 0);

	// 4) 다시 돌려놓는다. 풀 소멸자가 풀 안의 블록을 해제한다
	MemoryHeader::AttachHeader(pSecond, blockSize);
	pool.Push(pSecond);

	if (aligned == false || countAfterPop == false || countAfterPush == false || reused == false || countAfterReuse == false)
	{
		std::cout << "[MemoryPoolReuse] FAIL : aligned " << aligned << ", countAfterPop " << countAfterPop
			<< ", countAfterPush " << countAfterPush << ", reused " << reused << ", countAfterReuse " << countAfterReuse << std::endl;
		return;
	}

	std::cout << "[MemoryPoolReuse] OK" << std::endl;
}

void MallocMemoryPoolNoReserve()
{
	const Int32 blockSize = static_cast<Int32>(sizeof(MemoryHeader)) + 64;
	MemoryPool* pPool = MemoryPool::Create(MemoryPoolType::Malloc, blockSize);

	// 1) Pop: 16바이트로 정렬된 블록을 새로 받고 사용 중으로 센다
	MemoryHeader* pBlock = pPool->Pop();
	MemoryHeader::AttachHeader(pBlock, blockSize);
	const bool aligned = (reinterpret_cast<UIntPtr>(pBlock) % BLOCK_ALIGNMENT == 0);
	const bool countAfterPop = IsPoolCount(*pPool, 1, 0);

	// 2) Push: 보관하지 않고 바로 해제하므로 reserve도 0이다
	pPool->Push(pBlock);
	const bool countAfterPush = IsPoolCount(*pPool, 0, 0);

	delete pPool;

	if (aligned == false || countAfterPop == false || countAfterPush == false)
	{
		std::cout << "[MallocMemoryPoolNoReserve] FAIL : aligned " << aligned << ", countAfterPop " << countAfterPop
			<< ", countAfterPush " << countAfterPush << std::endl;
		return;
	}

	std::cout << "[MallocMemoryPoolNoReserve] OK" << std::endl;
}

static constexpr Int32 POOL_THREAD_COUNT = 4;

// minReserve ~ maxReserve: 끝난 뒤 풀에 남아 있을 수 있는 블록 수의 범위 (보관하지 않는 풀은 0 ~ 0)
static void RunMemoryPoolConcurrent(MemoryPoolType type, const char* pName, [[maybe_unused]] Int32 minReserve, [[maybe_unused]] Int32 maxReserve)
{
	constexpr Int32 REPEAT_COUNT = 10'000;
	constexpr Int32 DATA_SIZE = 64;
	const Int32 blockSize = static_cast<Int32>(sizeof(MemoryHeader)) + DATA_SIZE;

	MemoryPool* pPool = MemoryPool::Create(type, blockSize);
	Atomic<Int32> badDataCount{ 0 };

	for (Int32 t = 0; t < POOL_THREAD_COUNT; ++t)
	{
		GThreadManager->Launch([pPool, &badDataCount, blockSize, t]()
			{
				// 스레드마다 다른 값으로 채운다. 두 스레드가 같은 블록을 동시에 받으면 값이 섞인다
				const Int8 mark = static_cast<Int8>(t + 1);

				for (Int32 i = 0; i < REPEAT_COUNT; ++i)
				{
					MemoryHeader* pBlock = pPool->Pop();
					Int8* pBytes = static_cast<Int8*>(MemoryHeader::AttachHeader(pBlock, blockSize));

					for (Int32 j = 0; j < DATA_SIZE; ++j)
						pBytes[j] = mark;
					for (Int32 j = 0; j < DATA_SIZE; ++j)
					{
						if (pBytes[j] != mark)
						{
							badDataCount.fetch_add(1);
							break;
						}
					}

					pPool->Push(MemoryHeader::DetachHeader(pBytes));
				}
			});
	}
	GThreadManager->Join();

#ifdef _DEBUG
	const Int32 useCount = pPool->GetUseCount();
	const Int32 reserveCount = pPool->GetReserveCount();
	delete pPool;

	if (useCount != 0 || reserveCount < minReserve || reserveCount > maxReserve || badDataCount.load() != 0)
	{
		std::cout << "[MemoryPoolConcurrent " << pName << "] FAIL : use " << useCount << " (expected 0), reserve " << reserveCount
			<< " (expected " << minReserve << " ~ " << maxReserve << "), bad data " << badDataCount.load() << " (expected 0)" << std::endl;
		return;
	}

	std::cout << "[MemoryPoolConcurrent " << pName << "] OK (reserve " << reserveCount << ")" << std::endl;
#else
	delete pPool;

	if (badDataCount.load() != 0)
	{
		std::cout << "[MemoryPoolConcurrent " << pName << "] FAIL : bad data " << badDataCount.load() << " (expected 0)" << std::endl;
		return;
	}

	std::cout << "[MemoryPoolConcurrent " << pName << "] OK (개수 검사는 Debug만)" << std::endl;
#endif
}

void MemoryPoolConcurrent()
{
	RunMemoryPoolConcurrent(MemoryPoolType::Malloc, "Malloc", 0, 0);

	// 동시에 밖에 나가 있을 수 있는 블록은 스레드 수만큼이다 → 만들어진 블록 수(= 끝난 뒤 reserve)도 1 ~ POOL_THREAD_COUNT
	RunMemoryPoolConcurrent(MemoryPoolType::Mutex, "Mutex", 1, POOL_THREAD_COUNT);
	RunMemoryPoolConcurrent(MemoryPoolType::LockFree, "LockFree", 1, POOL_THREAD_COUNT);
}

void CrashMemoryPoolDoublePush()
{
	const Int32 blockSize = static_cast<Int32>(sizeof(MemoryHeader)) + 64;
	MutexMemoryPool pool(blockSize);

	MemoryHeader* pBlock = pool.Pop();
	void* pData = MemoryHeader::AttachHeader(pBlock, blockSize);
	pool.Push(MemoryHeader::DetachHeader(pData));

	// 이미 풀에 있는 블록(allocSize_ == 0)을 또 넣는다 → Push의 ASSERT_CRASH(pPtr->allocSize_ > 0)
	pool.Push(pBlock);

	std::cout << "[CrashMemoryPoolDoublePush] FAIL : 크래시가 나지 않았다" << std::endl;
}

// 해제한 블록을 다시 받았는지 확인한다. AddressSanitizer는 해제한 블록을 일부러 늦게 다시 내주므로 그때는 검사하지 않는다
static bool IsSameBlock([[maybe_unused]] const void* pBlock, [[maybe_unused]] const void* pExpected)
{
#ifdef __SANITIZE_ADDRESS__
	return true;
#else
	return pBlock == pExpected;
#endif
}

/*
	[Memory 테스트] Memory (GMemory)
*/
void MemoryAllocReuse()
{
	constexpr Int32 DATA_SIZE = 100;

	// 1) 할당: 데이터 주소는 16바이트 정렬이고, 헤더에는 헤더 포함 블록 크기가 적혀 있어야 한다
	void* pFirst = GMemory->Allocate(DATA_SIZE);
	const bool aligned = (reinterpret_cast<UIntPtr>(pFirst) % BLOCK_ALIGNMENT == 0);
	const Int32 expectedBlockSize = DATA_SIZE + static_cast<Int32>(sizeof(MemoryHeader));
	const bool headerOk = (MemoryHeader::DetachHeader(pFirst)->allocSize_ == expectedBlockSize);

	// 2) 해제 후 같은 크기를 다시 할당: 풀이 방금 받은 블록을 그대로 다시 줘야 한다 (LIFO 재사용)
	GMemory->Release(pFirst);
	void* pSecond = GMemory->Allocate(DATA_SIZE);
	const bool reused = IsSameBlock(pSecond, pFirst);

	GMemory->Release(pSecond);

	if (aligned == false || headerOk == false || reused == false)
	{
		std::cout << "[MemoryAllocReuse] FAIL : aligned " << aligned << ", headerOk " << headerOk << ", reused " << reused << std::endl;
		return;
	}

	std::cout << "[MemoryAllocReuse] OK" << std::endl;
}

void MemoryBoundarySizes()
{
	const Int32 headerSize = static_cast<Int32>(sizeof(MemoryHeader));

	// 가장 작은 크기, 풀 간격이 바뀌는 지점, 블록 크기가 MAX_ALLOC_SIZE인 지점과 그 바로 위, 충분히 큰 크기
	const Int32 sizes[] = {
		1,
		1024,
		Memory::MAX_ALLOC_SIZE - headerSize,
		Memory::MAX_ALLOC_SIZE - headerSize + 1,
		Memory::MAX_ALLOC_SIZE,
		5000
	};

	for (Int32 size : sizes)
	{
		void* pPtr = GMemory->Allocate(size);
		const bool aligned = (reinterpret_cast<UIntPtr>(pPtr) % BLOCK_ALIGNMENT == 0);

		// 받은 메모리 전체를 쓰고 다시 읽는다
		Int8* pBytes = static_cast<Int8*>(pPtr);
		for (Int32 i = 0; i < size; ++i)
			pBytes[i] = static_cast<Int8>(i);

		bool dataOk = true;
		for (Int32 i = 0; i < size; ++i)
		{
			if (pBytes[i] != static_cast<Int8>(i))
				dataOk = false;
		}

		// 데이터를 전부 써도 헤더는 그대로여야 한다
		const bool headerOk = (MemoryHeader::DetachHeader(pPtr)->allocSize_ == size + headerSize);

		GMemory->Release(pPtr);

		if (aligned == false || dataOk == false || headerOk == false)
		{
			std::cout << "[MemoryBoundarySizes] FAIL : size " << size << ", aligned " << aligned
				<< ", dataOk " << dataOk << ", headerOk " << headerOk << std::endl;
			return;
		}
	}

	std::cout << "[MemoryBoundarySizes] OK" << std::endl;
}

void MemoryConcurrent()
{
	constexpr Int32 THREAD_COUNT = 4;
	constexpr Int32 REPEAT_COUNT = 2'000;

	Atomic<Int32> badDataCount{ 0 };

	for (Int32 t = 0; t < THREAD_COUNT; ++t)
	{
		GThreadManager->Launch([&badDataCount, t]()
			{
				constexpr Int32 SIZE_COUNT = 5;
				constexpr Int32 SIZES[SIZE_COUNT] = { 16, 100, 1000, 3000, 5000 };

				for (Int32 i = 0; i < REPEAT_COUNT; ++i)
				{
					Int8* blocks[SIZE_COUNT] = { nullptr };

					// 스레드와 크기마다 다른 값으로 채운다. 블록을 함께 들고 있으므로 블록끼리 겹치거나 다른 스레드와 공유되면 값이 섞인다
					for (Int32 s = 0; s < SIZE_COUNT; ++s)
					{
						blocks[s] = static_cast<Int8*>(GMemory->Allocate(SIZES[s]));
						const Int8 mark = static_cast<Int8>(t * 10 + s + 1);
						for (Int32 j = 0; j < SIZES[s]; ++j)
							blocks[s][j] = mark;
					}

					for (Int32 s = 0; s < SIZE_COUNT; ++s)
					{
						const Int8 mark = static_cast<Int8>(t * 10 + s + 1);
						for (Int32 j = 0; j < SIZES[s]; ++j)
						{
							if (blocks[s][j] != mark)
							{
								badDataCount.fetch_add(1);
								break;
							}
						}
						GMemory->Release(blocks[s]);
					}
				}
			});
	}
	GThreadManager->Join();

	if (badDataCount.load() != 0)
	{
		std::cout << "[MemoryConcurrent] FAIL : bad data " << badDataCount.load() << " (expected 0)" << std::endl;
		return;
	}

	std::cout << "[MemoryConcurrent] OK" << std::endl;
}

/*
	[Memory 테스트] PoolAllocator
*/
void PoolAllocatorAllocFree()
{
	constexpr Int32 DATA_SIZE = 100;

	// 1) 할당: 16바이트 정렬
	void* pFirst = PoolAllocator::Alloc(DATA_SIZE);
	const bool aligned = (reinterpret_cast<UIntPtr>(pFirst) % BLOCK_ALIGNMENT == 0);

	// 2) 받은 메모리 전체를 쓰고 다시 읽는다
	Int8* pBytes = static_cast<Int8*>(pFirst);
	for (Int32 i = 0; i < DATA_SIZE; ++i)
		pBytes[i] = static_cast<Int8>(i);

	bool dataOk = true;
	for (Int32 i = 0; i < DATA_SIZE; ++i)
	{
		if (pBytes[i] != static_cast<Int8>(i))
			dataOk = false;
	}

	// 3) 해제 후 같은 크기를 다시 할당: 풀이 같은 블록을 돌려줘야 한다
	PoolAllocator::Release(pFirst);
	void* pSecond = PoolAllocator::Alloc(DATA_SIZE);
	const bool reused = IsSameBlock(pSecond, pFirst);
	PoolAllocator::Release(pSecond);

	// 4) nullptr 해제: 다른 할당기처럼 아무 일도 하지 않아야 한다
	PoolAllocator::Release(nullptr);

	if (aligned == false || dataOk == false || reused == false)
	{
		std::cout << "[PoolAllocatorAllocFree] FAIL : aligned " << aligned << ", dataOk " << dataOk << ", reused " << reused << std::endl;
		return;
	}

	std::cout << "[PoolAllocatorAllocFree] OK" << std::endl;
}

void XnewPoolReuse()
{
#ifdef _DEBUG
	// Debug의 DefaultAllocator는 StompAllocator라 풀을 거치지 않는다
	std::cout << "[XnewPoolReuse] SKIP (Debug는 StompAllocator)" << std::endl;
#else
	// xdelete가 풀에 돌려준 블록을 다음 xnew가 그대로 다시 받아야 한다
	MemoryTestKnight* pFirst = xnew<MemoryTestKnight>(100, 10);
	xdelete(pFirst);

	MemoryTestKnight* pSecond = xnew<MemoryTestKnight>(200, 20);
	const bool reused = IsSameBlock(pSecond, pFirst);
	const bool constructed = (pSecond->hp_ == 200 && pSecond->attack_ == 20);
	xdelete(pSecond);

	if (reused == false || constructed == false)
	{
		std::cout << "[XnewPoolReuse] FAIL : reused " << reused << ", constructed " << constructed << std::endl;
		return;
	}

	std::cout << "[XnewPoolReuse] OK" << std::endl;
#endif
}

/*
	[Memory 테스트] MakeShared
*/
void MakeSharedRefCount()
{
	MemoryTestKnight::SConstructCount = 0;
	MemoryTestKnight::SDestructCount = 0;

	// 1) 생성: 생성자 1회, 인자 전달, 참조 1개
	SharedPtr<MemoryTestKnight> pKnight = MakeShared<MemoryTestKnight>(100, 10);
	const bool constructed = (MemoryTestKnight::SConstructCount == 1 && pKnight->hp_ == 100 && pKnight->attack_ == 10);
	const bool countOne = (pKnight.use_count() == 1);

	// 2) 복사: 같은 객체를 가리키는 참조가 2개
	SharedPtr<MemoryTestKnight> pCopy = pKnight;
	const bool countTwo = (pKnight.use_count() == 2 && pCopy.get() == pKnight.get());

	// 3) 복사본 해제: 아직 참조가 남아 있으므로 소멸자가 불리면 안 된다
	pCopy.reset();
	const bool aliveAfterCopyReset = (pKnight.use_count() == 1 && MemoryTestKnight::SDestructCount == 0);

	// 4) 마지막 참조 해제: 소멸자가 정확히 1회
	pKnight.reset();
	const bool destroyedOnce = (MemoryTestKnight::SDestructCount == 1);

	if (constructed == false || countOne == false || countTwo == false || aliveAfterCopyReset == false || destroyedOnce == false)
	{
		std::cout << "[MakeSharedRefCount] FAIL : constructed " << constructed << ", countOne " << countOne << ", countTwo " << countTwo
			<< ", aliveAfterCopyReset " << aliveAfterCopyReset << ", destroyedOnce " << destroyedOnce << std::endl;
		return;
	}

	std::cout << "[MakeSharedRefCount] OK" << std::endl;
}

void MakeSharedPoolReuse()
{
#ifdef _DEBUG
	// Debug의 DefaultAllocator는 StompAllocator라 풀을 거치지 않는다
	std::cout << "[MakeSharedPoolReuse] SKIP (Debug는 StompAllocator)" << std::endl;
#else
	// MakeShared의 블록(컨트롤 블록 + 객체)이 풀로 돌아갔다면, 같은 크기의 다음 MakeShared가 그 블록을 그대로 다시 받는다
	// (xnew와 비교하지 않는다: 블록 크기가 달라 다른 풀에서 나올 수 있다)
	SharedPtr<MemoryTestKnight> pFirst = MakeShared<MemoryTestKnight>(100, 10);
	MemoryTestKnight* pFirstAddr = pFirst.get();
	pFirst.reset();

	SharedPtr<MemoryTestKnight> pSecond = MakeShared<MemoryTestKnight>(200, 20);
	const bool reused = IsSameBlock(pSecond.get(), pFirstAddr);
	const bool constructed = (pSecond->hp_ == 200 && pSecond->attack_ == 20);
	pSecond.reset();

	if (reused == false || constructed == false)
	{
		std::cout << "[MakeSharedPoolReuse] FAIL : reused " << reused << ", constructed " << constructed << std::endl;
		return;
	}

	std::cout << "[MakeSharedPoolReuse] OK" << std::endl;
#endif
}

void MakeSharedWeakHoldsBlock()
{
#ifdef _DEBUG
	// Debug의 DefaultAllocator는 StompAllocator라 풀을 거치지 않는다
	std::cout << "[MakeSharedWeakHoldsBlock] SKIP (Debug는 StompAllocator)" << std::endl;
#else
	MemoryTestKnight::SConstructCount = 0;
	MemoryTestKnight::SDestructCount = 0;

	// 1) 블록 A를 만들고 weak_ptr만 남긴 채 강한 참조를 모두 해제한다
	SharedPtr<MemoryTestKnight> pFirst = MakeShared<MemoryTestKnight>(100, 10);
	MemoryTestKnight* pAddrA = pFirst.get();
	std::weak_ptr<MemoryTestKnight> weak = pFirst;
	pFirst.reset();
	const bool destroyed = (MemoryTestKnight::SDestructCount == 1 && weak.expired());

	// 2) weak_ptr가 남아 있는 동안 새로 만들면 A가 아닌 블록을 받는다
	SharedPtr<MemoryTestKnight> pSecond = MakeShared<MemoryTestKnight>(200, 20);
	const bool notReusedWhileWeak = (pSecond.get() != pAddrA);
	pSecond.reset();

	// 3) weak_ptr까지 해제한 뒤에는 A가 풀 맨 위에 있으므로 다음 MakeShared가 A를 받는다
	weak.reset();
	SharedPtr<MemoryTestKnight> pThird = MakeShared<MemoryTestKnight>(300, 30);
	const bool reusedAfterWeak = IsSameBlock(pThird.get(), pAddrA);
	pThird.reset();

	if (destroyed == false || notReusedWhileWeak == false || reusedAfterWeak == false)
	{
		std::cout << "[MakeSharedWeakHoldsBlock] FAIL : destroyed " << destroyed << ", notReusedWhileWeak " << notReusedWhileWeak
			<< ", reusedAfterWeak " << reusedAfterWeak << std::endl;
		return;
	}

	std::cout << "[MakeSharedWeakHoldsBlock] OK" << std::endl;
#endif
}

/*
	[Memory 테스트] StlAllocator
*/
void StlAllocatorAllocFree()
{
	constexpr Int32 COUNT = 10;

	StlAllocator<Int32> allocator;

	// 1) 10개 분량 할당: 16바이트 정렬
	Int32* pValues = allocator.allocate(COUNT);
	const bool aligned = (reinterpret_cast<UIntPtr>(pValues) % BLOCK_ALIGNMENT == 0);

	// 2) 받은 10칸을 모두 쓰고 다시 읽는다
	for (Int32 i = 0; i < COUNT; ++i)
		pValues[i] = i * 100;

	bool dataOk = true;
	for (Int32 i = 0; i < COUNT; ++i)
	{
		if (pValues[i] != i * 100)
			dataOk = false;
	}

	// 3) 해제
	allocator.deallocate(pValues, COUNT);

	if (aligned == false || dataOk == false)
	{
		std::cout << "[StlAllocatorAllocFree] FAIL : aligned " << aligned << ", dataOk " << dataOk << std::endl;
		return;
	}

	std::cout << "[StlAllocatorAllocFree] OK" << std::endl;
}

void StlAllocatorContainers()
{
	constexpr Int32 COUNT = 1000;

	// 1) vector: push_back 중 버퍼 재할당이 여러 번 일어난다
	std::vector<Int32, StlAllocator<Int32>> values;
	for (Int32 i = 1; i <= COUNT; ++i)
		values.push_back(i);

	Int64 sum = 0;
	for (Int32 value : values)
		sum += value;
	const bool vectorOk = (static_cast<Int32>(values.size()) == COUNT && sum == static_cast<Int64>(COUNT) * (COUNT + 1) / 2);

	// 2) map: 키 1~1000 삽입 → 짝수 키 삭제 → 홀수 키 500개가 값(키 × 10)을 그대로 갖는지
	std::map<Int32, Int32, std::less<Int32>, StlAllocator<std::pair<const Int32, Int32>>> table;
	for (Int32 key = 1; key <= COUNT; ++key)
		table.emplace(key, key * 10);

	for (Int32 key = 2; key <= COUNT; key += 2)
		table.erase(key);

	bool mapOk = (static_cast<Int32>(table.size()) == COUNT / 2);
	for (const auto& entry : table)
	{
		if (entry.first % 2 == 0 || entry.second != entry.first * 10)
			mapOk = false;
	}

	if (vectorOk == false || mapOk == false)
	{
		std::cout << "[StlAllocatorContainers] FAIL : vectorOk " << vectorOk << " (size " << values.size() << ", sum " << sum << ")"
			<< ", mapOk " << mapOk << " (size " << table.size() << ")" << std::endl;
		return;
	}

	std::cout << "[StlAllocatorContainers] OK" << std::endl;
}

/*
	[Memory 테스트] Container.h
*/
void ContainerAliases()
{
	// 1) Vector: 순서대로 쌓인다
	Vector<Int32> vec;
	for (Int32 i = 0; i < 5; ++i)
		vec.push_back(i);
	const bool vectorOk = (vec.size() == 5 && vec.front() == 0 && vec.back() == 4);

	// 2) List: 앞뒤로 넣기
	List<Int32> list;
	list.push_back(2);
	list.push_front(1);
	list.push_back(3);
	const bool listOk = (list.size() == 3 && list.front() == 1 && list.back() == 3);

	// 3) Deque: 앞뒤로 넣고 앞에서 빼기
	Deque<Int32> deque;
	deque.push_back(2);
	deque.push_front(1);
	deque.pop_front();
	const bool dequeOk = (deque.size() == 1 && deque.front() == 2);

	// 4) Map: 키 순서로 정렬, 찾기
	Map<Int32, Int32> map;
	map[3] = 30;
	map[1] = 10;
	map[2] = 20;
	const bool mapOk = (map.size() == 3 && map.begin()->first == 1 && map.find(2) != map.end() && map.find(2)->second == 20 && map.find(4) == map.end());

	// 5) Set: 중복은 무시, 키 순서로 정렬
	Set<Int32> set;
	set.insert(2);
	set.insert(1);
	set.insert(2);
	const bool setOk = (set.size() == 2 && *set.begin() == 1);

	// 6) HashMap: 넣고 찾기
	HashMap<Int32, Int32> hashMap;
	for (Int32 i = 0; i < 100; ++i)
		hashMap[i] = i * 2;
	const bool hashMapOk = (hashMap.size() == 100 && hashMap.at(50) == 100 && hashMap.count(100) == 0);

	// 7) HashSet: 중복은 무시
	HashSet<Int32> hashSet;
	hashSet.insert(7);
	hashSet.insert(7);
	hashSet.insert(8);
	const bool hashSetOk = (hashSet.size() == 2 && hashSet.count(7) == 1);

	// 8) Queue: 먼저 넣은 것이 먼저 나온다 (FIFO)
	Queue<Int32> queue;
	queue.push(1);
	queue.push(2);
	queue.push(3);
	const bool queueFrontOk = (queue.front() == 1);
	queue.pop();
	const bool queueOk = (queueFrontOk && queue.front() == 2 && queue.size() == 2);

	// 9) Stack: 나중에 넣은 것이 먼저 나온다 (LIFO)
	Stack<Int32> stack;
	stack.push(1);
	stack.push(2);
	stack.push(3);
	const bool stackTopOk = (stack.top() == 3);
	stack.pop();
	const bool stackOk = (stackTopOk && stack.top() == 2 && stack.size() == 2);

	// 10) PriorityQueue: 큰 값부터 나온다
	PriorityQueue<Int32> priorityQueue;
	priorityQueue.push(5);
	priorityQueue.push(1);
	priorityQueue.push(9);
	priorityQueue.push(3);
	Vector<Int32> popped;
	while (priorityQueue.empty() == false)
	{
		popped.push_back(priorityQueue.top());
		priorityQueue.pop();
	}
	const bool priorityQueueOk = (popped.size() == 4 && popped[0] == 9 && popped[1] == 5 && popped[2] == 3 && popped[3] == 1);

	if (vectorOk == false || listOk == false || dequeOk == false || mapOk == false || setOk == false
		|| hashMapOk == false || hashSetOk == false || queueOk == false || stackOk == false || priorityQueueOk == false)
	{
		std::cout << "[ContainerAliases] FAIL : vector " << vectorOk << ", list " << listOk << ", deque " << dequeOk
			<< ", map " << mapOk << ", set " << setOk << ", hashMap " << hashMapOk << ", hashSet " << hashSetOk
			<< ", queue " << queueOk << ", stack " << stackOk << ", priorityQueue " << priorityQueueOk << std::endl;
		return;
	}

	std::cout << "[ContainerAliases] OK" << std::endl;
}

void ContainerString()
{
	// 1) 짧은 문자열
	String shortText = "Hello";
	const bool shortOk = (shortText.size() == 5 && shortText == "Hello");

	// 2) 긴 문자열 (16자 이상)
	String longText = "OogieEngine Server Memory";
	const bool longOk = (longText.size() == 25 && longText == "OogieEngine Server Memory");

	// 3) 이어 붙이기: 짧은 문자열이 길어지는 경우
	String joined = shortText;
	joined += ", ";
	joined += longText;
	const bool joinOk = (joined == "Hello, OogieEngine Server Memory" && joined.size() == 32);

	// 4) WString
	WString wideText = L"Wide";
	wideText += L" String Test 1234";
	const bool wideOk = (wideText == L"Wide String Test 1234" && wideText.size() == 21);

	if (shortOk == false || longOk == false || joinOk == false || wideOk == false)
	{
		std::cout << "[ContainerString] FAIL : short " << shortOk << ", long " << longOk << ", join " << joinOk << ", wide " << wideOk << std::endl;
		return;
	}

	std::cout << "[ContainerString] OK" << std::endl;
}

/*
	[Memory 테스트] ObjectPool
*/
void ObjectPoolPopPush()
{
	MemoryTestKnight::SConstructCount = 0;
	MemoryTestKnight::SDestructCount = 0;

	// 1) Pop: 생성자가 한 번 호출되고, 인자가 그대로 전달되고, 주소가 16바이트 정렬이어야 한다
	MemoryTestKnight* pKnight = ObjectPool<MemoryTestKnight>::Pop(100, 10);
	if (MemoryTestKnight::SConstructCount != 1 || MemoryTestKnight::SDestructCount != 0)
	{
		std::cout << "[ObjectPoolPopPush] FAIL : Pop 후 생성자/소멸자 호출 횟수 (construct "
			<< MemoryTestKnight::SConstructCount << ", destruct " << MemoryTestKnight::SDestructCount << ")" << std::endl;
		return;
	}
	if (pKnight->hp_ != 100 || pKnight->attack_ != 10)
	{
		std::cout << "[ObjectPoolPopPush] FAIL : 생성자 인자 전달 (hp " << pKnight->hp_ << ", attack " << pKnight->attack_ << ")" << std::endl;
		return;
	}
	if (reinterpret_cast<UIntPtr>(pKnight) % 16 != 0)
	{
		std::cout << "[ObjectPoolPopPush] FAIL : 16바이트 정렬이 아니다 (" << pKnight << ")" << std::endl;
		return;
	}

	// 2) Push: 소멸자가 한 번 호출되어야 한다
	[[maybe_unused]] MemoryTestKnight* pFirstAddr = pKnight;
	ObjectPool<MemoryTestKnight>::Push(pKnight);
	if (MemoryTestKnight::SDestructCount != 1)
	{
		std::cout << "[ObjectPoolPopPush] FAIL : Push 후 소멸자 호출 횟수 (destruct " << MemoryTestKnight::SDestructCount << ")" << std::endl;
		return;
	}

	// 3) Push(nullptr): 크래시 없이 아무 일도 하지 않아야 한다 (소멸자 호출 X)
	MemoryTestKnight* pNullKnight = nullptr;
	ObjectPool<MemoryTestKnight>::Push(pNullKnight);
	if (MemoryTestKnight::SDestructCount != 1)
	{
		std::cout << "[ObjectPoolPopPush] FAIL : Push(nullptr)이 소멸자를 호출했다 (destruct " << MemoryTestKnight::SDestructCount << ")" << std::endl;
		return;
	}

#ifdef _DEBUG
	// Debug는 StompAllocator라 풀을 거치지 않는다 → 재사용은 검사하지 않는다
	std::cout << "[ObjectPoolPopPush] OK (재사용 검사는 Release만)" << std::endl;
#else
	// 4) Release만: 돌려준 블록을 다음 Pop이 다시 받아야 한다
	MemoryTestKnight* pSecond = ObjectPool<MemoryTestKnight>::Pop(200, 20);
	const bool reused = IsSameBlock(pSecond, pFirstAddr);
	const bool constructed = (pSecond->hp_ == 200 && pSecond->attack_ == 20);
	ObjectPool<MemoryTestKnight>::Push(pSecond);

	if (reused == false || constructed == false)
	{
		std::cout << "[ObjectPoolPopPush] FAIL : reused " << reused << ", constructed " << constructed << std::endl;
		return;
	}

	std::cout << "[ObjectPoolPopPush] OK" << std::endl;
#endif
}

// ObjectPoolConcurrent 전용. 생성할 때 모든 칸을 mark로 채운다
// (MemoryTestKnight의 static 카운터는 atomic이 아니라 여러 스레드에서 쓰면 데이터 레이스가 된다)
class ObjectPoolTestBlock
{
public:
	ObjectPoolTestBlock(Int32 mark)
	{
		for (Int32 i = 0; i < VALUE_COUNT; ++i)
			values_[i] = mark;
	}

	static constexpr Int32 VALUE_COUNT = 16;
	Int32 values_[VALUE_COUNT];
};

void ObjectPoolConcurrent()
{
	constexpr Int32 THREAD_COUNT = 4;
	constexpr Int32 REPEAT_COUNT = 10'000;

	Atomic<Int32> badDataCount{ 0 };

	for (Int32 t = 0; t < THREAD_COUNT; ++t)
	{
		GThreadManager->Launch([&badDataCount, t]()
			{
				// 스레드마다 다른 값으로 채운다. 두 스레드가 같은 블록을 동시에 받으면 값이 섞인다
				const Int32 mark = t + 1;

				for (Int32 i = 0; i < REPEAT_COUNT; ++i)
				{
					ObjectPoolTestBlock* pBlock = ObjectPool<ObjectPoolTestBlock>::Pop(mark);

					for (Int32 j = 0; j < ObjectPoolTestBlock::VALUE_COUNT; ++j)
					{
						if (pBlock->values_[j] != mark)
						{
							badDataCount.fetch_add(1);
							break;
						}
					}

					ObjectPool<ObjectPoolTestBlock>::Push(pBlock);
				}
			});
	}
	GThreadManager->Join();

	if (badDataCount.load() != 0)
	{
		std::cout << "[ObjectPoolConcurrent] FAIL : bad data " << badDataCount.load() << " (expected 0)" << std::endl;
		return;
	}

	std::cout << "[ObjectPoolConcurrent] OK" << std::endl;
}

void ObjectPoolMakeShared()
{
	// 다른 테스트가 먼저 MemoryTestKnight를 써도 기댓값이 틀어지지 않게 초기화한다
	MemoryTestKnight::SConstructCount = 0;
	MemoryTestKnight::SDestructCount = 0;

	// 1) 생성: 참조 1개, 생성자 1회, 인자가 그대로 전달되어야 한다
	SharedPtr<MemoryTestKnight> pKnight = ObjectPool<MemoryTestKnight>::MakeShared(100, 10);
	const bool constructed = (pKnight.use_count() == 1 && MemoryTestKnight::SConstructCount == 1
		&& pKnight->hp_ == 100 && pKnight->attack_ == 10);
	if (constructed == false)
	{
		std::cout << "[ObjectPoolMakeShared] FAIL : 생성 직후 use_count " << pKnight.use_count()
			<< ", construct " << MemoryTestKnight::SConstructCount << std::endl;
		return;
	}

	// 2) 복사: 참조 2개. 복사본을 먼저 놓아도 객체는 살아 있어야 한다
	SharedPtr<MemoryTestKnight> pCopy = pKnight;
	const bool copied = (pKnight.use_count() == 2);
	pCopy.reset();
	const bool aliveAfterCopyReset = (pKnight.use_count() == 1 && MemoryTestKnight::SDestructCount == 0);
	if (copied == false || aliveAfterCopyReset == false)
	{
		std::cout << "[ObjectPoolMakeShared] FAIL : copied " << copied << ", alive after copy reset " << aliveAfterCopyReset
			<< " (destruct " << MemoryTestKnight::SDestructCount << ")" << std::endl;
		return;
	}

	// 3) weak_ptr을 남긴 채 마지막 SharedPtr를 놓는다 → 삭제자(Push)가 불려 소멸자 1회
	std::weak_ptr<MemoryTestKnight> weak = pKnight;
	[[maybe_unused]] MemoryTestKnight* pFirstAddr = pKnight.get();
	pKnight.reset();
	if (MemoryTestKnight::SDestructCount != 1 || weak.expired() == false)
	{
		std::cout << "[ObjectPoolMakeShared] FAIL : 마지막 reset 후 destruct " << MemoryTestKnight::SDestructCount
			<< " (expected 1), expired " << weak.expired() << std::endl;
		return;
	}

#ifdef _DEBUG
	// Debug는 StompAllocator라 풀을 거치지 않는다 → 재사용은 검사하지 않는다
	std::cout << "[ObjectPoolMakeShared] OK (풀 반납/재사용 검사는 Release만)" << std::endl;
#else
	// 4) Release만: weak_ptr이 살아 있어도 객체 블록은 이미 풀로 돌아갔어야 한다 → 다시 만들면 같은 주소를 받는다
	SharedPtr<MemoryTestKnight> pSecond = ObjectPool<MemoryTestKnight>::MakeShared(200, 20);
	const bool reused = IsSameBlock(pSecond.get(), pFirstAddr);
	const bool secondConstructed = (pSecond->hp_ == 200 && pSecond->attack_ == 20);
	pSecond.reset();
	weak.reset();

	if (reused == false || secondConstructed == false)
	{
		std::cout << "[ObjectPoolMakeShared] FAIL : reused " << reused << ", constructed " << secondConstructed << std::endl;
		return;
	}

	std::cout << "[ObjectPoolMakeShared] OK" << std::endl;
#endif
}

void CrashMemoryDoubleRelease()
{
	void* pPtr = GMemory->Allocate(100);
	GMemory->Release(pPtr);

	// 이미 풀에 돌아간 블록을 또 해제한다 → Release의 ASSERT_CRASH(blockSize > 0)
	GMemory->Release(pPtr);

	std::cout << "[CrashMemoryDoubleRelease] FAIL : 크래시가 나지 않았다" << std::endl;
}

/*
	[Network 테스트] SocketUtils
*/
void SocketCreateClose()
{
	// 1) 만들기: 논블로킹, CLOEXEC이 켜진 TCP 소켓이어야 한다
	Int32 socket = SocketUtils::CreateSocket();
	if (socket == SocketUtils::INVALID_SOCKET_FD)
	{
		std::cout << "[SocketCreateClose] FAIL : 소켓을 만들지 못했다 (errno " << errno << ")" << std::endl;
		return;
	}

	int type = 0;
	socklen_t typeSize = sizeof(type);
	::getsockopt(socket, SOL_SOCKET, SO_TYPE, &type, &typeSize);
	const bool isTcp = (type == SOCK_STREAM);
	const bool nonBlocking = (::fcntl(socket, F_GETFL) & O_NONBLOCK) != 0;
	const bool closeOnExec = (::fcntl(socket, F_GETFD) & FD_CLOEXEC) != 0;

	// 2) 닫기: 커널에서도 닫히고, 변수는 INVALID_SOCKET_FD가 된다. 한 번 더 불러도 그대로다
	const Int32 oldFd = socket;
	SocketUtils::Close(socket);
	const bool closed = (::fcntl(oldFd, F_GETFD) == -1 && errno == EBADF);
	SocketUtils::Close(socket);
	const bool invalidated = (socket == SocketUtils::INVALID_SOCKET_FD);

	// 3) fd를 더 만들 수 없을 때: 크래시 없이 INVALID_SOCKET_FD를 돌려준다. 한도를 잠깐 0으로 낮춰 흉내 낸다
	rlimit oldLimit = {};
	::getrlimit(RLIMIT_NOFILE, &oldLimit);
	rlimit noFd = oldLimit;
	noFd.rlim_cur = 0;
	::setrlimit(RLIMIT_NOFILE, &noFd);
	Int32 failed = SocketUtils::CreateSocket();
	::setrlimit(RLIMIT_NOFILE, &oldLimit);
	const bool failSafe = (failed == SocketUtils::INVALID_SOCKET_FD);
	SocketUtils::Close(failed);

	if (isTcp == false || nonBlocking == false || closeOnExec == false || closed == false || invalidated == false || failSafe == false)
	{
		std::cout << "[SocketCreateClose] FAIL : isTcp " << isTcp << ", nonBlocking " << nonBlocking << ", closeOnExec " << closeOnExec
			<< ", closed " << closed << ", invalidated " << invalidated << ", failSafe " << failSafe << std::endl;
		return;
	}

	std::cout << "[SocketCreateClose] OK" << std::endl;
}

// 커널에 저장된 정수 옵션 값을 읽는다. 읽지 못하면 -1
static Int32 ReadSocketOption(Int32 socket, Int32 level, Int32 name)
{
	Int32 value = 0;
	socklen_t size = sizeof(value);
	if (::getsockopt(socket, level, name, &value, &size) != 0)
		return -1;
	return value;
}

void SocketOptions()
{
	Int32 socket = SocketUtils::CreateSocket();

	// 1) 켜고 끈 값이 커널에 그대로 들어갔는지 다시 읽어 확인한다
	const bool reuseOn = SocketUtils::SetReuseAddress(socket, true) && ReadSocketOption(socket, SOL_SOCKET, SO_REUSEADDR) != 0;
	const bool reuseOff = SocketUtils::SetReuseAddress(socket, false) && ReadSocketOption(socket, SOL_SOCKET, SO_REUSEADDR) == 0;
	const bool noDelayOn = SocketUtils::SetTcpNoDelay(socket, true) && ReadSocketOption(socket, IPPROTO_TCP, TCP_NODELAY) != 0;
	const bool noDelayOff = SocketUtils::SetTcpNoDelay(socket, false) && ReadSocketOption(socket, IPPROTO_TCP, TCP_NODELAY) == 0;

	linger option = {};
	socklen_t optionSize = sizeof(option);
	bool lingerOn = SocketUtils::SetLinger(socket, true, 3);
	::getsockopt(socket, SOL_SOCKET, SO_LINGER, &option, &optionSize);
	lingerOn = lingerOn && option.l_onoff != 0 && option.l_linger == 3;
	bool lingerOff = SocketUtils::SetLinger(socket, false, 0);
	::getsockopt(socket, SOL_SOCKET, SO_LINGER, &option, &optionSize);
	lingerOff = lingerOff && option.l_onoff == 0;

	// 2) 닫힌 소켓에는 실패를 돌려준다
	SocketUtils::Close(socket);
	const bool failSafe = SocketUtils::SetReuseAddress(socket, true) == false
		&& SocketUtils::SetTcpNoDelay(socket, true) == false
		&& SocketUtils::SetLinger(socket, true, 0) == false;

	if (reuseOn == false || reuseOff == false || noDelayOn == false || noDelayOff == false || lingerOn == false || lingerOff == false || failSafe == false)
	{
		std::cout << "[SocketOptions] FAIL : reuseOn " << reuseOn << ", reuseOff " << reuseOff << ", noDelayOn " << noDelayOn << ", noDelayOff " << noDelayOff
			<< ", lingerOn " << lingerOn << ", lingerOff " << lingerOff << ", failSafe " << failSafe << std::endl;
		return;
	}

	std::cout << "[SocketOptions] OK" << std::endl;
}

void SocketBindListen()
{
	// 1) 포트 0으로 bind하면 커널이 빈 포트를 골라 준다. 그 번호를 알아낸 뒤 닫는다
	Int32 probe = SocketUtils::CreateSocket();
	bool bindAny = SocketUtils::BindAnyAddress(probe, 0);
	sockaddr_in address = {};
	socklen_t addressSize = sizeof(address);
	::getsockname(probe, reinterpret_cast<sockaddr*>(&address), &addressSize);
	const UInt16 port = ntohs(address.sin_port);
	SocketUtils::Close(probe);

	// 2) 그 포트를 직접 지정해서 연다. 커널에 저장된 포트와 IP가 지정한 값과 같아야 한다
	Int32 server = SocketUtils::CreateSocket();
	SocketUtils::SetReuseAddress(server, true);
	const bool opened = SocketUtils::BindAnyAddress(server, port) && SocketUtils::Listen(server);
	address = {};
	addressSize = sizeof(address);
	::getsockname(server, reinterpret_cast<sockaddr*>(&address), &addressSize);
	bindAny = bindAny && address.sin_addr.s_addr == htonl(INADDR_ANY);
	const bool samePort = (port != 0 && ntohs(address.sin_port) == port);

	// 3) 이미 열려 있는 포트는 SO_REUSEADDR를 켜도 다시 열 수 없다
	Int32 second = SocketUtils::CreateSocket();
	SocketUtils::SetReuseAddress(second, true);
	const bool portInUse = SocketUtils::BindAnyAddress(second, port) == false;
	SocketUtils::Close(second);

	// 4) 이 포트로 실제로 접속한다 (최대 1초 기다린다)
	Int32 client = SocketUtils::CreateSocket();
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	::connect(client, reinterpret_cast<const sockaddr*>(&address), sizeof(address));
	pollfd waiting = { server, POLLIN, 0 };
	::poll(&waiting, 1, 1000);
	Int32 accepted = ::accept(server, nullptr, nullptr);
	const bool connected = (accepted != SocketUtils::INVALID_SOCKET_FD);

	SocketUtils::Close(accepted);
	SocketUtils::Close(client);
	SocketUtils::Close(server);

	// 5) 닫힌 소켓에는 실패를 돌려준다
	const bool failSafe = SocketUtils::BindAnyAddress(server, port) == false && SocketUtils::Listen(server) == false;

	if (bindAny == false || opened == false || samePort == false || portInUse == false || connected == false || failSafe == false)
	{
		std::cout << "[SocketBindListen] FAIL : bindAny " << bindAny << ", opened " << opened << ", samePort " << samePort
			<< ", portInUse " << portInUse << ", connected " << connected << ", failSafe " << failSafe << std::endl;
		return;
	}

	std::cout << "[SocketBindListen] OK" << std::endl;
}

/*
	[Network 테스트] NetAddress
*/
void NetAddressConvert()
{
	// 1) 글자 → NetAddress → 글자: 값이 그대로여야 한다
	NetAddress address;
	const bool parsed = NetAddress::Parse("192.168.0.15", 7777, address)
		&& address.GetIpString() == "192.168.0.15" && address.GetPort() == 7777;

	// 2) sockaddr_in에는 네트워크 순서(큰 자리부터)로 들어간다. 7777 = 0x1E61
	const sockaddr_in kernelAddress = address.ToSockAddr();
	const BYTE* pPort = reinterpret_cast<const BYTE*>(&kernelAddress.sin_port);
	const BYTE* pIp = reinterpret_cast<const BYTE*>(&kernelAddress.sin_addr);
	const bool networkOrder = kernelAddress.sin_family == AF_INET
		&& pPort[0] == 0x1E && pPort[1] == 0x61
		&& pIp[0] == 192 && pIp[1] == 168 && pIp[2] == 0 && pIp[3] == 15;

	// 3) sockaddr_in → NetAddress: 처음 값으로 돌아온다
	const NetAddress restored(kernelAddress);
	const bool roundTrip = restored.GetIpString() == "192.168.0.15" && restored.GetPort() == 7777;

	// 4) 잘못된 글자는 거르고, 원래 값을 바꾸지 않는다
	bool rejected = true;
	for (const char* pWrong : { "", "abc", "256.0.0.1", "1.2.3", "1.2.3.4.5", " 127.0.0.1" })
	{
		if (NetAddress::Parse(pWrong, 1, address))
			rejected = false;
	}
	const bool unchanged = address.GetIpString() == "192.168.0.15" && address.GetPort() == 7777;

	// 5) 가장 긴 주소와 기본값
	NetAddress longest;
	const bool edge = longest.GetIpString() == "0.0.0.0" && longest.GetPort() == 0
		&& NetAddress::Parse("255.255.255.255", 65535, longest)
		&& longest.GetIpString() == "255.255.255.255" && longest.GetPort() == 65535;

	if (parsed == false || networkOrder == false || roundTrip == false || rejected == false || unchanged == false || edge == false)
	{
		std::cout << "[NetAddressConvert] FAIL : parsed " << parsed << ", networkOrder " << networkOrder << ", roundTrip " << roundTrip
			<< ", rejected " << rejected << ", unchanged " << unchanged << ", edge " << edge << std::endl;
		return;
	}

	std::cout << "[NetAddressConvert] OK" << std::endl;
}

/*
	[Network 테스트] EpollCore
*/
class EpollTestObject : public EpollObject
{
public:
	EpollTestObject(Int32 fd) : fd_(fd) {}
	virtual Int32 GetFd() const override { return fd_; }
	virtual void Dispatch(UInt32) override {}

private:
	Int32 fd_;
};

// 커널이 보여 주는 epoll의 목록(/proc/self/fdinfo)에서 이 소켓을 찾는다. 소식 종류와 맡긴 주소까지 같아야 true
static bool IsInEpollList(Int32 epollFd, const EpollObject& object, UInt32 events)
{
	std::ifstream file("/proc/self/fdinfo/" + std::to_string(epollFd));
	std::string line;
	while (std::getline(file, line))
	{
		int fd = 0;
		unsigned int savedEvents = 0;
		unsigned long long data = 0;
		if (std::sscanf(line.c_str(), "tfd: %d events: %x data: %llx", &fd, &savedEvents, &data) != 3)
			continue;
		if (fd == object.GetFd())
			return (savedEvents & events) == events && data == reinterpret_cast<UIntPtr>(&object);
	}
	return false;
}

void EpollRegister()
{
	Int32 socket = SocketUtils::CreateSocket();
	EpollTestObject object(socket);

	// 커널은 비어 있는 가장 작은 번호를 준다. 방금 닫은 번호를 다음에 만드는 epoll이 받는다
	Int32 probe = SocketUtils::CreateSocket();
	const Int32 epollFd = probe;
	SocketUtils::Close(probe);

	bool registered = false;
	bool duplicateFails = false;
	bool unregistered = false;
	bool registerAgain = false;
	bool closedFails = false;
	{
		EpollCore core;

		// 1) 등록하면 커널의 목록에 소켓, 소식 종류, 객체 주소가 들어간다
		registered = core.Register(&object, EPOLLIN) && IsInEpollList(epollFd, object, EPOLLIN);

		// 2) 같은 소켓은 두 번 등록할 수 없고, 처음 등록은 그대로 남는다
		duplicateFails = core.Register(&object, EPOLLIN) == false && IsInEpollList(epollFd, object, EPOLLIN);

		// 3) 빼면 목록에서 사라진다. 이미 뺀 소켓은 다시 뺄 수 없다
		unregistered = core.Unregister(&object) && IsInEpollList(epollFd, object, EPOLLIN) == false
			&& core.Unregister(&object) == false;

		// 4) 뺀 뒤에는 다시 등록할 수 있다
		registerAgain = core.Register(&object, EPOLLIN) && core.Unregister(&object);

		// 5) 닫힌 소켓 번호는 등록할 수 없다
		EpollTestObject closedObject(SocketUtils::INVALID_SOCKET_FD);
		closedFails = core.Register(&closedObject, EPOLLIN) == false;
	}

	// 6) EpollCore가 사라지면 epoll도 닫힌다
	const bool closed = ::fcntl(epollFd, F_GETFD) == -1;
	SocketUtils::Close(socket);

	if (registered == false || duplicateFails == false || unregistered == false || registerAgain == false || closedFails == false || closed == false)
	{
		std::cout << "[EpollRegister] FAIL : registered " << registered << ", duplicateFails " << duplicateFails << ", unregistered " << unregistered
			<< ", registerAgain " << registerAgain << ", closedFails " << closedFails << ", closed " << closed << std::endl;
		return;
	}

	std::cout << "[EpollRegister] OK" << std::endl;
}

// 불린 횟수와 받은 소식을 기억하고, 온 데이터를 읽는 객체
class EpollReadObject : public EpollObject
{
public:
	EpollReadObject(Int32 fd) : fd_(fd) {}
	virtual Int32 GetFd() const override { return fd_; }
	virtual void Dispatch(UInt32 events) override
	{
		++callCount_;
		lastEvents_ = events;
		char buffer[16];
		if (::recv(fd_, buffer, sizeof(buffer), MSG_DONTWAIT) > 0)
			++readCount_;
	}

	Int32 callCount_ = 0;
	Int32 readCount_ = 0;
	UInt32 lastEvents_ = 0;

private:
	Int32 fd_;
};

static volatile std::sig_atomic_t SAlarmCount = 0;
static void OnAlarm(int) { SAlarmCount = SAlarmCount + 1; }

void EpollDispatch()
{
	// 서로 연결된 소켓 두 쌍. [0]은 epoll이 지켜보고, [1]로 데이터를 보낸다
	int pairA[2];
	int pairB[2];
	::socketpair(AF_UNIX, SOCK_STREAM, 0, pairA);
	::socketpair(AF_UNIX, SOCK_STREAM, 0, pairB);
	EpollReadObject objectA(pairA[0]);
	EpollReadObject objectB(pairB[0]);

	// 다음에 만드는 epoll이 받을 번호 (EpollRegister와 같은 방법)
	Int32 probe = SocketUtils::CreateSocket();
	const Int32 epollFd = probe;
	SocketUtils::Close(probe);

	bool timeoutOk = false;
	bool onlyReady = false;
	bool eventsOk = false;
	bool bothReady = false;
	bool signalOk = false;
	bool errorFails = false;
	{
		EpollCore core;
		core.Register(&objectA, EPOLLIN);
		core.Register(&objectB, EPOLLIN);

		// 1) 소식이 없으면 아무도 부르지 않는다. 시간 초과는 오류가 아니다
		timeoutOk = core.Dispatch(10) && objectA.callCount_ == 0 && objectB.callCount_ == 0;

		// 2) 데이터가 온 객체만 부르고, 소식의 종류를 넘긴다
		::send(pairA[1], "a", 1, 0);
		onlyReady = core.Dispatch(1000) && objectA.callCount_ == 1 && objectA.readCount_ == 1 && objectB.callCount_ == 0;
		eventsOk = objectA.lastEvents_ == EPOLLIN;

		// 3) 둘 다 데이터가 오면 한 번에 둘 다 부른다
		::send(pairA[1], "a", 1, 0);
		::send(pairB[1], "b", 1, 0);
		bothReady = core.Dispatch(1000) && objectA.readCount_ == 2 && objectB.readCount_ == 1;

		// 4) 기다리는 중에 시그널이 와도 오류로 보지 않는다 (50ms 뒤에 SIGALRM)
		struct sigaction action = {};
		struct sigaction oldAction = {};
		action.sa_handler = OnAlarm;
		::sigaction(SIGALRM, &action, &oldAction);
		itimerval timer = {};
		timer.it_value.tv_usec = 50 * 1000;
		SAlarmCount = 0;
		::setitimer(ITIMER_REAL, &timer, nullptr);
		signalOk = core.Dispatch(1000) && SAlarmCount == 1;
		::sigaction(SIGALRM, &oldAction, nullptr);

		// 5) epoll이 닫혀 있으면 진짜 오류이므로 false
		::close(epollFd);
		errorFails = core.Dispatch(0) == false;
	}

	for (int fd : { pairA[0], pairA[1], pairB[0], pairB[1] })
		::close(fd);

	if (timeoutOk == false || onlyReady == false || eventsOk == false || bothReady == false || signalOk == false || errorFails == false)
	{
		std::cout << "[EpollDispatch] FAIL : timeoutOk " << timeoutOk << ", onlyReady " << onlyReady << ", eventsOk " << eventsOk
			<< ", bothReady " << bothReady << ", signalOk " << signalOk << ", errorFails " << errorFails << std::endl;
		return;
	}

	std::cout << "[EpollDispatch] OK" << std::endl;
}

// 이 프로세스가 열어 둔 fd의 개수 (0~255번만 센다)
static Int32 CountOpenFds()
{
	Int32 count = 0;
	for (int fd = 0; fd < 256; ++fd)
	{
		if (::fcntl(fd, F_GETFD) != -1)
			++count;
	}
	return count;
}

void EpollStop()
{
	constexpr Int32 WORKER_COUNT = 4;
	const Int32 fdCountBefore = CountOpenFds();

	bool sleeping = false;
	bool allStopped = false;
	bool stillStopped = false;
	{
		EpollCore core;
		Atomic<Int32> wakeCount = 0;
		Atomic<Int32> finishedCount = 0;

		// 소식이 없으면 5초 동안 잔다. 깨우기에 실패해도 테스트가 영원히 멈추지 않게 -1 대신 쓴다
		for (Int32 i = 0; i < WORKER_COUNT; ++i)
		{
			GThreadManager->Launch([&]()
				{
					while (core.IsStopped() == false)
					{
						core.Dispatch(5000);
						++wakeCount;
					}
					++finishedCount;
				});
		}

		// 1) Stop을 부르기 전에는 아무도 깨어나지 않는다
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
		sleeping = core.IsStopped() == false && wakeCount == 0 && finishedCount == 0;

		// 2) Stop 한 번으로 모두 끝난다 (5초를 채우지 않고, 1초 안에)
		core.Stop();
		for (Int32 i = 0; i < 100 && finishedCount != WORKER_COUNT; ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		allStopped = core.IsStopped() && finishedCount == WORKER_COUNT;
		GThreadManager->Join();

		// 3) 종료한 뒤에 늦게 온 스레드도 잠들지 않는다
		const auto start = std::chrono::steady_clock::now();
		const bool dispatched = core.Dispatch(1000);
		stillStopped = dispatched && std::chrono::steady_clock::now() - start < std::chrono::milliseconds(500);
	}

	// 4) EpollCore가 사라지면 연 fd를 모두 닫는다
	const bool closed = CountOpenFds() == fdCountBefore;

	if (sleeping == false || allStopped == false || stillStopped == false || closed == false)
	{
		std::cout << "[EpollStop] FAIL : sleeping " << sleeping << ", allStopped " << allStopped
			<< ", stillStopped " << stillStopped << ", closed " << closed << std::endl;
		return;
	}

	std::cout << "[EpollStop] OK" << std::endl;
}

// 데이터를 1바이트씩 천천히 처리하고, 끝나면 알림을 다시 켜는 객체. 동시에 처리한 스레드 수를 센다
class EpollOneShotObject : public EpollObject
{
public:
	EpollOneShotObject(EpollCore* pCore, Int32 fd) : pCore_(pCore), fd_(fd) {}
	virtual Int32 GetFd() const override { return fd_; }
	virtual void Dispatch(UInt32) override
	{
		if (++workingCount_ > 1)
			overlapped_ = true;

		char data = 0;
		if (::recv(fd_, &data, 1, MSG_DONTWAIT) == 1)
			++readCount_;
		std::this_thread::sleep_for(std::chrono::milliseconds(1));

		--workingCount_;
		pCore_->Modify(this, EPOLLIN | EPOLLONESHOT);
	}

	Atomic<Int32> workingCount_ = 0;
	Atomic<Int32> readCount_ = 0;
	Atomic<bool> overlapped_ = false;

private:
	EpollCore* pCore_;
	Int32 fd_;
};

void EpollOneShot()
{
	int pair[2];
	::socketpair(AF_UNIX, SOCK_STREAM, 0, pair);

	bool firstNews = false;
	bool silent = false;
	bool modifyWakes = false;
	bool failSafe = false;
	bool oneByOne = false;

	// 1) 스레드 하나로 순서대로 확인한다
	{
		EpollCore core;
		EpollReadObject object(pair[0]);
		failSafe = core.Modify(&object, EPOLLIN) == false;    // 등록하기 전에는 실패
		core.Register(&object, EPOLLIN | EPOLLONESHOT);

		// 첫 소식은 온다
		::send(pair[1], "a", 1, 0);
		firstNews = core.Dispatch(1000) && object.callCount_ == 1;

		// 알림이 꺼져서 다음 데이터가 와도 조용하다. 목록에는 남아 있어 다시 등록할 수 없다
		::send(pair[1], "b", 1, 0);
		silent = core.Dispatch(50) && object.callCount_ == 1;
		failSafe = failSafe && core.Register(&object, EPOLLIN | EPOLLONESHOT) == false;

		// 다시 켜면 기다리던 데이터의 소식이 온다
		modifyWakes = core.Modify(&object, EPOLLIN | EPOLLONESHOT) && core.Dispatch(1000)
			&& object.callCount_ == 2 && object.readCount_ == 2 && object.lastEvents_ == EPOLLIN;
	}

	// 2) 워커 4개가 한 소켓의 데이터 100개를 처리한다. 겹치지 않고, 빠뜨리지도 않는다
	{
		constexpr Int32 WORKER_COUNT = 4;
		constexpr Int32 DATA_COUNT = 100;
		EpollCore core;
		EpollOneShotObject object(&core, pair[0]);
		core.Register(&object, EPOLLIN | EPOLLONESHOT);

		for (Int32 i = 0; i < WORKER_COUNT; ++i)
		{
			GThreadManager->Launch([&]()
				{
					while (core.IsStopped() == false)
						core.Dispatch(5000);
				});
		}

		for (Int32 i = 0; i < DATA_COUNT; ++i)
			::send(pair[1], "c", 1, 0);
		for (Int32 i = 0; i < 300 && object.readCount_ != DATA_COUNT; ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(10));

		core.Stop();
		GThreadManager->Join();
		oneByOne = object.overlapped_ == false && object.readCount_ == DATA_COUNT;
	}

	::close(pair[0]);
	::close(pair[1]);

	if (firstNews == false || silent == false || modifyWakes == false || failSafe == false || oneByOne == false)
	{
		std::cout << "[EpollOneShot] FAIL : firstNews " << firstNews << ", silent " << silent << ", modifyWakes " << modifyWakes
			<< ", failSafe " << failSafe << ", oneByOne " << oneByOne << std::endl;
		return;
	}

	std::cout << "[EpollOneShot] OK" << std::endl;
}

/*
	[Network 테스트] Accept
*/
void SocketAccept()
{
	// 빈 포트로 서버를 열고, 커널이 골라 준 포트를 알아낸다
	Int32 server = SocketUtils::CreateSocket();
	SocketUtils::BindAnyAddress(server, 0);
	SocketUtils::Listen(server);
	sockaddr_in kernelAddress = {};
	socklen_t addressSize = sizeof(kernelAddress);
	::getsockname(server, reinterpret_cast<sockaddr*>(&kernelAddress), &addressSize);
	NetAddress serverAddress;
	NetAddress::Parse("127.0.0.1", NetAddress(kernelAddress).GetPort(), serverAddress);

	// 1) 줄에 아무도 없으면 기다리지 않고 EAGAIN으로 돌아온다. 주소는 바뀌지 않는다
	NetAddress address;
	NetAddress::Parse("1.2.3.4", 5, address);
	errno = 0;
	const bool empty = SocketUtils::Accept(server, address) == SocketUtils::INVALID_SOCKET_FD
		&& errno == EAGAIN && address.GetIpString() == "1.2.3.4" && address.GetPort() == 5;

	// 2) 두 명이 접속하면, 부를 때마다 온 순서대로 한 명씩 나온다
	constexpr Int32 CLIENT_COUNT = 2;
	Int32 clients[CLIENT_COUNT];
	Int32 accepted[CLIENT_COUNT];
	bool addressOk = true;
	bool optionOk = true;
	bool connected = true;
	const sockaddr_in target = serverAddress.ToSockAddr();
	for (Int32 i = 0; i < CLIENT_COUNT; ++i)
	{
		clients[i] = SocketUtils::CreateSocket();
		::connect(clients[i], reinterpret_cast<const sockaddr*>(&target), sizeof(target));
		pollfd waiting = { clients[i], POLLOUT, 0 };    // 연결이 끝날 때까지 최대 1초 기다린다
		::poll(&waiting, 1, 1000);
	}
	for (Int32 i = 0; i < CLIENT_COUNT; ++i)
	{
		pollfd waiting = { server, POLLIN, 0 };
		::poll(&waiting, 1, 1000);
		accepted[i] = SocketUtils::Accept(server, address);

		// 받은 주소는 클라이언트 자신이 쓰는 주소와 같아야 한다
		addressSize = sizeof(kernelAddress);
		::getsockname(clients[i], reinterpret_cast<sockaddr*>(&kernelAddress), &addressSize);
		if (address.GetIpString() != "127.0.0.1" || address.GetPort() != NetAddress(kernelAddress).GetPort())
			addressOk = false;

		if ((::fcntl(accepted[i], F_GETFL) & O_NONBLOCK) == 0 || (::fcntl(accepted[i], F_GETFD) & FD_CLOEXEC) == 0)
			optionOk = false;

		// 새 소켓으로 그 유저의 데이터가 들어온다
		const char sent = static_cast<char>('A' + i);
		char received = 0;
		::send(clients[i], &sent, 1, 0);
		pollfd reading = { accepted[i], POLLIN, 0 };
		::poll(&reading, 1, 1000);
		if (::recv(accepted[i], &received, 1, MSG_DONTWAIT) != 1 || received != sent)
			connected = false;
	}

	// 3) 모두 받으면 다시 EAGAIN이다
	errno = 0;
	const bool drained = SocketUtils::Accept(server, address) == SocketUtils::INVALID_SOCKET_FD && errno == EAGAIN;

	for (Int32 i = 0; i < CLIENT_COUNT; ++i)
	{
		SocketUtils::Close(accepted[i]);
		SocketUtils::Close(clients[i]);
	}
	SocketUtils::Close(server);

	// 4) 닫힌 소켓에서는 EAGAIN이 아닌 진짜 오류다
	errno = 0;
	const bool failSafe = SocketUtils::Accept(server, address) == SocketUtils::INVALID_SOCKET_FD && errno == EBADF;

	if (empty == false || addressOk == false || optionOk == false || connected == false || drained == false || failSafe == false)
	{
		std::cout << "[SocketAccept] FAIL : empty " << empty << ", addressOk " << addressOk << ", optionOk " << optionOk
			<< ", connected " << connected << ", drained " << drained << ", failSafe " << failSafe << std::endl;
		return;
	}

	std::cout << "[SocketAccept] OK" << std::endl;
}

/*
	[Network 테스트] Listener
*/
void ListenerAccept()
{
	constexpr Int32 WORKER_COUNT = 4;
	constexpr Int32 ROUND_COUNT = 2;          // 한꺼번에 접속하기를 두 번 한다. 두 번째는 알림을 다시 켜야 들어온다
	constexpr Int32 CLIENTS_PER_ROUND = 25;
	constexpr Int32 CLIENT_COUNT = ROUND_COUNT * CLIENTS_PER_ROUND;
	const Int32 fdCountBefore = CountOpenFds();

	bool started = false;
	bool failSafe = false;
	bool allAccepted = false;
	bool addressOk = true;
	bool oneByOne = false;
	bool closed = false;
	bool restarted = false;
	{
		EpollCore core;
		Listener listener;
		std::vector<Int32> accepted(CLIENT_COUNT * 2, -1);
		std::vector<UInt16> acceptedPorts(CLIENT_COUNT * 2, 0);
		Atomic<Int32> acceptCount = 0;
		Atomic<Int32> workingCount = 0;
		Atomic<bool> overlapped = false;

		auto onAccept = [&](Int32 clientSocket, const NetAddress& address)
			{
				if (++workingCount > 1)
					overlapped = true;
				std::this_thread::sleep_for(std::chrono::milliseconds(1));
				--workingCount;

				const Int32 index = acceptCount.load();
				accepted[index] = clientSocket;
				acceptedPorts[index] = address.GetPort();
				++acceptCount;
			};

		// 1) 빈 포트로 열고, 커널이 골라 준 포트를 알아낸다
		started = listener.Start(&core, 0, onAccept);
		sockaddr_in kernelAddress = {};
		socklen_t addressSize = sizeof(kernelAddress);
		::getsockname(listener.GetFd(), reinterpret_cast<sockaddr*>(&kernelAddress), &addressSize);
		const UInt16 port = NetAddress(kernelAddress).GetPort();
		NetAddress serverAddress;
		NetAddress::Parse("127.0.0.1", port, serverAddress);
		const sockaddr_in target = serverAddress.ToSockAddr();

		// 2) 두 번 열거나, 이미 쓰는 포트로 열면 실패한다. 실패해도 소켓이 남지 않는다
		const Int32 fdCountOpen = CountOpenFds();
		Listener other;
		failSafe = listener.Start(&core, 0, onAccept) == false && other.Start(&core, port, onAccept) == false
			&& other.GetFd() == SocketUtils::INVALID_SOCKET_FD && CountOpenFds() == fdCountOpen;

		// 3) 워커 4개가 기다리는 동안 한꺼번에 접속한다
		for (Int32 i = 0; i < WORKER_COUNT; ++i)
		{
			GThreadManager->Launch([&]()
				{
					while (core.IsStopped() == false)
						core.Dispatch(5000);
				});
		}

		std::vector<Int32> clients;
		for (Int32 round = 1; round <= ROUND_COUNT; ++round)
		{
			for (Int32 i = 0; i < CLIENTS_PER_ROUND; ++i)
			{
				const Int32 client = SocketUtils::CreateSocket();
				::connect(client, reinterpret_cast<const sockaddr*>(&target), sizeof(target));
				clients.push_back(client);
			}
			for (Int32 i = 0; i < 300 && acceptCount < round * CLIENTS_PER_ROUND; ++i)
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}

		core.Stop();
		GThreadManager->Join();
		allAccepted = acceptCount == CLIENT_COUNT;
		oneByOne = overlapped == false;

		// 모든 클라이언트의 포트가 받은 목록에 정확히 한 번씩 있다
		for (Int32 client : clients)
		{
			addressSize = sizeof(kernelAddress);
			::getsockname(client, reinterpret_cast<sockaddr*>(&kernelAddress), &addressSize);
			if (std::count(acceptedPorts.begin(), acceptedPorts.end(), NetAddress(kernelAddress).GetPort()) != 1)
				addressOk = false;
		}

		for (Int32& client : clients)
			SocketUtils::Close(client);
		for (Int32& socket : accepted)
			SocketUtils::Close(socket);

		// 4) 닫으면 더 이상 접속할 수 없다. 두 번 닫아도 괜찮다
		listener.Close();
		listener.Close();
		Int32 late = SocketUtils::CreateSocket();
		::connect(late, reinterpret_cast<const sockaddr*>(&target), sizeof(target));
		pollfd waiting = { late, POLLOUT, 0 };
		::poll(&waiting, 1, 1000);
		int error = 0;
		socklen_t errorSize = sizeof(error);
		::getsockopt(late, SOL_SOCKET, SO_ERROR, &error, &errorSize);
		closed = listener.GetFd() == SocketUtils::INVALID_SOCKET_FD && (waiting.revents & POLLERR) != 0 && error == ECONNREFUSED;
		SocketUtils::Close(late);

		// 5) 닫은 뒤 같은 포트로 다시 열 수 있다. 닫는 것은 소멸자에 맡긴다
		restarted = listener.Start(&core, port, onAccept);
	}
	const bool noLeak = CountOpenFds() == fdCountBefore;

	if (started == false || failSafe == false || allAccepted == false || addressOk == false || oneByOne == false
		|| closed == false || restarted == false || noLeak == false)
	{
		std::cout << "[ListenerAccept] FAIL : started " << started << ", failSafe " << failSafe << ", allAccepted " << allAccepted
			<< ", addressOk " << addressOk << ", oneByOne " << oneByOne << ", closed " << closed
			<< ", restarted " << restarted << ", noLeak " << noLeak << std::endl;
		return;
	}

	std::cout << "[ListenerAccept] OK" << std::endl;
}

// Dispatch가 불린 횟수를 세는 Listener
class CountingListener : public Listener
{
public:
	virtual void Dispatch(UInt32 events) override
	{
		++dispatchCount_;
		Listener::Dispatch(events);
	}

	Int32 dispatchCount_ = 0;
};

void ListenerFdLimit()
{
	constexpr Int32 CLIENT_COUNT = 10;
	constexpr Int32 FREE_COUNT = 3;       // 남겨 둘 fd 수. 이만큼만 받을 수 있다
	const Int32 fdCountBefore = CountOpenFds();

	EpollCore core;
	CountingListener listener;
	std::vector<Int32> accepted;
	listener.Start(&core, 0, [&](Int32 clientSocket, const NetAddress&) { accepted.push_back(clientSocket); });

	sockaddr_in kernelAddress = {};
	socklen_t addressSize = sizeof(kernelAddress);
	::getsockname(listener.GetFd(), reinterpret_cast<sockaddr*>(&kernelAddress), &addressSize);
	NetAddress serverAddress;
	NetAddress::Parse("127.0.0.1", NetAddress(kernelAddress).GetPort(), serverAddress);
	const sockaddr_in target = serverAddress.ToSockAddr();

	// 10명이 접속해서 줄을 선다
	std::vector<Int32> clients;
	for (Int32 i = 0; i < CLIENT_COUNT; ++i)
	{
		const Int32 client = SocketUtils::CreateSocket();
		::connect(client, reinterpret_cast<const sockaddr*>(&target), sizeof(target));
		pollfd waiting = { client, POLLOUT, 0 };
		::poll(&waiting, 1, 1000);
		clients.push_back(client);
	}

	// fd 한도를 낮추고 자리를 모두 채운 뒤, 3개만 비운다
	rlimit oldLimit = {};
	::getrlimit(RLIMIT_NOFILE, &oldLimit);
	rlimit lowLimit = oldLimit;
	lowLimit.rlim_cur = 128;
	::setrlimit(RLIMIT_NOFILE, &lowLimit);
	std::vector<Int32> fillers;
	for (Int32 fd = ::dup(listener.GetFd()); fd != -1; fd = ::dup(listener.GetFd()))
		fillers.push_back(fd);
	for (Int32 i = 0; i < FREE_COUNT; ++i)
	{
		SocketUtils::Close(fillers.back());
		fillers.pop_back();
	}

	// 1) 3명은 받고 7명은 끊는다. 그 뒤에는 깨울 일이 없어 조용하다
	for (Int32 i = 0; i < 5; ++i)
		core.Dispatch(20);
	const bool quiet = listener.dispatchCount_ <= 2;
	const bool acceptedOk = static_cast<Int32>(accepted.size()) == FREE_COUNT;

	// 끊긴 클라이언트의 recv는 0을 돌려준다. 기다리게 두지 않고 바로 알려 준 것이다
	Int32 rejectedCount = 0;
	for (Int32 client : clients)
	{
		char data = 0;
		if (::recv(client, &data, 1, MSG_DONTWAIT) == 0)
			++rejectedCount;
	}
	const bool rejectedOk = rejectedCount == CLIENT_COUNT - FREE_COUNT;

	// 2) 자리가 나면 새 접속을 다시 받는다
	for (Int32& fd : fillers)
		SocketUtils::Close(fd);
	::setrlimit(RLIMIT_NOFILE, &oldLimit);
	Int32 late = SocketUtils::CreateSocket();
	::connect(late, reinterpret_cast<const sockaddr*>(&target), sizeof(target));
	core.Dispatch(1000);
	const bool recovered = static_cast<Int32>(accepted.size()) == FREE_COUNT + 1;

	SocketUtils::Close(late);
	for (Int32& client : clients)
		SocketUtils::Close(client);
	for (Int32& socket : accepted)
		SocketUtils::Close(socket);
	listener.Close();
	const bool noLeak = CountOpenFds() == fdCountBefore + 2;    // 남은 것은 EpollCore의 fd 2개뿐이다

	if (quiet == false || acceptedOk == false || rejectedOk == false || recovered == false || noLeak == false)
	{
		std::cout << "[ListenerFdLimit] FAIL : quiet " << quiet << " (" << listener.dispatchCount_ << "), acceptedOk " << acceptedOk
			<< ", rejectedOk " << rejectedOk << ", recovered " << recovered << ", noLeak " << noLeak << std::endl;
		return;
	}

	std::cout << "[ListenerFdLimit] OK" << std::endl;
}

/*
	[Network 테스트] Session
*/
// 받은 데이터를 모두 모으는 Session. 'Q'를 받으면 스스로 접속을 끊는다
class RecvTestSession : public Session
{
public:
	virtual void OnRecv(const BYTE* pData, Int32 size) override
	{
		if (++workingCount_ > 1)
			overlapped_ = true;

		received_.insert(received_.end(), pData, pData + size);
		const bool quit = pData[size - 1] == 'Q';
		--workingCount_;
		receivedSize_ += size;

		if (quit)
			Disconnect();
	}
	virtual void OnDisconnected() override { ++disconnectCount_; }

	std::vector<BYTE> received_;
	Atomic<Int32> receivedSize_ = 0;
	Atomic<Int32> workingCount_ = 0;
	Atomic<Int32> disconnectCount_ = 0;
	Atomic<bool> overlapped_ = false;
};

// 조건이 맞을 때까지 최대 3초 기다린다
static bool WaitUntil(const std::function<bool()>& condition)
{
	for (Int32 i = 0; i < 300 && condition() == false; ++i)
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	return condition();
}

void SessionRecv()
{
	constexpr Int32 WORKER_COUNT = 4;
	constexpr Int32 USER_COUNT = 9;
	constexpr Int32 DATA_SIZE = 20000;    // 한 번에 읽는 크기(4096)보다 커서 여러 번 나눠 읽어야 한다
	const Int32 fdCountBefore = CountOpenFds();

	bool dataOk = true;
	bool oneByOne = true;
	bool disconnectOk = false;
	bool emptyOk = false;
	bool startOk = false;
	{
		EpollCore core;
		Listener listener;
		RecvTestSession sessions[USER_COUNT];
		Atomic<Int32> sessionCount = 0;
		listener.Start(&core, 0, [&](Int32 clientSocket, const NetAddress& address)
			{
				sessions[sessionCount.load()].Start(&core, clientSocket, address);
				++sessionCount;
			});

		sockaddr_in kernelAddress = {};
		socklen_t addressSize = sizeof(kernelAddress);
		::getsockname(listener.GetFd(), reinterpret_cast<sockaddr*>(&kernelAddress), &addressSize);
		NetAddress serverAddress;
		NetAddress::Parse("127.0.0.1", NetAddress(kernelAddress).GetPort(), serverAddress);
		const sockaddr_in target = serverAddress.ToSockAddr();

		for (Int32 i = 0; i < WORKER_COUNT; ++i)
		{
			GThreadManager->Launch([&]()
				{
					while (core.IsStopped() == false)
						core.Dispatch(5000);
				});
		}

		// 한 명씩 접속해서, 클라이언트와 Session의 번호를 맞춘다
		Int32 clients[USER_COUNT];
		for (Int32 i = 0; i < USER_COUNT; ++i)
		{
			clients[i] = SocketUtils::CreateSocket();
			::connect(clients[i], reinterpret_cast<const sockaddr*>(&target), sizeof(target));
			WaitUntil([&]() { return sessionCount == i + 1; });
		}

		// 1) 모두가 번갈아 조금씩 보낸다. 유저마다 내용이 다르다
		constexpr Int32 PIECE_SIZE = 500;
		for (Int32 offset = 0; offset < DATA_SIZE; offset += PIECE_SIZE)
		{
			for (Int32 i = 0; i < USER_COUNT; ++i)
			{
				BYTE piece[PIECE_SIZE];
				for (Int32 k = 0; k < PIECE_SIZE; ++k)
					piece[k] = static_cast<BYTE>('a' + (offset + k + i) % 26);
				::send(clients[i], piece, PIECE_SIZE, MSG_NOSIGNAL);
			}
		}
		for (RecvTestSession& session : sessions)
			WaitUntil([&]() { return session.receivedSize_ == DATA_SIZE; });

		// 2) 세 가지 방법으로 끊는다: 정상 종료, 강제 종료(RST), 서버가 OnRecv 안에서 끊기
		for (Int32 i = 0; i < USER_COUNT; ++i)
		{
			if (i % 3 == 1)
				SocketUtils::SetLinger(clients[i], true, 0);
			if (i % 3 == 2)
				::send(clients[i], "Q", 1, MSG_NOSIGNAL);
			else
				SocketUtils::Close(clients[i]);
		}
		disconnectOk = WaitUntil([&]()
			{
				Int32 count = 0;
				for (RecvTestSession& session : sessions)
					count += session.disconnectCount_;
				return count == USER_COUNT;
			});

		core.Stop();
		GThreadManager->Join();

		for (Int32 i = 0; i < USER_COUNT; ++i)
		{
			// 보낸 순서와 내용이 그대로다. 다른 유저의 것과 섞이지 않았다
			RecvTestSession& session = sessions[i];
			const USize expectedSize = DATA_SIZE + (i % 3 == 2 ? 1 : 0);
			if (session.received_.size() != expectedSize)
				dataOk = false;
			for (Int32 k = 0; k < DATA_SIZE && dataOk; ++k)
			{
				if (session.received_[k] != static_cast<BYTE>('a' + (k + i) % 26))
					dataOk = false;
			}

			if (session.overlapped_)
				oneByOne = false;

			// 다시 끊어도 한 번만 알려 준다
			session.Disconnect();
			if (session.disconnectCount_ != 1 || session.GetFd() != SocketUtils::INVALID_SOCKET_FD)
				disconnectOk = false;
			SocketUtils::Close(clients[i]);
		}
	}

	// 3) 읽을 데이터가 없을 때 불려도 끊지 않는다. 그 뒤에 온 데이터도 받는다
	{
		EpollCore core;
		RecvTestSession session;
		int pair[2];
		::socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, pair);
		startOk = session.Start(&core, pair[0], NetAddress()) && session.Start(&core, pair[1], NetAddress()) == false
			&& session.GetFd() == pair[0];
		session.Dispatch(EPOLLIN);
		::send(pair[1], "x", 1, MSG_NOSIGNAL);
		core.Dispatch(1000);
		emptyOk = session.disconnectCount_ == 0 && session.receivedSize_ == 1;
		::close(pair[1]);
	}
	const bool noLeak = CountOpenFds() == fdCountBefore;

	if (dataOk == false || oneByOne == false || disconnectOk == false || emptyOk == false || startOk == false || noLeak == false)
	{
		std::cout << "[SessionRecv] FAIL : dataOk " << dataOk << ", oneByOne " << oneByOne << ", disconnectOk " << disconnectOk
			<< ", emptyOk " << emptyOk << ", startOk " << startOk << ", noLeak " << noLeak << std::endl;
		return;
	}

	std::cout << "[SessionRecv] OK" << std::endl;
}
