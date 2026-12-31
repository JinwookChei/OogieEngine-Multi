# 📚 OogieEngine_Server 학습 정리

> 💡 OogieEngine(직접 만든 DirectX11 엔진)에 **C++ 게임 서버**를 붙이면서 배운 내용을 Phase/Step 단위로 정리한 문서입니다.
> 나중에 다시 읽을 때 **"왜 이렇게 만들었는지"** 를 이해하는 것이 목표입니다. 코드 전문은 저장소에 있고, 여기에는 핵심 코드와 이유만 담습니다.

> 📝 Phase 0 ~ 1-3은 **Windows(Visual Studio)** 에서 작업한 기록입니다. 2026-12-29부터 서버를 **Ubuntu(CMake, epoll)** 로 옮기고 있으며, 바뀐 내용은 `Plan.md`의 Phase L에 있습니다.

---

## 🗂️ 목차

| Phase | 문서 | 주제 | 상태 |
|---|---|---|---|
| 0 | [Phase0_Setup.md](Phase0_Setup.md) | 솔루션 구성, 빌드 설정, PC별 준비물 | ✅ 완료 |
| 1-1 | [Phase1-1_Foundation.md](Phase1-1_Foundation.md) | Types, CoreMacro, CoreTLS, ThreadManager, CoreGlobal, CorePch | ✅ 완료 |
| 1-2 | [Phase1-2_Synchronization.md](Phase1-2_Synchronization.md) | Atomic vs Mutex, RW SpinLock, LockGuard, DeadLockProfiler(DFS 사이클 검출) | ✅ 완료 |
| 1-3 | [Phase1-3_Memory.md](Phase1-3_Memory.md) | 할당기(Base/Stomp/Pool/Stl), MemoryPool(SLIST), Memory(크기별 풀 48개), MakeShared, Container 별칭, ObjectPool | ✅ 완료 |
| L | [PhaseL_Linux.md](PhaseL_Linux.md), [PhaseL_mmap.md](PhaseL_mmap.md) (개념 정리) | Linux 이식 (CMake, Stomp 가드 페이지, lock-free 스택, 풀 비교) | ✅ 완료 |
| 1-4 | [Phase1-4_Network.md](Phase1-4_Network.md) | 네트워크 (epoll, Session, Service) | 🟡 진행 중 |
| 1-5 | — | 버퍼 & 패킷 조립 | ⬜ |
| 1-6 | — | Job 시스템 | ⬜ |

---

## 🧭 전체 그림 (현재까지)

```
GameServer (exe) ──include──▶ pch.h ──▶ CorePch.h ─┬─ Types.h        (정수/동기화 타입 별칭, SharedPtr)
DummyClient (exe)                                   ├─ CoreMacro.h    (CRASH, ASSERT_CRASH, STATIC_ASSERT ...)
                                                    ├─ CoreTLS.h      (LThreadId, LLockStack)
       libServerCore.a (static) ◀──link──           ├─ CoreGlobal.h   (GThreadManager, GDeadLockProfiler, GMemory)
                                                    ├─ Lock.h         (RW SpinLock, LockGuard, USE_LOCK)
                                                    ├─ Memory.h       (xnew / xdelete, MakeShared → StlAllocator.h → Allocator.h)
                                                    └─ Container.h    (Vector, List, Map, HashMap, String ... = StlAllocator 별칭 → StlAllocator.h)
        ObjectPool.h  : 필요한 곳에서 직접 include (타입 전용 풀)
        MemoryPool.h  : ServerCore 내부 전용
        MemoryHeader.h: ServerCore 내부 전용 (MemoryPool.h가 include)

main()
 └─ CoreGlobal coreGlobal;   ← 전역 매니저 생성 (소멸은 main 종료 시 역순)
     ├─ GMemory              ← 가장 먼저 생성, 가장 마지막 소멸 (크기별 MemoryPool 48개 + poolTable_)
     ├─ GThreadManager       ← 스레드 생성/Join, 스레드마다 TLS 초기화
     └─ GDeadLockProfiler    ← (Debug) 락 순서 검사

메모리 할당 경로 (DefaultAllocator = Debug: StompAllocator / Release: PoolAllocator)
 xnew, MakeShared, Container ──▶ DefaultAllocator ──Release──▶ GMemory ──▶ 크기별 MemoryPool (기본: Malloc)
                                                  └─Debug────▶ StompAllocator (mmap 페이지 + 가드)
 ObjectPool<T>::Pop / MakeShared ──▶ T 전용 MemoryPool (Debug는 StompAllocator)
```

> 🗺️ 인터랙티브 다이어그램: `Docs/Diagrams/Phase1-3_Overview.html`(할당 경로 한 장), `Docs/Diagrams/Phase1-3_Memory.html`(메모리 전체), `Docs/Diagrams/Phase1-3_MemoryPool.html`(Memory ↔ MemoryPool)

---

## 🏷️ 프로젝트 공통 규칙 요약

| 항목 | 규칙 |
|---|---|
| 네이밍 | 멤버 변수 뒤 `_` (`lock_`), 전역 `G`, TLS `L`, 함수 안 static `S` |
| 인코딩 | 서버 소스 UTF-8(BOM), 클라 기존 소스 CP949 |
| 헤더 | **자립 헤더**: 쓰는 곳에서 직접 include. 헤더에는 선언에 필요한 것만, 구현에만 필요한 것은 .cpp에 |
| `using namespace std` | 헤더에서 쓰지 않는다 (CorePch는 클라이언트 엔진에도 들어감) |
| 테스트 | `main`에 직접 쓰지 않고 `Test.h`/`Test.cpp`의 함수로 만들어 `main`에서 호출 |
| 커밋 | 영어 Conventional Commits, Step 표기 (`feat(ServerCore): ... (Phase 1-2 Step 1)`) |

---

## ✍️ 이 문서 작성 방식

- Step이 끝날 때마다 해당 Phase 문서에 섹션을 추가한다.
- 각 Step 섹션 구성: **🎯 목표 → 📖 개념 → 🧱 핵심 코드 → ⚠️ 겪은 실수 → 🧩 복습 질문**
- 복습 질문 중 아직 답하지 않은 것은 `(미답변)`으로 남겨 두고, 답한 뒤 채운다.
- Notion으로 가져오기: Notion → `가져오기` → `Text & Markdown` → 이 폴더의 .md 파일 선택
