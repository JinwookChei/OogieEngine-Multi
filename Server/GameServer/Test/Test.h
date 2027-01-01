#pragma once
void ThreadRace();

void WriteLockCounter();

/*
	[Lock / DeadLockProfiler 테스트]
	정상 테스트: 크래시 없이 "OK"가 출력되어야 한다.
*/
void LockReentrancy();      // 같은 락 Write → Write → Read 재진입
void LockContention();      // Writer 1 + Reader 3 경합, 읽은 값의 일관성 검증
void NoCycleLock();         // ◇ 모양(X → Y, X → Z, Z → Y) + 분리된 덩어리(C → D) → 사이클 아님

/*
	[Memory 테스트]
*/
void XnewXdelete();         // 생성자 인자 전달, 소멸자 호출, nullptr 해제
void StompAllocFree();      // StompAllocator 직접 호출: 정렬, 페이지 끝 배치, 읽기/쓰기, nullptr 해제 (크기 8 / 4096 / 5000)
void StompNoLeak();               // 5000바이트 할당/해제 1000번 후 가상 메모리가 늘지 않는지 (munmap 크기 검증)
void StompGuardPage();            // 100개를 살려 둔 채 1바이트 넘친 쓰기가 모두 막히는지, 마지막 바이트 쓰기는 되는지 (자식 프로세스에서 검사)
void MemoryHeaderAttachDetach();  // 헤더 붙이기/떼기: 데이터 주소 = 블록 + sizeof(헤더), 16바이트 정렬, 데이터가 헤더를 덮지 않음
void LockFreeStackAba();          // 노드 8개를 스레드 4개가 2개씩 100,000번 꺼냈다 넣기 → 같은 노드를 동시에 받지 않고, 끝난 뒤 8개가 한 번씩만 나옴 (ABA)
void MemoryPoolReuse();           // Mutex 풀: Pop → Push → Pop이 같은 블록을 돌려주는지 (LIFO 재사용), use/reserve 카운트, 16바이트 정렬
void MallocMemoryPoolNoReserve(); // Malloc 풀: Pop/Push 후 use/reserve 카운트가 모두 0 (보관하지 않음), 16바이트 정렬
void MemoryPoolConcurrent();      // 풀 종류마다 스레드 4개 × 10,000번 Pop/Push → use 0, reserve는 Malloc 0 / Mutex, LockFree 1~4, 블록을 두 스레드가 동시에 받지 않음
void MemoryAllocReuse();          // GMemory 할당 → 해제 → 재할당이 같은 주소를 돌려주는지, 16바이트 정렬, 헤더의 블록 크기
void MemoryBoundarySizes();       // 경계 크기별 16바이트 정렬, 전체 읽기/쓰기, 데이터가 헤더를 덮지 않음
void MemoryConcurrent();          // 스레드 4개가 크기 5종을 함께 들고 할당/해제 반복 → 데이터가 섞이지 않음
void PoolAllocatorAllocFree();    // PoolAllocator 직접 호출: 16바이트 정렬, 읽기/쓰기, 재할당 시 같은 주소, nullptr 해제
void XnewPoolReuse();             // Release 전용: xnew → xdelete → xnew가 같은 주소인지 (Debug는 SKIP)
void MakeSharedRefCount();        // 생성자 인자 전달, use_count 변화, 마지막 참조가 사라질 때만 소멸자 1회
void MakeSharedPoolReuse();       // Release 전용: MakeShared 객체를 reset → 다음 MakeShared가 같은 주소인지 (Debug는 SKIP)
void MakeSharedWeakHoldsBlock();  // Release 전용: weak_ptr가 남으면 소멸자는 불려도 블록은 반납되지 않고, weak_ptr 해제 후 반납되는지 (Debug는 SKIP)
void StlAllocatorAllocFree();     // StlAllocator 직접 호출: 16바이트 정렬, 10개 읽기/쓰기, 해제
void StlAllocatorContainers();    // vector 1~1000 push_back 합계, map 1000개 삽입 후 짝수 키 erase → 크기/값 검증
void ContainerAliases();          // Container.h 별칭: Vector/List/Deque/Map/Set/HashMap/HashSet/Queue/Stack/PriorityQueue 기본 동작
void ContainerString();           // String/WString: 짧은 문자열, 긴 문자열, 이어 붙이기
void ObjectPoolPopPush();         // 생성자 인자 전달, 16바이트 정렬, 소멸자 1회, Push(nullptr) / Release만: 같은 주소 재사용
void ObjectPoolConcurrent();      // 스레드 4개 × 10,000번 Pop → 값 확인 → Push, 섞임 0
void ObjectPoolMakeShared();      // use_count 1 → 2 → 1, weak_ptr을 남기고 reset → 소멸자 1회 / Release만: weak가 살아 있어도 같은 주소 재사용

/*
	[Network 테스트]
*/
void SocketCreateClose();         // 논블로킹 TCP 소켓 만들기, 닫은 뒤 INVALID_SOCKET_FD, fd가 모자라면 크래시 없이 INVALID_SOCKET_FD
void SocketOptions();             // SO_REUSEADDR, TCP_NODELAY, SO_LINGER를 켜고 끈 값이 커널에 들어갔는지, 닫힌 소켓에는 실패를 돌려주는지
void SocketBindListen();          // 지정한 포트로 열리는지, 이미 쓰는 포트는 실패하는지, 실제로 접속되는지
void NetAddressConvert();         // 글자, NetAddress, sockaddr_in을 오가도 값이 같은지, 잘못된 IP 글자를 거르는지
void SocketAccept();              // 접속한 유저마다 새 소켓과 맞는 주소를 주는지, 아무도 없으면 EAGAIN으로 돌아오는지
void EpollRegister();             // 등록과 해제가 커널의 목록에 그대로 반영되는지, 두 번 등록과 닫힌 소켓은 실패하는지
void EpollDispatch();             // 소식이 온 객체만 소식의 종류와 함께 불리는지, 시간 초과와 시그널은 오류로 보지 않는지
void EpollStop();                 // 잠든 워커 4개가 Stop 한 번으로 모두 끝나는지, 그 전에는 자고 있는지
void EpollOneShot();              // 꺼진 알림이 Modify로 다시 켜지는지, 워커 4개가 한 소켓을 동시에 처리하지 않는지
void ListenerAccept();            // 한꺼번에 온 접속을 빠짐없이 한 번씩 받는지, 실패하거나 닫을 때 소켓이 남지 않는지
void ListenerFdLimit();           // fd가 모자라면 넘친 접속을 바로 끊고 조용해지는지, 자리가 나면 다시 받는지
void SessionRecv();               // 여러 유저가 보낸 데이터가 섞이거나 빠지지 않는지, 끊김을 한 번만 알려 주는지

/*
	크래시 테스트: 호출하면 반드시 크래시가 나야 정상이다. 한 번에 하나만 호출한다.
	(Debug 전용. Release에서는 Profiler가 꺼져 있어 크래시가 나지 않는다)
*/
void CrashInvalidUnlockOrder();   // A → B 순서로 잡고 A를 먼저 해제 → INVALID_UNLOCK_ORDER
void CrashUnknownLock();          // 등록된 적 없는 이름으로 해제 → UNKNOWN_LOCK
void CrashThreadIdZero();         // InitTLS를 거치지 않은 스레드(LThreadId == 0)가 락 요청 → ASSERT_CRASH
void CrashDeadLockCycle();        // 스레드 1: P → Q, 스레드 2: Q → R → P (시간 겹침 없음) → DEADLOCK_DETECTED

// Memory 크래시 테스트 (SIGSEGV가 나야 정상)
void CrashStompUseAfterFree();    // xdelete 후 멤버에 쓰기 → Debug만 크래시 (Release는 PoolAllocator)
void CrashStompOverflow();        // StompAllocator로 16바이트 받고 [16]에 쓰기 → Debug/Release 모두 크래시
void CrashMemoryPoolDoublePush(); // 같은 블록을 두 번 Push → ASSERT_CRASH(allocSize_ > 0), Debug/Release 모두 크래시
void CrashMemoryDoubleRelease();  // 같은 주소를 두 번 Release → ASSERT_CRASH(blockSize > 0), Debug/Release 모두 크래시
