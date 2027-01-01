#include "pch.h"
#include <string>
#include "ThreadManager.h"
#include "Test.h"
#include "Benchmark.h"


int main(int argc, char* argv[])
{
	CoreGlobal coreGlobal;
	std::cout << "GameServer Start" << std::endl;

	// ThreadRace();
	// WriteLockCounter();

	LockReentrancy();
	LockContention();
	NoCycleLock();

	XnewXdelete();
	StompAllocFree();
	StompNoLeak();
	StompGuardPage();
	MemoryHeaderAttachDetach();
	LockFreeStackAba();
	MemoryPoolReuse();
	MallocMemoryPoolNoReserve();
	MemoryPoolConcurrent();
	MemoryAllocReuse();
	MemoryBoundarySizes();
	MemoryConcurrent();
	PoolAllocatorAllocFree();
	XnewPoolReuse();
	MakeSharedRefCount();
	MakeSharedPoolReuse();
	MakeSharedWeakHoldsBlock();
	StlAllocatorAllocFree();
	StlAllocatorContainers();
	ContainerAliases();
	ContainerString();
	ObjectPoolPopPush();
	ObjectPoolConcurrent();
	ObjectPoolMakeShared();

	SocketCreateClose();
	SocketOptions();
	SocketBindListen();
	NetAddressConvert();
	SocketAccept();
	EpollRegister();
	EpollDispatch();
	EpollStop();
	EpollOneShot();
	ListenerAccept();
	ListenerFdLimit();
	SessionRecv();

	// 벤치마크는 10초쯤 걸리므로 "./GameServer bench"로 실행했을 때만 잰다 (Release에서만 측정)
	if (argc > 1 && std::string(argv[1]) == "bench")
	{
		BenchMallocSingle();
		BenchPoolSingle(MemoryPoolType::Malloc, "MallocPool");
		BenchPoolSingle(MemoryPoolType::Mutex, "MutexPool");
		BenchPoolSingle(MemoryPoolType::LockFree, "LockFreePool");
		BenchMallocMulti();
		BenchPoolMulti(MemoryPoolType::Malloc, "MallocPool");
		BenchPoolMulti(MemoryPoolType::Mutex, "MutexPool");
		BenchPoolMulti(MemoryPoolType::LockFree, "LockFreePool");
	}

	// 크래시 테스트: 하나씩 주석을 풀고 실행 → 크래시 확인 후 다시 주석 처리
	// CrashInvalidUnlockOrder();
	// CrashUnknownLock();
	// CrashThreadIdZero();
	// CrashDeadLockCycle();
	// CrashStompUseAfterFree();
	// CrashStompOverflow();
	// CrashMemoryPoolDoublePush();
	// CrashMemoryDoubleRelease();

	std::cout << "GameServer End" << std::endl;
}
