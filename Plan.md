# OogieEngine_Server Plan

> 목표: 직접 만든 DirectX11 엔진(OogieEngine)에 **Linux(Ubuntu) epoll 기반 C++ 게임 서버**를 붙여 2~10명이 동시에 접속하고, 각자 캐릭터를 움직이면 서버를 통해 다른 유저 화면에 반영되는 멀티플레이를 완성한다.
> 학습 목적(멀티스레드, TCP/UDP) + 포트폴리오 목적이므로 **모든 코드는 직접 작성**한다.
> 참고 자료: 인프런 Rookiss Part4 게임 서버 강의 소스(`MMOServer_example/`)

---

## 📍 현재 진행 상황 (세션을 시작하면 여기부터 확인)

| 항목 | 상태 |
|---|---|
| 작업 브랜치 | `feature/phase1-4-network` (`main`에서 갈라짐, 2026-12-31) |
| 현재 위치 | **Phase 1-4 진행 중** (Step 1 `SocketUtils` 1-1~1-3 완료, `MSG_NOSIGNAL`은 Session의 Send에서. 커밋 완료. Step 2 `NetAddress`와 Step 3 `EpollCore`(등록·해제, `Dispatch`, `Stop`), Step 4 `Modify`, Step 5-1 `Accept`, 5-2 `Listener`, 5-3 fd 고갈 처리, Step 6-1 `Session` 받기 완료, 커밋 전. **2027-01-02부터 "✂️ 줄인 계획"의 1단계로 진행.** Debug 38 / Release 41 OK, TSan 경고 0). Phase L 완료 (2026-12-31): lock-free 스택 ① CAS `Push`, ② `Pop`, ④ 순번 태그 완료. ⑤에서 `MemoryPool`을 부모 클래스와 종류별 구현으로 나눴고, `LockFreeMemoryPool` (⑤-1 클래스와 등록, ⑤-2 헤더를 한 번만 만들기)까지 완료. ⑤-3 측정도 완료, 기본 풀은 `Malloc`으로 결정(2026-12-31). 스레드별 캐시는 나중으로 미룸(Phase 7). ③ ABA 정식 테스트까지 완료 (`LockFreeStackAba`). L-4까지 완료, PR 5로 `main`에 머지(2026-12-31). Mutex 풀 성능 측정(L-3-1, L-3-2)은 완료 |
| 완료 | Phase L Step L-1 (CMake, 1:1 이식) / Step L-2 (Stomp 가드 페이지, 크기 기록) / Phase 0 / Phase 1-1 전체 / Phase 1-2 전체 (Lock, LockGuard, 매크로, DeadLockProfiler Push/Pop/CheckCycle, 사이클 테스트) / Phase 1-3 Step 1 (BaseAllocator, xnew/xdelete) / Step 2 (StompAllocator, `DefaultAllocator` Debug 전용) / Step 3-1 (MemoryHeader) / Step 3-2 (MemoryPool) / Step 4-1 (Memory, GMemory) / Step 4-2 (PoolAllocator, Release의 `DefaultAllocator` 교체) / Step 5 (MakeShared) / Step 6-1 (StlAllocator, `USize`) / Step 6-2 (MakeShared → `std::allocate_shared`) / Step 7 (Container.h 별칭) / Step 8-1 (ObjectPool, ObjectPoolBase) / Step 8-2 (ObjectPool::MakeShared) |
| 마지막 작업 | 2026-12-29 — Server를 Ubuntu로 이식 시작: CMake 구성, MSVC/Windows 전용 코드 치환, 문서 갱신. Debug/Release 빌드와 정상 테스트 통과 확인. / 2026-11-18 (세션 끝) — Phase 1-3 마무리: README 전체 그림 갱신, Notion 업로드(Phase 1-3 Step 5~8-2 추가 + 다이어그램 2개), 커밋 `3e7181a`(Step 8-2 코드)·`60e54f9`(문서) push, `ObjectPool.cpp` `static_cast` 띄어쓰기 수정. / 2026-11-18 — 다이어그램: `Docs/Diagrams/Phase1-3_Memory.html`을 Step 8-2까지 확장(입구별 경로, Stomp 계산기, MemoryPool 조작, Vector 재할당, ObjectPool, 두 MakeShared는 "답 보기" 버튼 뒤), 새 파일 `Phase1-3_MemoryPool.html`(Memory ↔ MemoryPool 관계). 학습 정리에 링크 2줄. StlAllocator 설명 + Step 8-2 Q1·Q2, Step 6-2 Q1·Q2 해설 기록 (해설 요청). / 2026-11-18 — Step 8-2: `MakeShared`는 사용자가 쓰다가 막혀서 요청으로 Claude가 작성 (`Pop` → 3인자 `SharedPtr(pObj, Push, StlAllocator<Type>())`), `[MakeShared]` 블록 주석 추가. 테스트 `ObjectPoolMakeShared`는 요청으로 Claude가 작성. 이때 `StlAllocator` 클래스 본문의 `STATIC_ASSERT(alignof(Type))`가 불완전 타입(컨트롤 블록) 때문에 C2139를 내서 `allocate()` 안으로 옮김. Debug/Release 전체 OK. / 2026-11-17 — Step 8-1: `ObjectPoolBase`는 사용자가 작성, `ObjectPool<Type>` 템플릿·`[ObjectPool]` 블록 주석·테스트 2개(`ObjectPoolPopPush`, `ObjectPoolConcurrent`, 보조 클래스 `ObjectPoolTestBlock`)·프로젝트 등록·`ObjectPool.cpp`의 `pch.h` include는 사용자 요청으로 Claude가 작성. 확인 질문 2개 정리. / 2026-11-11 — 정수 타입 별칭 PascalCase로 변경(`int32` → `Int32`, `SharedPtr<T>` 추가, 커밋 `76e7baa`), Step 5 MakeShared 구현 + 테스트 2개 (`MakeSharedRefCount`, `MakeSharedPoolReuse`), 확인 질문 2개 정리. Notion 업로드 스킬(`notion-sync`) 추가, 학습 정리를 Notion에 Phase 1-3 Step 4-2까지 반영. Step 6-1 StlAllocator + `USize` 별칭 + 테스트 2개 (`StlAllocatorAllocFree`, `StlAllocatorContainers`), 확인 질문 2개 정리. Step 6-2 MakeShared를 `allocate_shared`로 변경 + 테스트 수정/추가 (`MakeSharedPoolReuse`, `MakeSharedWeakHoldsBlock`), 코드와 테스트는 사용자 요청으로 Claude가 작성. Step 7 `Container.h` + 테스트 2개 (`ContainerAliases`, `ContainerString`)는 사용자 요청으로 Claude가 작성, 확인 질문 2개 정리. 학습 정리에서 "🔧 강의와 다른 점" 섹션은 앞으로 쓰지 않기로 함 (기존 것은 유지) |
| Notion | Phase 1-3 페이지에 `Phase1-3_Overview.html`(할당 전체 구조) 추가 (2026-12-30). `mmap 정리` 페이지 추가 (2026-12-29). Phase 1-3 전체(Step 8-2까지) + 다이어그램 2개 반영 (2026-11-18). Phase 1-3 페이지 "🗑️ 옛 다이어그램 (삭제 예정)" 섹션(제목 + embed 2개)은 사용자가 직접 삭제 |
| 남은 숙제 | 없음 (`ObjectPool.cpp`의 `static_cast <Int32>` 띄어쓰기 2026-11-18 수정) |

**확인 질문 (미답변)**
- Phase 1-4 Step 3-3 Q1, Q2, Step 4 Q1, Q2, Step 5-2 Q1, Q2, Step 5-3 Q1, Step 6-1 Q1 → `Docs/Study/Phase1-4_Network.md`
- Phase L Step L-3 Q1~Q5 → `Docs/Study/PhaseL_Linux.md`
- Phase L Step L-2 Q1(왜 100개 중 1개만 잡혔나), Q2(주소 재사용과 Use-After-Free) → `Docs/Study/PhaseL_Linux.md`
- Phase 1-3까지는 없음. Phase 1-3 Step 6-2 Q1·Q2, Step 8-2 Q1·Q2는 2026-11-18 해설 요청으로 Claude가 `💬 해설` 기록
- 그 외 없음. Phase 1-2 Step 3~6, Phase 1-3 Step 1~2의 미답변 질문은 2026-10-28 사용자 요청으로 Claude가 해설을 채움 (학습 정리 문서의 `💬 (해설 요청)`)

**테스트 현황** (`GameServer/Test/Test.cpp`, Step 4·6에서 사용자 요청으로 Claude가 작성)
- 정상: `LockReentrancy`, `LockContention`, `NoCycleLock`, `XnewXdelete`, `StompAllocFree`, `StompNoLeak`, `StompGuardPage`, `MemoryHeaderAttachDetach`, `LockFreeStackAba`, `SocketCreateClose`, `SocketOptions`, `SocketBindListen`, `NetAddressConvert`, `EpollRegister`, `EpollDispatch`, `EpollStop`, `EpollOneShot`, `SocketAccept`, `ListenerAccept`, `ListenerFdLimit`, `SessionRecv`, `MemoryPoolReuse`, `MallocMemoryPoolNoReserve`, `MemoryPoolConcurrent`, `MemoryAllocReuse`, `MemoryBoundarySizes`, `MemoryConcurrent`, `PoolAllocatorAllocFree`, `MakeSharedRefCount`, `StlAllocatorAllocFree`, `StlAllocatorContainers`, `ContainerAliases`, `ContainerString`, `ObjectPoolPopPush`, `ObjectPoolConcurrent`, `ObjectPoolMakeShared` → Debug/Release 모두 통과 (ObjectPool의 재사용/useCount 검사는 Release만). `XnewPoolReuse`, `MakeSharedPoolReuse`, `MakeSharedWeakHoldsBlock` → Release 통과, Debug는 SKIP
- `CrashStompUseAfterFree`(Debug만 AV), `CrashStompOverflow`(Debug/Release 모두 AV) → 사용자 확인 완료 (2026-10-27)
- `CrashMemoryPoolDoublePush`(ASSERT_CRASH, Debug/Release) → 사용자 확인 완료 (2026-10-28)
- `CrashMemoryDoubleRelease`(ASSERT_CRASH) → 사용자 확인 완료 (2026-10-31)
- `CrashDeadLockCycle` → Debug에서 `DEADLOCK: Cycle_R -> Cycle_P` 출력 후 크래시, Release는 FAIL 출력 (Claude가 확인)
- 크래시 (F5로 하나씩): `CrashInvalidUnlockOrder`(INVALID_UNLOCK_ORDER), `CrashUnknownLock`(UNKNOWN_LOCK), `CrashThreadIdZero`(ASSERT_CRASH LThreadId) → 사용자 확인 완료 (2026-10-24). Release에서는 Profiler 2개가 FAIL 출력이 정상
- 사소함: `#endif // DEBUG` → `// _DEBUG`, `CoreTLS.h` 주석 스페이스 들여쓰기, `Lock.cpp`의 대화 주석 블록(`MEMO:` 표시 없음)

**다음에 할 일**
0. 작업 시작 전 `git pull`. 새 PC면 `Setup.md` 확인
1. **Phase 1-4 Step 1** `SocketUtils`(Linux 소켓): 1-1 만들기와 닫기(완료 2026-12-31) → 1-2 옵션(완료 2026-12-31) → 1-3 주소 연결과 대기(완료 2026-12-31). Step 2 `NetAddress`(완료 2026-12-31). Step 3-1 `EpollCore` 등록·해제(완료 2027-01-01). Step 3-2 `Dispatch`(완료 2027-01-01). Step 3-3 종료 신호(완료 2027-01-01). 워커 동시 처리 방식은 epoll 공유 + `EPOLLONESHOT`으로 결정(2027-01-01). Step 4 `Modify`(완료 2027-01-02). **다음은 Step 5 `Listener`: 5-1 `SocketUtils::Accept`(완료 2027-01-02) → 5-2 `Listener` 클래스(완료 2027-01-02) → 5-3 fd 고갈(`EMFILE`) 처리(완료 2027-01-02). 다음은 Step 6 `Session`: 6-1 받기(완료 2027-01-02) → 6-2 보내기 → 6-3 끊기와 수명**

**테스트 코드 규칙**: 테스트는 `GameServer/Test/Test.h`/`Test.cpp`에 함수로 작성하고 `main`에서 호출만 한다. Claude는 테스트 코드를 주지 않고 지시만, 힌트 요청 시에만 코드 조각. **사용자가 "테스트를 작성해 달라"고 요청하면** Claude가 작성하고 Debug/Release 빌드·실행으로 확인한다 (Step 2, 3-1, 3-2는 요청으로 Claude가 작성). 지시할 때는 **테스트 함수 이름과 보조 클래스 이름을 먼저 정해서** 준다. 정상 테스트는 `main`에서 항상 켜 두고, 크래시 테스트(`Crash` 접두사)만 주석으로 둔다. 테스트는 값을 출력만 하지 않고 코드가 비교해서 `OK`/`FAIL`을 낸다.

**참고**: `CoreGlobal`은 전역 객체가 아니라 `main` 첫 줄의 지역 객체로 생성한다 (정적 lib .obj 누락 방지, 초기화 시점 제어). 클라이언트에서는 `NetworkManager` 멤버로 둔다.

> 이 섹션은 Step이 끝날 때마다 갱신한다.

---

## 0. 핵심 설계 결정 (권장안)

| 항목 | 결정 | 이유 |
|---|---|---|
| 네트워크 | Linux **epoll** + TCP (UDP와 io_uring 비교는 Phase 8에서 실험) | 서버를 Ubuntu로 옮김 (2026-12-29). epoll은 Linux 서버의 표준적인 선택이고 자료가 많다 |
| 서버 구조 | `ServerCore`(static lib) + `GameServer`(exe) + `DummyClient`(exe) | 강의 구조 유지. ServerCore는 **Linux 전용** |
| 빌드 | CMake + g++ (C++17), Debug/Release | Visual Studio 솔루션 대체 |
| 클라이언트 네트워크 | Windows Client에 Winsock 기반 네트워크 모듈을 따로 만든다. 서버와는 `.proto`와 패킷 헤더 규약만 공유 | Client는 Windows에 그대로 두고 Ubuntu 서버에 접속한다 |
| 동시성 모델 | 워커 스레드 N개 + **Room = JobQueue** (Room 내부는 싱글스레드처럼 작성) | 락 최소화, 강의 핵심 |
| 직렬화 | Protobuf 3.17.2 + PacketGenerator(자동 핸들러 생성) | 강의 동일 |
| 이동 동기화 권한 | **1단계: 클라이언트 이동 + 서버 검증(속도/거리 체크) + 브로드캐스트** → 2단계(선택): 서버 시뮬레이션 | MMORPG에서 가장 흔한 방식. 바로 동작하는 결과를 빨리 보고, 이후 권한을 점진적으로 강화 |
| 원격 캐릭터 표현 | 수신한 위치로 **보간(Interpolation)** | 끊김 없는 움직임 |
| 좌표계 | OogieEngine 기준 **Z-up**, yaw = `RotationZ`(degree) | 서버/클라 좌표 일치 |
| 서버 틱 | Room `Update()` 100ms(10Hz) 고정 틱 (`DoTimer` 재귀 예약) | 이후 AOI/몬스터 확장 기반 |
| 인코딩 | 서버 신규 파일: UTF-8(BOM) / 클라 기존 파일: CP949 유지 | 주석 깨짐 방지 |

> ⚠️ **강의 소스 저작권**: `MMOServer_example/`은 유료 강의 코드이므로 공개 저장소에 올리지 않는다. `.gitignore`에 추가한다.

---

## 1. 최종 폴더 구조 (목표)

```
OogieEngine-Multi/
├ Client/                     # 기존 OogieEngine
│  ├ Engine/                  # + ObjectId, DestroyActor, 입력/이동 분리
│  └ Content/                 # + NetworkManager, ServerSession, LocalPlayer/RemotePlayer
├ Server/
│  ├ CMakeLists.txt
│  ├ ServerCore/              # epoll, Session, Lock, Memory, JobQueue ...
│  ├ GameServer/              # GameSession, Room, Player, ClientPacketHandler
│  ├ DummyClient/             # 봇 부하 테스트
│  ├ Common/Protobuf/         # *.proto, GenPackets.sh
│  ├ Tools/PacketGenerator/   # Python + Jinja2
│  └ Libraries/               # Include(protobuf), Libs(ServerCore, Protobuf)
├ MMOServer_example/          # 참고용 (git 제외)
└ Plan.md
```

---

### ✂️ 줄인 계획 (2027-01-02 사용자 결정, 이 순서를 따른다)

시간이 많지 않아서 **언제 멈춰도 보여 줄 것이 남는 순서**로 진행한다. 아래 로드맵의 Phase는 지우지 않고, 빠진 항목은 "나중에"로 둔다.

| 단계 | 만드는 것 | 작업하는 날 (어림) | 멈췄을 때 보여 줄 것 |
|---|---|---|---|
| **1** (진행 중) | 1-4 나머지: `Session`, `Service`, Echo 서버 + 간단한 부하 테스트 | 4~7일 | epoll 서버와 성능 수치 |
| **2** | 1-5 패킷 조립, 1-6 기본 `JobQueue`, 방 하나에서 입장과 이동 (봇으로 확인) | 7~10일 | 봇 여러 명이 움직이는 게임 서버 |
| **3** | 클라이언트 연결, 이동만 (Phase 4, 5의 최소한) | 6~10일 | 내 엔진에서 여러 명이 움직이는 영상 |

- **간단하게**: 패킷 코드는 생성기 없이 직접 작성, 이동 검증은 기본 검사만, 원격 캐릭터는 간단한 보간만, 부하 테스트는 핵심 조건만
- **나중에**: AOI(시간이 남으면 가장 먼저), UDP, `io_uring`, 멀티 Room, 서버 이동 시뮬레이션, PacketGenerator
- **진행 방식**: 기능 코드는 사용자가 직접 쓴다 (2027-01-02 사용자 요청). Claude는 짧은 명세와 리뷰, 테스트를 맡는다. 확인 질문은 면접에서 나올 만한 것 1개. `Session`과 `JobQueue`는 면접에서 설명할 수 있게 시간을 더 쓴다
- 마감 날짜는 아직 정해지지 않았다

## 2. 전체 로드맵 한눈에 보기

```
Phase 0  환경 준비
Phase L  Server를 Ubuntu로 이식 (Phase 1-3과 1-4 사이에 진행)
Phase 1  ServerCore 직접 구현 (강의 복습)         ──┐
Phase 2  패킷 파이프라인 (Protobuf + Generator)     │ 서버 단독
Phase 3  GameServer 컨텐츠 (입장/스폰/이동)       ──┘
Phase 4  Client 엔진 리팩터링 (네트워크 없이)      ── 클라 단독 (Phase 1~3과 병행 가능)
Phase 5  Client ↔ Server 연결                      ── ★ 1차 마일스톤: 2명 이상 이동 동기화
Phase 6  이동 동기화 품질 개선 (보간/검증/핑)
Phase 7  부하 테스트 & 프로파일링
Phase 8  확장 (멀티 Room, AOI, UDP, 종료 처리)
Phase 9  포트폴리오 정리
```

---

## Phase 0. 환경 준비

- [x] `.gitignore` 작성: `MMOServer_example/`, `Server/Binary/`, `Server/Libraries/Libs/`, `*.pb.h`, `*.pb.cc`, `x64/`, `.vs/`
- [ ] **PC별 수동 준비물** (git에 포함되지 않음 → 새 PC에서 clone 후 직접 복사)
  - `MMOServer_example/` (유료 강의 코드)
  - Protobuf lib → `Server/Libraries/Libs/Protobuf/{Debug,Release}/` (Debug lib이 100MB 이상이라 GitHub 파일 한도 초과)
  - FBX SDK 2020.3.11 (OogieEngine 빌드용, README 참고)
  - VS 개인 설정: Server.sln **여러 시작 프로젝트**(GameServer + DummyClient), Client 시작 프로젝트(Content)
  - 👉 전체 절차: **`Setup.md`**
- [x] 작업 브랜치 생성 (`feature/server-setup`)
- [x] `Server/Server.sln` 생성, 플랫폼은 **x64 단일**로 통일 (Win32 구성 제거)
- [x] 프로젝트 3개 생성: `ServerCore`(Static Library), `GameServer`(Console), `DummyClient`(Console)
- [x] 공통 설정: C++17, `/MP`, `/utf-8`, 출력 경로 `$(SolutionDir)Binary\$(Configuration)\`, `Server/.editorconfig`(UTF-8 BOM)
- [x] Protobuf 3.17.2 x64 Debug/Release lib 준비 (CRT `/MDd`·`/MD` 확인 완료)
- [ ] Python + Jinja2 설치 (PacketGenerator용)

**완료 기준**: 빈 GameServer가 ServerCore.lib을 링크해 x64 Debug/Release로 빌드된다.

---

## Phase L. Server를 Ubuntu로 이식 (2026-12-29 시작)

> Client는 Windows에 그대로 둔다. Server만 옮기고, 나중에 Windows Client가 Ubuntu 서버에 접속한다.
> Phase 0 ~ 1-3의 체크 항목은 Windows에서 작업한 기록이라 고치지 않는다. 바뀐 내용은 여기에 적는다.

| Windows | Linux | 상태 |
|---|---|---|
| `Server.sln`, `.vcxproj` | `Server/CMakeLists.txt` | ✅ |
| `#pragma comment(lib)`, `__analysis_assume`, `SetConsoleOutputCP` | 제거 | ✅ |
| `_aligned_malloc` / `_aligned_free` | `std::aligned_alloc` / `std::free` | ✅ |
| `VirtualAlloc` / `VirtualFree` | `mmap` / `munmap` | ✅ L-2에서 가드 페이지, 크기 기록 추가 |
| `SLIST` (lock-free) | `Mutex` + 단일 연결 리스트 | ⚠️ 임시, L-3에서 교체 |
| IOCP, `AcceptEx`, `WSASend` | epoll, `accept4`, `sendmsg` | Phase 1-4에서 새로 작성 |

- [x] Step L-1 CMake 구성, 1:1 이식 — Debug/Release 정상 테스트 통과, 크래시 테스트 8개를 하나씩 실행해 기대한 결과 확인
- [x] Step L-2 `StompAllocator`: 가드 페이지(`mprotect`)와 매핑 크기 기록
  - 이식 직후 측정: 1바이트 오버플로를 100개 중 1개만 검출, 5000바이트 할당/해제 1000회에 1000페이지 누수. **그런데도 기존 테스트는 전부 OK**
  - [x] `Alloc`: 크기 기록 + 가드 페이지 (2026-12-29 사용자 작성). 1바이트 오버플로 검출 **1/100 → 100/100** (16, 4096, 5008바이트 모두)
  - [x] `Release`: 기록한 크기를 읽어 전체 반납 (2026-12-29 사용자 작성). 5000바이트 할당/해제 1000회 누수 **1000페이지 → 0페이지**. Debug OK 20 / Release OK 23, FAIL 0
  - 트러블슈팅: `Alloc`만 고친 중간 상태에서 Debug `ObjectPoolConcurrent`가 `mprotect` 실패(errno 12, ENOMEM)로 크래시. RAM 부족이 아니라 `/proc/<pid>/maps`가 65,531줄로 `vm.max_map_count`(65,530)에 걸린 것. 할당마다 앞뒤 페이지가 누수되어 매핑 개수가 쌓였다
  - 트러블슈팅: `Release`에서 이미 전체 크기인 값에 2페이지를 더 더해 `munmap` → 옆의 `vvar` 영역까지 해제하려다 실패, `ASSERT_CRASH(res == 0)`이 검출
  - [x] 테스트 추가 (요청으로 Claude가 작성): `StompGuardPage`(연속 할당 100개 모두 검출), `StompNoLeak`(여러 페이지 할당 반복 후 누수 0). 일부러 망가뜨린 코드에서 각각 FAIL이 나는 것도 확인
  - [x] `Allocator.h`의 Windows 기준 설명 주석을 Linux 기준으로 수정
- [x] Step L-3 `MemoryPool`: lock-free 스택 (CAS, ABA 문제, 순번 태그)
  - ⚠️ 교체하기 **전에** 아래 비교 검증의 Mutex 버전 수치를 먼저 재 둔다 (교체하면 다시 재기 번거롭다)
- [ ] Step L-3 비교 검증: **일반 할당 vs 직접 만든 `MemoryPool`** (2026-12-29 사용자 요청, 포트폴리오용)
  - [x] L-3-1 스레드 1개, 64바이트, 바로 해제 (`GameServer/Benchmark/Benchmark.cpp`, 요청으로 Claude가 작성). 2026-12-29 5회 실행: `malloc` 약 10~11ns, Mutex 풀 약 50~54ns → **스레드 하나에서는 Mutex 풀이 약 5배 느림**. 환경: i5-10210U, Ubuntu 22.04 (커널 5.19), g++ 11.3, Release, CPU governor powersave
  - [x] L-3-2 스레드 1, 2, 4, 8개 (요청으로 Claude가 작성, 실행: `./GameServer bench`). 2026-12-29 3회 실행의 중앙값, 전체 처리량(백만 회/초). ThreadSanitizer 경고 0
    - `malloc`: 87 / 172 / 286 / 263
    - Mutex 풀: 19 / 5.0 / 4.2 / 3.3 → **스레드를 늘리면 오히려 느려진다.** 8개에서 `malloc`의 약 1/80
    - 할당과 해제만 쉬지 않고 반복하는, 경쟁이 가장 심한 조건이다. CPU는 물리 코어 4개(논리 8개)
    - ⚠️ 같은 날 밤 폴더를 옮긴 뒤 2회 다시 재니 처리량이 전반적으로 낮았다 (스레드 8개: `malloc` 171~173, Mutex 풀 2.3). 코드 내용은 같다. 원인은 확인하지 않았다 → L-3-3에서는 Mutex 풀과 lock-free 풀을 **같은 시간대에 번갈아** 재서 비교한다
  - [ ] L-3-3 lock-free 스택 구현 → 같은 조건으로 다시 측정. 새 클래스 `LockFreeStack`(`ServerCore/Container/LockFreeStack.h/.cpp`, 2026-12-30 사용자 제안으로 `Container` 폴더 신설, `Container.h`도 이동)으로 따로 만들어, 비교가 끝날 때까지 Mutex 풀을 남겨 둔다
    - [x] ① CAS로 `Push` (2026-12-30 사용자 작성, `SListNode`를 `LockFreeStack.h`로 이동). 임시 코드로 스레드 4개 40,000개 확인, ThreadSanitizer 경고 0. 정식 테스트는 `Pop`과 함께 만든다
      - 트러블슈팅: CAS 실패 후 `pNext_`를 다시 연결하지 않음 → 스레드 4개에서 40,000개 중 15,353~23,781개만 남음 (스레드 1개에서는 정상)
      - 트러블슈팅: CAS로 공개한 **뒤에** 연결 → 개수는 맞지만, 넣는 도중 읽는 스레드가 끊긴 목록을 봄 (실행마다 68~9,584번). 연결을 끝낸 뒤 공개하도록 고쳐 0번
    - [x] ② CAS로 `Pop` (태그 없는 버전, 2026-12-30 사용자 작성). 임시 코드로 스레드 4개가 10만 개를 비울 때까지 꺼내기 200번 → 크래시 0번, 개수 일치
      - 트러블슈팅: `nullptr` 검사를 반복문 앞에서 한 번만 함 → 같은 시험에서 200번 중 197번 크래시. 검사를 `while` 조건 안으로 옮겨 해결
      - 비어 있을 때 `CRASH`가 아니라 `nullptr`을 돌려준다 (새 블록을 만들지는 `MemoryPool`이 판단)
    - [x] ③ ABA 문제를 일부러 재현해 기록 (포트폴리오 소재). 정식 테스트 `LockFreeStackAba` (2026-12-31, 사용자 요청으로 Claude가 작성): 지금 코드는 Debug 50번, Release 50번 모두 OK, 순번을 올리지 않는 복사본은 40번 모두 FAIL. Debug 26 / Release 29 OK, ThreadSanitizer 경고 0
      - 임시 코드로 미리 확인 (2026-12-30): 노드 8개, 스레드 4개가 2개씩 꺼냈다 다시 넣기를 20만 번 반복 → 5번 모두 목록이 망가짐 (8개만 있어야 하는데 100번을 꺼내도 비지 않음, 같은 노드를 두 스레드가 동시에 가짐). 정식 재현 테스트는 아직 없음
      - ②의 확인 질문은 2026-12-30 해설 요청 → 다이어그램 `Docs/Diagrams/PhaseL_ABA.html`로 설명
      - 태그 없는 스택을 임시로 `MemoryPool`에 넣어 측정 (스레드 4개, 80바이트 블록 2개씩, 10만 번): **300번 모두 비정상 종료** (`Pop`의 `allocSize_ == 0` 검사 286번, `Push`의 이중 반납 검사 14번), 그중 16번은 멈추기 전에 이미 데이터가 섞임. 같은 시험에서 Mutex 풀은 10번 모두 정상
    - [x] ④ 순번 태그로 해결 (2026-12-30, 사용자 요청으로 Claude가 작성): `StackHead{pNode_, tag_(UInt64)}`를 16바이트 CAS로 함께 비교. `libatomic` 링크 필요. `is_lock_free()`는 GCC 11에서 0이지만 실제 실행 명령은 `lock cmpxchg16b`
      - 같은 ABA 시험 결과: 목록 손상 5번 중 5번 → 20번 중 0번, 중복 소유 0. 임시 `MemoryPool`에 넣은 시험은 300번 중 300번 비정상 종료 → 248번 모두 정상
      - ThreadSanitizer가 `Pop`의 `pNext_` 읽기와 다른 스레드의 `Push` 쓰기 경합을 찾음 → `SListNode::pNext_`를 `Atomic`으로 변경, 스택 시험 경고 0
      - ⚠️ ⑤에서 해결할 것: 풀에 넣으면 `AttachHeader`의 placement new가 `pNext_`를 다시 만드는 순간과 늦은 `Pop`의 읽기가 겹친다는 경고 1건이 남음 (데이터 손상은 없었음)
      - 확인 질문(미답변): 순번을 64비트 대신 16비트로 하면 어떤 일이 생길 수 있을까?
    - [x] ⑤ `MemoryPool`에 적용, Mutex 풀과 번갈아 측정
      - 명세 전달 (2026-12-30): `lock_`/`pTop_` → `LockFreeStack stack_`, 헤더는 `aligned_alloc` 직후 한 번만 placement new로 만들고 `AttachHeader`는 `allocSize_`만 기록 (`Memory.cpp`의 큰 블록 경로도 포함). 복사본에서 테스트 OK, ThreadSanitizer 경고 0 확인
      - 설계 변경 (2026-12-30 사용자 제안): `MemoryPool`을 부모 클래스로 두고 종류별로 파일을 나눈다. `MemoryPool::Create(MemoryPoolType, blockSize)`로 고르고, 서버 전체 기본값은 `DEFAULT_MEMORY_POOL_TYPE`
        - [x] 부모 `MemoryPool`(검사, 개수, 할당/해제) + `MallocMemoryPool` + `MutexMemoryPool` (사용자 요청으로 Claude가 작성). Debug 24 / Release 27 OK, ThreadSanitizer 경고 0
          - 옛 Mutex 풀(`57f7426`)과 번갈아 2회 측정: 스레드 1개 62.5/62.4 → 68.8/69.7 ns. 약 7ns 증가 (가상 함수 + `pNext_`의 `Atomic` 변경이 함께 들어 있어 각각의 몫은 아직 모름)
          - 🔎 포트폴리오 소재: 보관도 락도 없는 `MallocMemoryPool`이 스레드 4개에서 10.7 (백만 회/초), 순수 `malloc`은 156~160. 스레드들이 함께 쓰는 것은 `useCount_` 하나뿐 → **공유 카운터가 풀 전체의 상한**이 된다는 추정. lock-free로 바꿔도 이 값을 넘기 어렵다. 측정 전에 카운터를 뺀 버전과 비교해 확인할 것
          - 같은 실험에 추가 (2026-12-30): `useCount_`와 `reserveCount_`는 바로 옆에 붙어 있어 같은 캐시 라인에 있을 수 있다. ① 지금 그대로 ② 두 값을 `alignas(64)`로 떼어 놓기 ③ 카운터 없음을 Release, 스레드 1/2/4/8개에서 번갈아 재서 false sharing의 몫과 공유 카운터 자체의 몫을 나눈다. 고치기 전 수치를 먼저 잰다
        - [ ] `LockFreeMemoryPool`: 사용자가 직접 작성 중 (2026-12-31)
          - [x] ⑤-1 클래스와 등록 (`MemoryPoolType`, `Create`, `CMakeLists.txt`). Debug 24 / Release 27 OK, AddressSanitizer 누수 0
            - 트러블슈팅: 소멸자가 스택에서 꺼내기만 하고 `FreeBlock`을 부르지 않음 → 80바이트 블록 3개에서 240바이트 누수. 꺼낸 블록을 해제하도록 고쳐 0
          - [x] ⑤-2 헤더를 한 번만 만들기 (사용자 요청으로 Claude가 작성): `AllocateBlock`과 `Memory::Allocate`의 큰 블록 경로에서 placement new, `AttachHeader`는 `allocSize_`만 기록. `MemoryPoolConcurrent`에 `LockFree` 추가. Debug 25 / Release 28 OK, ThreadSanitizer 경고 0
            - 고치기 전 확인 (복사본, 스레드 4개): 테스트는 OK인데 ThreadSanitizer가 data race 1건 보고. 고친 복사본은 경고 0
        - [ ] 직접 만든 `Lock`을 쓰는 풀 (제안, 사용자 확인 전)
        - [x] ⑤-3 종류를 번갈아 측정 (2026-12-31, 요청으로 Claude가 측정). 벤치마크 3회의 중앙값, 처리량(백만 회/초), 스레드 1 / 2 / 4 / 8개
          - `malloc`: 91.0 / 157.4 / 285.1 / 263.8
          - `MallocMemoryPool`: 37.4 / 16.0 / 14.4 / 18.3
          - `MutexMemoryPool`: 16.1 / 3.8 / 3.5 / 2.6
          - `LockFreeMemoryPool`: 16.4 / 6.0 / 4.1 / 2.9 → 8개에서 Mutex 풀의 약 1.1배, `malloc`의 약 1/90
          - 사용자 예상 (측정 전): 8개에서 가장 빠른 것은 `LockFree`, 가장 느린 것은 `malloc` → 실제는 `malloc`이 가장 빠르고 `Mutex` 풀이 가장 느림
          - 카운터 실험, 스레드 8개 (① 그대로 / ② `alignas(64)`로 분리 / ③ 카운터 없음): `Malloc` 풀 18.3 / 19.9 / **165.1**, `Mutex` 풀 2.6 / 2.9 / 3.2, `LockFree` 풀 2.9 / 3.5 / 3.6
            - `Malloc` 풀의 상한은 공유 카운터가 맞다. 떼어 놓는 것(false sharing 제거)은 거의 효과가 없고, 없애야 9배가 된다
            - `Mutex`, `LockFree` 풀은 카운터를 없애도 느리다 → 모든 스레드가 고치는 **맨 위(`head_`, `pTop_`) 자체**가 상한
          - CPU 사용, 스레드 8개 1초: `Mutex` 풀 약 6.4코어 (그중 커널 4.3~4.5), 자발적 문맥 교환 약 47만~50만 번 / `LockFree` 풀 약 7.5코어 (커널 0), 9~33번
          - `malloc`이 빠른 이유 확인: 스레드별 캐시(tcache)를 끄면 227~254 → 98
          - 코어 하나에 묶은 비교 (2026-12-31, `taskset -c 2`, 스레드 8개, 3회 중앙값): `malloc` 92.1 / `Malloc` 풀 37.3 / `LockFree` 풀 19.2 / `Mutex` 풀 17.6. 카운터를 없애면 풀은 63.0 / 28.6 / 23.8
            - 모든 코어를 쓸 때보다 풀이 2~7배 빠르고, 스레드를 늘려도 느려지지 않는다 → 공유 변수를 코어끼리 빼앗는 비용이 사라짐. 남는 차이에는 원자적 연산 자체의 비용(`Malloc` 풀에서 카운터 연산 하나에 약 5ns)이 들어 있다
          - [x] `useCount_`, `reserveCount_`는 Debug에서만 센다 (2026-12-31 사용자 결정, 요청으로 Claude가 수정). Release에는 `GetUseCount`, `GetReserveCount`가 없다. Debug의 `ObjectPool`, `xnew`는 Stomp를 써서 풀을 거치지 않으므로, 객체가 풀로 돌아갔는지는 Release 테스트의 같은 주소 재사용으로 확인한다. `ObjectPool::GetUseCount`는 셀 수 있는 구성이 없어져 삭제
          - 다음 후보: 스레드마다 블록을 몇 개씩 갖고 있는 캐시(TLS)를 풀 앞에 두기 → 나중으로 미룸 (2026-12-31 사용자 결정, Phase 7에 항목 추가)
          - [x] 기본 풀을 `Mutex` → `Malloc`으로 변경 (2026-12-31). Debug 25 / Release 28 OK, ThreadSanitizer 경고 0, AddressSanitizer 오류 0. 이중 해제(`CrashMemoryDoubleRelease`)는 여전히 크래시로 끝나지만, 해제한 메모리를 읽어 판단하므로 `ASSERT_CRASH` 대신 glibc의 `double free detected`가 먼저 잡기도 한다
      - 비교 기준은 커밋 `57f7426`의 Mutex 풀 (이후 `pNext_`가 `Atomic`으로 바뀌어 지금 코드로 재면 조건이 달라진다)
      - 확인 질문(미답변): `Push`에서 바로 `free`한다면 `LockFreeStack::Pop`의 어느 줄이 위험해질까?
  - 목적: "풀을 만들었다"가 아니라 "일반 할당과 비교해 보고 선택했다"를 숫자로 보인다. 풀이 더 느린 구간이 나와도 그대로 기록한다
  - 비교 대상: ① `malloc`/`free` ② `new`/`delete` ③ Mutex `MemoryPool` ④ lock-free `MemoryPool` ⑤ `xnew`/`xdelete`(크기별 풀 전체 경로)
  - 바꿔 볼 조건
    - 스레드 수: 1, 2, 4, 8, 16
    - 크기: 32, 256, 1024, 4096바이트 (크기가 섞인 경우도 포함)
    - 사용 방식: 바로 해제 / 여러 개를 모았다가 해제 / **다른 스레드에서 해제** (게임 서버의 패킷, Job과 비슷한 경우)
  - 잴 값: 초당 처리 횟수, 1회 시간의 중앙값과 p99, 메모리 사용량(RSS)
  - 공정하게 재는 규칙: **Release만** 사용(Debug는 `StompAllocator`라 비교 의미가 없음), 풀은 미리 채운 경우와 처음부터 시작하는 경우를 나눔, 받은 메모리에 값을 써서 최적화로 사라지지 않게 함, 5회 이상 반복해 중앙값 사용, CPU·커널·컴파일러 버전 기록
  - 결과물: 결과 표와 그래프, "언제 풀이 유리하고 언제 불리한가" 결론, 재현 명령 → `Docs/Study/`에 정리하고 Phase 9에서 사용
- [x] 서버 코드에 남은 Windows 시절 주석과 코드를 Ubuntu GCC 기준으로 수정 (2026-12-30): 정렬 검사 `max_align_t` → 16, `SLIST_ALIGNMENT` → `BLOCK_ALIGNMENT`, 쓰지 않는 매개변수·변수 경고 제거
- [x] Step L-4 정리 (2026-12-31): 학습 정리 문서 추가. `Server.sln`/`.vcxproj`/`.filters` 7개는 뺀 복사본에서 Debug 26 / Release 29 OK로 필요 없음을 확인한 뒤 삭제 (사용자 요청으로 Claude가 삭제)

**완료 기준**: Debug/Release에서 정상 테스트 전부 OK, 크래시 테스트가 기대한 곳에서 멈춤, ThreadSanitizer 경고 없음.

---

## Phase 1. ServerCore 직접 구현 (강의 복습)

> 강의를 보고 **직접 타이핑**한다. 각 단계마다 작은 테스트 코드(GameServer main)로 동작을 확인하고 커밋한다.
> 아래 🔧 표시는 강의 코드의 결함을 내 코드에서 **개선**할 항목이다 (포트폴리오 차별점).

### 1-1. 기반
- [x] Step 1 `Types.h` (고정 크기 정수 `std::int32_t` 등, 동기화 별칭, `USING_SHARED_PTR`)
- [x] Step 1 `CoreMacro.h` 분리 (2층 검증 매크로 `STATIC_ASSERT` → `STATIC_ASSERT_SIZE`, size16/len32) + `Types.cpp`(타입 크기 검증)
- [x] 🔧 `_STOMP`를 Debug에서만 켜도록 분리 (`CoreMacro.h`)
- [x] Step 2 `CRASH` / `ASSERT_CRASH` (2층 구조, `do { } while (0)`, volatile, `#expr`), `OUT`
- [x] Step 3 `CoreTLS` (`LThreadId`만. 나머지 TLS는 해당 Phase에서 추가)
- [x] Step 4 `ThreadManager` (Launch / Join / InitTLS / DestroyTLS, 멤버 `lock_`, `threads_`)
- [x] Step 5 `CoreGlobal` (전역 매니저 생성/소멸 순서, `main`의 지역 객체로 생성, 복사 금지 + 중복 생성 ASSERT)
- [x] Step 6 `CorePch` 정리(`using namespace std` 제거, 자립 헤더) + 스레드 테스트(`Test.h`/`Test.cpp` 분리)
- 미룬 항목: Lock 매크로(`USE_LOCK`/`READ_LOCK`/`WRITE_LOCK`) → 1-2, `LLockStack` → 1-2, `LSendBufferChunk` → 1-5, `LEndTickCount`/`LCurrentJobQueue` → 1-6

### 1-2. 동기화
- [x] Step 1 `Lock` WriteLock/WriteUnlock (CAS, 재귀 Write, 타임아웃) — 🔧 `LThreadId == 0` 검증, Unlock 소유자 검증, `steady_clock`
- [x] Step 2 `Lock` ReadLock/ReadUnlock (RW SpinLock: [WriteThreadId 16bit][ReadCount 16bit])
- [x] Step 3 `ReadLockGuard` / `WriteLockGuard` + `USE_LOCK`/`READ_LOCK`/`WRITE_LOCK` 매크로 (Lock.h에 둠), CorePch에 Lock.h 추가
- [x] Step 4 `DeadLockProfiler` Push/Pop (`LLockStack` TLS, 이름 → ID, 순서 간선 기록, Unlock 순서 검증, `GDeadLockProfiler`) — 🔧 `std::string` 키, Pop에서 없는 이름 등록 방지
- [x] Step 5 `DeadLockProfiler::CheckCycle` (Debug 전용, `enum class VisitState` 3상태 재귀 DFS, `Visiting` 노드로 가는 간선 = 사이클, 닫는 간선 출력) — 전체 경로 출력은 개선 과제
- [x] Step 6 테스트: `CrashDeadLockCycle`(스레드 1: P→Q, Join 후 스레드 2: Q→R→P) → DEADLOCK_DETECTED, `NoCycleLock`(◇ 모양 + 분리된 덩어리) → 통과 (경합 테스트는 Step 4의 `LockContention`)

### 1-3. 메모리
- [x] Step 1 `BaseAllocator` + `xnew`/`xdelete` (`Memory.h`, placement new, 완벽 전달) — 🔧 nullptr 검사, 정렬 `STATIC_ASSERT`, 테스트 `XnewXdelete`
- [x] Step 2 `StompAllocator` (VirtualAlloc, 페이지 끝 배치, 16바이트 정렬) + `DefaultAllocator`(Debug만 Stomp, 2026-12-30 `Memory.h` → `Allocator.h`로 이동) — 🔧 강의 결함 #5, 테스트 `StompAllocFree` / `CrashStompUseAfterFree` / `CrashStompOverflow`
- [x] Step 4-2 `PoolAllocator` (Release의 `DefaultAllocator` 교체, Debug는 Stomp 유지) — 🔧 `nullptr` 해제 규칙 통일, 테스트 `PoolAllocatorAllocFree` / `XnewPoolReuse`
- [x] Step 6-1 `StlAllocator` (2026-12-30 `Memory.h`에서 `StlAllocator.h`로 분리, `DefaultAllocator` 사용, rebind 변환 생성자, `USize` 별칭) — 🔧 넘침 검사, 정렬 검사, 테스트 `StlAllocatorAllocFree` / `StlAllocatorContainers`
- [x] Step 6-2 `MakeShared` → `std::allocate_shared` + `StlAllocator` (컨트롤 블록 + 객체 한 번에) — 테스트 `MakeSharedPoolReuse`(수정) / `MakeSharedWeakHoldsBlock`(신규)
- [x] Step 3-1 `MemoryHeader` (`MemoryPool.h`, SLIST_ENTRY 상속, 16바이트 정렬 `STATIC_ASSERT`, 내부 전용 헤더) — 테스트 `MemoryHeaderAttachDetach`
- [x] Step 3-2 `MemoryPool` (SLIST lock-free Push/Pop, 사용/예약 카운트) — 🔧 이중 Push 검사, 테스트 `MemoryPoolReuse` / `MemoryPoolConcurrent` / `CrashMemoryPoolDoublePush`
- [x] Step 4-1 `Memory` (32~4096 크기별 풀 테이블, 큰 블록 직접 할당, `GMemory`) — 🔧 `size` 범위 검사, 이중 해제 검사, 테스트 `MemoryAllocReuse` / `MemoryBoundarySizes` / `MemoryConcurrent` / `CrashMemoryDoubleRelease`
- [x] Step 5 `MakeShared` (`xnew` + 삭제자 `xdelete<Type>`, 컨트롤 블록은 아직 기본 할당) — 테스트 `MakeSharedRefCount` / `MakeSharedPoolReuse`
- [x] Step 8-1 `ObjectPool<T>` + `ObjectPoolBase` (MemoryPool/Windows.h를 .cpp에 감춤, Debug는 Stomp) — 테스트 `ObjectPoolPopPush` / `ObjectPoolConcurrent`
- [x] Step 8-2 `ObjectPool`용 `MakeShared` (Push 삭제자 + `StlAllocator`로 컨트롤 블록) — 테스트 `ObjectPoolMakeShared` (확인 질문 미답변)
- [x] Step 7 `Container.h` (`Vector`, `List`, `Deque`, `Map`, `Set`, `HashMap`, `HashSet`, `Queue`, `Stack`, `PriorityQueue`, `String`, `WString`, CorePch에 추가) — 테스트 `ContainerAliases` / `ContainerString`
- [x] 테스트: Stomp 모드에서 해제 후 접근(Use-After-Free) 시 즉시 크래시 확인

### 1-4. 네트워크 (epoll)
> IOCP는 "I/O가 **끝났다**"를 알려 주고(Proactor), epoll은 "지금 I/O를 **할 수 있다**"를 알려 준다(Reactor). 그래서 `recv`/`send`를 워커 스레드가 직접 호출하고, 다 못 보낸 데이터도 직접 관리한다.
- [ ] `SocketUtils` (`socket`, 논블로킹 `O_NONBLOCK`, `SO_REUSEADDR`, `SO_LINGER`, `TCP_NODELAY`, `SIGPIPE` 방지 `MSG_NOSIGNAL`)
  - [x] 1-1 `CreateSocket`, `Close` (2026-12-31, 테스트 `SocketCreateClose`)
  - [x] 1-2 `SetReuseAddress`, `SetTcpNoDelay`, `SetLinger` (2026-12-31 요청으로 Claude가 작성, 테스트 `SocketOptions`). 실제 접속으로 세 옵션의 동작도 확인
  - [x] 1-3 `BindAnyAddress`, `Listen` (2026-12-31 요청으로 Claude가 작성, 테스트 `SocketBindListen`)
  - [ ] 🧪 비교 실험(포트폴리오): **`TCP_NODELAY` 켬 vs 끔**. Echo 서버가 동작한 뒤 진행
    - 목적: 작은 패킷을 나눠 보낼 때 Nagle 알고리즘이 지연을 얼마나 늘리는가
    - 비교 대상: 옵션 켬 / 끔. 바꿔 볼 조건: 한 번에 보내기 / 두 번으로 나눠 보내기, 패킷 크기, 같은 PC / 다른 PC
    - 잴 값: 왕복 시간의 중앙값과 p99, 보낸 TCP 세그먼트 수
    - 규칙: 옵션 외에는 같은 코드, 조건마다 3회 실행의 중앙값, 불리한 결과도 기록
    - 결과물: 표 + `Docs/Portfolio/` 문서
    - 예비 측정 (2026-12-31, 같은 PC, 10바이트 두 번 나눠 보내기, 100번 평균 1회): 끔 44.4ms, 켬 0.04ms. 정식 측정은 아직
- [x] `NetAddress` (2026-12-31, 첫 버전은 사용자, 완성은 요청으로 Claude가 작성. 테스트 `NetAddressConvert`)
- [x] `EpollCore` / `EpollObject` (등록·변경·해제, `epoll_wait` Dispatch, 종료 신호용 `eventfd`)
  - [x] 3-1 만들기, `Register`, `Unregister` (2027-01-01 요청으로 Claude가 작성, 테스트 `EpollRegister`)
  - [x] 3-2 `epoll_wait` Dispatch, 레벨 트리거 (2027-01-01 사용자가 작성, 테스트 `EpollDispatch`는 Claude가 작성)
  - [x] 3-3 종료 신호 `eventfd`, `Stop`, `IsStopped` (2027-01-01 요청으로 Claude가 작성, 테스트 `EpollStop`)
- [x] 여러 워커가 한 세션을 동시에 처리하지 않게 하는 방식 결정 (`EPOLLONESHOT` 또는 워커별 epoll)
  - 2027-01-01 비교 설명. **epoll 하나 공유 + `EPOLLONESHOT`으로 결정** (한 워커가 오래 걸려도 다른 유저가 멈추지 않음). 처리를 마친 워커가 다시 켠다. 코드는 Step 4 `EpollCore::Modify` (2027-01-02 Claude가 작성, 테스트 `EpollOneShot`)
  - [ ] 🧪 비교 실험(포트폴리오): **epoll 하나 공유 + `EPOLLONESHOT` vs 워커별 epoll**. Echo 서버가 동작한 뒤 진행
    - 목적: 공유 방식의 추가 `epoll_ctl` 비용과, 워커별 방식의 일 쏠림 중 무엇이 우리 서버에 더 큰 문제인가
    - 바꿔 볼 조건: 접속 수, 워커 수, 모든 유저가 고르게 보냄 / 일부 유저만 바쁨, 처리 시간이 짧음 / 가끔 긴 처리가 섞임
    - 잴 값: 초당 처리 수, 왕복 시간의 중앙값과 p99, 워커별 처리 수
    - 규칙: epoll 구조 외에는 같은 코드, Release, 조건마다 3회 실행의 중앙값, 불리한 결과도 기록
    - 결과물: 표 + `Docs/Portfolio/` 문서
- [x] `Listener` (`accept4`를 `EAGAIN`까지 반복, 🔧 fd 고갈 `EMFILE` 처리)
  - [x] 5-1 `SocketUtils::Accept` (2027-01-02, 첫 부분은 사용자, 완성은 요청으로 Claude가 작성. 테스트 `SocketAccept`)
  - [x] 5-2 `Listener` 클래스 (2027-01-02, `.cpp`의 틀과 소멸자는 사용자, 나머지는 요청으로 Claude가 작성. 테스트 `ListenerAccept`)
  - [x] 5-3 fd 고갈(`EMFILE`) 처리 (2027-01-02 요청으로 Claude가 작성, 테스트 `ListenerFdLimit`). 비상용 fd로 받아서 바로 끊는다. 1초 동안 `Dispatch` **약 182만 번 → 1번**, CPU **약 100% → 0.1% 미만** (3회 실행)
- [ ] `Session` (Connect / Disconnect / Recv / Send, 이벤트 처리 중 생명주기 보장, 🔧 닫힌 fd 번호가 재사용될 때의 오인 방지)
  - [ ] `EpollObject` 수명 지키기 (2027-01-01 나중으로 미룸): `Unregister` 없이 `delete`하면 UAF. 후보는 소멸자에서 등록 여부를 `ASSERT_CRASH`로 검사, 등록된 동안과 소식을 처리하는 동안 `SharedPtr`로 참조 쥐기
  - [x] 6-1 받기, 끊김 알아차리기 (2027-01-02 요청으로 Claude가 작성, 테스트 `SessionRecv`). ThreadSanitizer가 `EPOLL_CTL_MOD`의 순서를 몰라 내는 잘못된 경고는 `EpollCore.cpp`에서 검사용 빌드에만 순서를 알려 주어 해결
  - [ ] 6-2 보내기 (`MSG_NOSIGNAL`, 일부만 보내진 경우)
  - [ ] 6-3 끊기와 수명 (여러 스레드의 `Disconnect`, `delete` 시점)
- [ ] `Service` / `ServerService` / `ClientService` (ClientService는 DummyClient용)
- [ ] 테스트: **Echo 서버** + DummyClient 1개 → 문자열 왕복

### 1-5. 버퍼 & 패킷 조립
- [ ] `RecvBuffer` (read/write 커서, Clean 시 앞으로 당기기)
- [ ] `SendBuffer` / `SendBufferChunk` / `SendBufferManager` (TLS Chunk)
- [ ] Session Send 큐 + Scatter-Gather `sendmsg`, 🔧 일부만 전송된 경우 `EPOLLOUT`으로 이어 보내기
- [ ] `PacketSession` (`[size 2][id 2][payload]`)
- [ ] 🔧 패킷 헤더 검증: `size < sizeof(PacketHeader)` 또는 `size > MAX_PACKET_SIZE` → Disconnect (**size=0 무한루프 방지**)
- [ ] `BufferReader` / `BufferWriter`
- [ ] 테스트: DummyClient 100세션 동시 접속 + 브로드캐스트, 1분 이상 안정 동작

### 1-6. Job 시스템
- [ ] `Job` (람다 / 멤버함수+인자 캡처)
- [ ] `LockQueue<T>`
- [ ] `JobQueue` (`DoAsync`, `DoTimer`, 첫 Push한 스레드가 실행, 시간 초과 시 GlobalQueue로 넘김)
- [ ] `GlobalQueue`
- [ ] `JobTimer` (우선순위 큐, `Distribute`)
- [ ] 워커 루프 `DoWorkerJob` (Dispatch → DistributeReservedJobs → DoGlobalQueueWork)
- [ ] 테스트: Room에 여러 스레드가 동시에 DoAsync → 카운터 정확성 검증

**Phase 1 완료 기준**: 워커 스레드 N개 위에서 Echo/Broadcast가 동작하고, DummyClient 100세션으로 장시간 크래시·누수 없음.

---

## Phase 2. 패킷 파이프라인 (Protobuf + PacketGenerator)

- [ ] `Common/Protobuf`에 `Enum.proto`, `Struct.proto`, `Protocol.proto` 구성
- [ ] `Tools/PacketGenerator` 작성 (ProtoParser.py + Jinja2 템플릿 → `ClientPacketHandler.h` / `ServerPacketHandler.h`)
- [ ] Protobuf 준비: Client의 Windows lib이 3.17.2이므로 서버도 3.17.2로 맞출지, 배포판 패키지를 쓸지 결정 (생성 코드는 각 OS의 protoc 버전과 맞아야 한다)
- [ ] `GenPackets.sh` → CMake `add_custom_command`로 빌드 전에 실행. Windows Client용 생성 방법도 정한다
- [ ] 🔧 핸들러 테이블 `id` 범위 검사 (`GPacketHandler[UINT16_MAX]` 경계 초과 방지)
- [ ] 🔧 핸들러가 false 반환 시 로그 + Disconnect 정책 결정

### 프로토콜 초안 (1차 마일스톤용)

```protobuf
// Enum.proto
enum PlayerType  { PLAYER_TYPE_NONE = 0; PLAYER_TYPE_WEREWOLF = 1; }
enum MoveState   { MOVE_STATE_IDLE = 0; MOVE_STATE_MOVE = 1; MOVE_STATE_ATTACK = 2; }

// Struct.proto
message PosInfo {
  uint64    object_id = 1;
  float     x = 2;  float y = 3;  float z = 4;   // Z-up
  float     yaw = 5;                            // RotationZ (degree)
  MoveState state = 6;
}
message ObjectInfo {
  uint64     object_id   = 1;
  PlayerType player_type = 2;
  string     name        = 3;
  PosInfo    pos_info    = 4;
}

// Protocol.proto
message C_LOGIN       { }
message S_LOGIN       { bool success = 1; }
message C_ENTER_GAME  { }
message S_ENTER_GAME  { bool success = 1; ObjectInfo player = 2; }   // 내 캐릭터
message C_LEAVE_GAME  { }
message S_LEAVE_GAME  { }
message S_SPAWN       { repeated ObjectInfo objects = 1; }           // 다른 유저 등장
message S_DESPAWN     { repeated uint64 object_ids = 1; }            // 다른 유저 퇴장
message C_MOVE        { PosInfo pos_info = 1; }
message S_MOVE        { PosInfo pos_info = 1; }
message C_CHAT        { string msg = 1; }
message S_CHAT        { uint64 object_id = 1; string msg = 2; }
```

**완료 기준**: proto 수정 → 빌드만 하면 서버/클라 핸들러가 자동 갱신된다.

---

## Phase 3. GameServer 컨텐츠

- [ ] `GameSession` (OnConnected / OnDisconnected / OnRecvPacket)
- [ ] `GameSessionManager`
- [ ] `Player` : `objectId`, `PosInfo`, `weak_ptr<GameSession>` (🔧 Session↔Player **순환 참조 제거**)
- [ ] `ObjectIdGenerator` (Atomic uint64)
- [ ] `Room : JobQueue`
  - [ ] `Enter(player)`: 나에게 `S_ENTER_GAME`, 나에게 기존 유저 `S_SPAWN`, 기존 유저에게 나를 `S_SPAWN`
  - [ ] `Leave(objectId)`: 다른 유저에게 `S_DESPAWN`
  - [ ] `HandleMove(player, C_MOVE)`: 위치 갱신 → **나를 제외한** 유저에게 `S_MOVE`
  - [ ] `Broadcast(sendBuffer, exceptId)`
  - [ ] `Update()` 100ms 틱 (`DoTimer`로 자기 자신을 재예약)
- [ ] 🔧 핸들러 입력 검증 (입장 전 C_MOVE 무시, 중복 입장 차단)
- [ ] DummyClient 확장: 로그인 → 입장 → 랜덤 C_MOVE 주기 전송 봇

### 입장/이동 시퀀스

```
ClientA            GameServer(Room)            ClientB(기존 유저)
   │── C_LOGIN ──────▶│                              │
   │◀── S_LOGIN ──────│                              │
   │── C_ENTER_GAME ─▶│ Room->DoAsync(Enter)         │
   │◀ S_ENTER_GAME(나)│                              │
   │◀ S_SPAWN(B...)   │── S_SPAWN(A) ───────────────▶│
   │── C_MOVE ───────▶│ 검증 → 갱신                   │
   │                  │── S_MOVE(A) ────────────────▶│
   │  (연결 종료)       │ Room->DoAsync(Leave)          │
   │                  │── S_DESPAWN(A) ─────────────▶│
```

**완료 기준**: DummyClient 봇 10개가 접속·이동·종료하면 서버 로그상 Spawn/Move/Despawn이 정확히 오간다.

---

## Phase 4. Client 엔진 리팩터링 (네트워크 없이, 싱글에서 검증)

> 네트워크를 붙이기 전에 **싱글 플레이에서 먼저** 구조를 바꾸고 기존 동작이 유지되는지 확인한다.

- [ ] `Level::DestroyActor(Actor*)` 추가 — Tick 순회 중 삭제 안전하게 (**지연 삭제 리스트** → 프레임 끝에 실제 delete)
- [ ] Actor에 `objectId`(uint64) 필드 추가 (0 = 로컬 전용 오브젝트)
- [ ] 입력과 이동 분리
  - [ ] `MovementComponent`가 `InputManager`를 직접 읽지 않도록 변경 → `SetMoveInput(dir, yawDelta)` 형태로 외부 주입
  - [ ] 로컬 입력 수집은 `LocalPlayerController`(또는 LocalPlayer::Tick)에서 담당
- [ ] 애니메이션을 **입력 기반 → MoveState 기반**으로 변경 (`WereWolf::SetMoveState(state)`)
- [ ] `LocalPlayer` / `RemotePlayer` 분리
  - LocalPlayer: 입력 + MovementComponent + CameraComponent
  - RemotePlayer: 카메라 없음, 목표 위치로 보간 이동 (Phase 6에서 고도화)
- [ ] 테스트: 레벨에 LocalPlayer 1 + RemotePlayer 2(더미 경로 이동)를 배치해 싱글로 확인

**완료 기준**: 네트워크 없이도 "내 캐릭터는 입력으로, 다른 캐릭터는 외부 데이터로" 움직이는 구조가 완성된다.

---

## Phase 5. Client ↔ Server 연결 ★ 1차 마일스톤

### 클라이언트 스레드 모델

```
[네트워크 스레드 1개]  ServerSession::OnRecvPacket
        │  (엔진 객체 직접 접근 금지)
        ▼
   PacketQueue (Lock 보호, 또는 SPSC)
        │
[엔진 메인 스레드]  Engine::Run 루프 중 NetworkManager::Tick() 에서 PopAll → 핸들러 실행
                    → Spawn / Move / Despawn → Level / Actor 조작
```

- [ ] Client에 Winsock 기반 `Network` 모듈 추가 + libprotobuf 링크 (ServerCore는 Linux 전용이라 링크하지 않는다)
- [ ] Windows PC → Ubuntu 서버 접속 확인 (서버 IP, 방화벽 `ufw` 포트 열기)
- [ ] 🔧 OogieEngine Debug pch의 `#define new new(_NORMAL_BLOCK, ...)` ↔ protobuf 헤더의 placement new 충돌 확인 (include 순서 / 네트워크 코드 pch 분리)
- [ ] `NetworkManager` : 서버 접속, 네트워크 스레드 기동, 패킷 큐, 메인 스레드 `Tick()`
- [ ] `ServerSession : PacketSession` (OnConnected에서 C_LOGIN)
- [ ] 엔진 루프에 `NetworkManager::Tick()` 호출 지점 추가 (World::OnTick 직전) — IStartup 확장 또는 Level::Tick 활용
- [ ] `ServerPacketHandler` 구현
  - [ ] `S_ENTER_GAME` → LocalPlayer 스폰 (objectId 부여)
  - [ ] `S_SPAWN` → RemotePlayer 스폰, `objectId → Actor*` 맵 등록
  - [ ] `S_MOVE` → 해당 RemotePlayer 목표 위치 갱신
  - [ ] `S_DESPAWN` → DestroyActor + 맵 제거
- [ ] LocalPlayer 이동 시 `C_MOVE` 전송 (**상태 변경 시 즉시 + 이동 중 100ms 주기**)
- [ ] 접속 정보(IP/Port) 설정 파일 또는 커맨드라인 인자

**완료 기준 (1차 마일스톤)**:
클라이언트 2개 이상 실행 → 각자 WereWolf를 조작 → 서로의 화면에 상대 캐릭터가 이동/애니메이션과 함께 보인다 → 한쪽 종료 시 상대 화면에서 사라진다.

---

## Phase 6. 이동 동기화 품질 개선

- [ ] RemotePlayer **보간**: 수신 위치를 버퍼링하고 약 100ms 지연 렌더링으로 선형 보간 (yaw는 최단 각도 보간)
- [ ] 서버 이동 검증: `거리 <= maxSpeed × 경과시간 × 허용오차` 위반 시 보정 `S_MOVE`(본인에게) 전송
- [ ] 서버 시간 동기화: `C_PING` / `S_PING`으로 RTT 측정, 서버 tick 타임스탬프 포함
- [ ] ImGui 네트워크 디버그 창: RTT, 송수신 패킷/초, 접속자 수, 내 objectId
- [ ] (선택) 서버 권한 강화: 클라는 입력(방향/yaw)만 전송, 서버가 시뮬레이션, 클라는 예측 + 보정(Reconciliation)

**완료 기준**: 인위적 지연(100~200ms) 환경에서도 원격 캐릭터가 부드럽게 움직이고, 순간이동 치트가 서버에서 차단된다.

---

## Phase 7. 부하 테스트 & 프로파일링

- [ ] DummyClient: 봇 수 / 이동 주기 / 실행 시간을 인자로 받기
- [ ] 측정: 접속자 수별 CPU, 메모리, 초당 패킷 처리량, Room Job 처리 지연
- [ ] 병목 분석 (`perf`, FlameGraph, `strace -c`)
- [ ] 🧪 비교 실험(포트폴리오): **워커 1개 → 여러 개** (2027-01-01 사용자 요청). 워커 1개로 시작하고, 부하 테스트에서 한계를 확인한 뒤 늘린다
  - 목적: 워커 1개는 봇 몇 명부터 느려지는가? 원인은 정말 워커 하나의 CPU 한계인가? 늘리면 얼마나 좋아지는가?
  - 준비: 워커 수를 `Service`의 설정값으로 두고 **기본값은 1**. 코드는 처음부터 여러 워커에서 안전하게 만든다 (`EPOLLONESHOT`)
  - 순서: ① 워커 1개로 봇을 늘리며 느려지는 지점 찾기 → ② `perf`로 원인 확인 (워커가 코어 하나를 다 쓰는지) → ③ 워커 2, 4, 8개로 같은 부하를 다시 재기 → ④ 기준에 맞는 개수 고르기
  - 바꿔 볼 조건: 봇 수, 워커 수, 패킷 하나를 처리하는 시간 (Echo만 / 이동 검증과 브로드캐스트 포함)
  - 잴 값: 왕복 시간의 중앙값과 p99, 초당 처리 수, 워커별 CPU 사용률
  - 규칙: 재기 전에 "느려졌다"의 기준을 먼저 정한다 (예: p99가 몇 ms를 넘으면). 봇은 가능하면 다른 PC에서 실행. 조건마다 3회 실행의 중앙값. **워커 1개로 충분하거나 늘려도 빨라지지 않으면 그 결과를 그대로 쓴다**
  - 결과물: 표와 그래프 + `Docs/Portfolio/` 문서
- [ ] 할당이 병목으로 나오면 **스레드별 캐시**를 `MemoryPool` 앞에 두기 (Phase L Step L-3에서 미룸). 순서: 스레드별 목록 → `Mutex` 풀과 여러 개씩 주고받기 → 스레드 종료 때 반납 → 측정 → 필요하면 `LockFree`로 교체
- [ ] 개선 예: Room Update에서 이동 패킷을 틱 단위로 **모아서(Batching)** 브로드캐스트
- [ ] 결과를 표/그래프로 기록 (README에 활용)

**완료 기준**: "봇 N명 / 10Hz 이동 기준 서버 CPU x%, 처리량 y pkt/s" 같은 수치를 확보한다.

---

## Phase 8. 확장

- [ ] 🔧 Graceful Shutdown (`Service::CloseService`, 워커 종료 플래그, 세션 정리)
- [ ] 🔧 Session 객체 풀링
- [ ] 로그 시스템 (레벨별, 비동기 파일 출력)
- [ ] 멀티 Room / Zone (Room 별 JobQueue → 자연스러운 병렬화)
- [ ] **AOI(시야) 그리드**: 셀 단위로 Spawn/Despawn/Move 브로드캐스트 범위 제한 → 접속자 증가 대비
- [ ] **io_uring 실험**: epoll 버전과 처리량, 시스템 콜 수 비교
- [ ] **UDP 실험**: 이동 패킷만 UDP로 전송 (시퀀스 번호, 오래된 패킷 폐기), TCP와 비교 측정
- [ ] (먼 미래) DB 연동, 로그인 서버 분리

---

## Phase 9. 포트폴리오 정리

- [ ] 아키텍처 다이어그램 (스레드 모델, JobQueue, 패킷 흐름)
- [ ] 강의 코드 대비 **개선한 점** 정리 (🔧 항목들: 헤더 검증, 순환참조 제거, Stomp 분리 등) + **Windows → Linux 이식기** (Stomp 가드 페이지, lock-free 스택, IOCP → epoll)
- [ ] 아래 "포트폴리오 실험 목록"의 결과를 표와 그래프로 정리
- [ ] 부하 테스트 결과 수치
- [ ] 2~3인 동시 접속 데모 영상
- [ ] 트러블슈팅 기록 (데드락, 크래시, 동기화 이슈를 어떻게 찾고 고쳤는지)

> 포트폴리오의 초점 (2026-12-31 사용자 요청): **검증하고 비교해서 기준에 맞는 선택을 하는 사람**, **시스템의 안정성을 중요하게 여기는 개발자**. 소재마다 비교 수치, 선택 기준, 트러블슈팅과 재검증 결과를 함께 남긴다.

### 포트폴리오 실험 목록 (소재가 나올 때마다 추가)

| 실험 | 답하려는 질문 | 하는 때 | 상태 |
|---|---|---|---|
| `StompAllocator` 가드 페이지 전후 | OS를 옮기면 메모리 검사 도구가 그대로 동작하는가? | Phase L Step L-2 | ✅ 측정 완료: 오버플로 검출 1/100 → 100/100, 누수 1000페이지 → 0. 고치기 전에도 기존 테스트는 전부 통과했다 |
| 일반 할당 vs `MemoryPool` | 직접 만든 풀은 언제 유리하고 언제 불리한가? | Phase L Step L-3 | 🔧 1차 완료 (2026-12-31): 기본 풀 처리량이 스레드 8개에서 2.6 → 172.4 (`malloc`은 275.0). 자료: `Docs/Portfolio/MemoryPool.md`. 크기·사용 방식별 비교와 스레드별 캐시는 남음 |
| `TCP_NODELAY` 켬 vs 끔 | 작은 이동 패킷의 지연은 Nagle 알고리즘 때문에 얼마나 늘어나는가? | Phase 1-4 (Echo 서버가 동작한 뒤) | ⬜ 계획만 있음 |
| epoll 하나 공유 + `EPOLLONESHOT` vs 워커별 epoll | 추가 `epoll_ctl` 비용과 일 쏠림 중 무엇이 더 큰 문제인가? | Phase 1-4 (Echo 서버가 동작한 뒤) | ⬜ 계획만 있음 |
| fd 고갈(`EMFILE`) 처리 전후 | 접속이 한도를 넘으면 서버는 어떻게 되는가? | Phase 1-4 Step 5-3 | ✅ 측정 완료 (2027-01-02): 1초 동안 `Dispatch` 약 182만 번 → 1번, CPU 약 100% → 0.1% 미만. 자료: `Docs/Portfolio/FdLimit.md` |
| 워커 1개 → 여러 개 | 워커 1개는 봇 몇 명부터 느려지고, 늘리면 얼마나 좋아지는가? | Phase 7 (부하 테스트) | ⬜ 계획만 있음 |

---

## 진행 원칙

1. **작게 만들고, 바로 테스트하고, 커밋한다.** (체크박스 1~3개 단위)
2. 강의 코드를 복사하지 않고 **이해한 뒤 직접 작성**한다. 이해가 안 되는 부분은 질문으로 남긴다.
3. 서버(Phase 1~3)와 클라이언트 리팩터링(Phase 4)은 병행 가능하지만, **Phase 5는 둘 다 끝난 뒤** 시작한다.
4. 스레드 경계 규칙: **엔진 객체(Actor, Level)는 엔진 메인 스레드에서만**, **Room 상태는 Room JobQueue 안에서만** 수정한다.
