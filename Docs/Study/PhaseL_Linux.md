# 🐧 Phase L. Linux 이식

> 💡 **목표**: Windows에서 만든 서버를 Ubuntu로 옮긴다. 컴파일만 되게 하는 것이 아니라, 원래 하던 일을 그대로 하는지까지 확인한다.

> 🗺️ 인터랙티브 다이어그램: Docs/Diagrams/PhaseL_VirtualAlloc_vs_mmap.html — 두 OS의 할당 위치와 가드 페이지가 있을 때와 없을 때의 차이

> 🗺️ 인터랙티브 다이어그램: Docs/Diagrams/PhaseL_ABA.html — ABA 문제의 순서, MemoryPool에서 생기는 사고 두 가지, 순번 태그가 막는 과정

| Step | 파일 | 한 줄 요약 | 상태 |
|---|---|---|---|
| L-1 | `Server/CMakeLists.txt` 외 | CMake 구성, Windows 전용 코드 1:1 치환 | ✅ |
| L-2 | `Allocator.h/.cpp` | StompAllocator에 가드 페이지와 크기 기록 추가 | ✅ |
| L-3 | `MemoryPool.h/.cpp` | 임시 Mutex → lock-free 스택, 일반 할당과 성능 비교 | ⬜ |
| L-4 | — | Visual Studio 서버 프로젝트 파일 정리 | ⬜ |

---

## Step L-2. StompAllocator 가드 페이지

### 🎯 목표
Linux에서도 오버플로를 그 자리에서 크래시로 잡고, 받은 페이지를 모두 돌려준다.

### 📖 개념 1 — 우연히 얻던 보호
`VirtualAlloc`은 64KB의 배수 주소에서만 새 할당을 시작한다. 그래서 작은 할당의 뒤는 비어 있었고, 넘치면 크래시가 났다. `mmap`은 4KB의 배수면 어디서든 시작할 수 있어 다른 할당이 바로 옆에 올 수 있다. 이때 넘친 쓰기는 옆 할당을 조용히 덮어쓴다.

그대로 옮긴 코드는 기존 테스트를 모두 통과했지만, 100개를 연속으로 할당하고 1바이트씩 넘겨 쓰니 1개만 잡혔다.

> 💡 옆이 비어 있을 수도, 붙어 있을 수도 있다. 어느 쪽도 믿지 않고 막는 페이지를 직접 둔다.

### 📖 개념 2 — munmap은 크기를 모른다
`VirtualFree`는 OS가 영역의 크기를 기억하지만, `munmap`에는 크기를 직접 넘겨야 한다. `Release`는 포인터 하나만 받으므로, 할당할 때 크기를 어딘가에 적어 두어야 한다.

데이터 앞의 빈 공간에 적는 방법도 있지만, 요청 크기가 4096의 배수면 빈 공간이 0이다. 그래서 맨 앞에 한 페이지를 따로 둔다. Debug 전용 할당기라 메모리를 아끼는 것보다 단순한 쪽을 골랐다.

### 🧱 핵심 코드
```
pBase
 ↓
[크기 기록 1페이지][데이터 totalSize][가드 1페이지: 접근 금지]
```
```cpp
// Alloc
const USize mapSize = PAGE_SIZE + static_cast<USize>(totalSize) + PAGE_SIZE;
void* pBase = ::mmap(nullptr, mapSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

USize* pHead = static_cast<USize*>(pBase);
*pHead = mapSize;

void* pGuard = static_cast<Int8*>(pBase) + PAGE_SIZE + totalSize;
Int32 ret = ::mprotect(pGuard, PAGE_SIZE, PROT_NONE);
ASSERT_CRASH(ret == 0);

return PAGE_SIZE + static_cast<Int8*>(pBase) + offset;
```
```cpp
// Release
void* pBase = static_cast<Int8*>(pPtr) - remainder;         // 데이터 첫 페이지
void* pHead = static_cast<Int8*>(pBase) - PAGE_SIZE;        // mmap이 돌려준 주소
USize mapSize = *(static_cast<USize*>(pHead));
const int res = ::munmap(pHead, mapSize);
ASSERT_CRASH(res == 0);
```
- 접근 권한은 페이지 단위로만 바뀐다. `mprotect`의 시작 주소는 페이지 경계여야 하고, 위 계산은 항상 경계에 맞는다.
- 크기는 `munmap` 전에 읽는다. 반납하면 크기를 적은 페이지도 사라진다.

| 측정 (2026-12-29) | 고치기 전 | 고친 뒤 |
|---|---|---|
| 1바이트 오버플로 검출 (100개 중) | 1개 | 100개 |
| 5000바이트 할당/해제 1000회 후 누수 | 1000페이지 | 0페이지 |

### ⚠️ 겪은 실수
| 실수 | 결과 | 교훈 |
|---|---|---|
| `mapSize`에 `PAGE_SIZE`를 한 번만 더함 | 크기 기록과 가드 중 하나의 자리가 없음 | 앞과 뒤에 각각 한 페이지가 필요하다 |
| `Alloc`만 고치고 `Release`는 그대로 둔 중간 상태 | Debug에서 `mprotect`가 ENOMEM으로 실패. 매핑이 65,531개 쌓여 `vm.max_map_count`(65,530)에 걸림 | ENOMEM이 항상 RAM 부족은 아니다 |
| `Release`에서 `mapSize`에 2페이지를 또 더함 | 옆의 커널 영역(`vvar`)까지 해제하려다 `munmap` 실패 | 적어 둔 값이 무엇을 포함하는지 확인한다. 옆이 내 다른 객체였다면 조용히 해제됐을 것이다 |

> 💡 뒤의 두 실수는 시스템 콜의 반환값을 검사하는 `ASSERT_CRASH`가 바로 잡아냈다.

### 🧪 테스트 (`GameServer/Test/Test.cpp`)
| 함수 | 확인 | 기대 결과 |
|---|---|---|
| `StompNoLeak` | 5000바이트 할당/해제 1000번 전후의 가상 메모리 페이지 수(`/proc/self/statm`) 비교 | `OK` (Debug/Release) |
| `StompGuardPage` | 16, 4096, 5008바이트를 100개씩 살려 둔 채, 1바이트 넘친 쓰기가 모두 막히고 마지막 바이트 쓰기는 되는지 | `OK` (Debug/Release) |

크래시가 나야 정상인 검사는 `fork`로 만든 자식 프로세스에서 실행한다. 자식이 죽어도 부모는 계속 진행하므로 정상 테스트처럼 항상 켜 둘 수 있다.

> 📝 2026-12-29: `Alloc`과 `Release`는 사용자가 작성, 주석 정리와 테스트 2개는 사용자 요청으로 Claude가 작성했다. 가드를 없앤 코드에서는 `StompGuardPage`가, 1페이지를 덜 해제한 코드에서는 `StompNoLeak`이 FAIL을 내는 것도 확인했다. 두 경우 모두 기존 `StompAllocFree`는 OK였다.

### 🧩 복습 질문
**Q1. 이식 직후 `CrashStompOverflow`는 혼자 실행하면 크래시가 났다. 그런데 왜 100개를 할당하면 1개만 잡혔을까?**
(미답변)

**Q2. `munmap`한 주소를 OS가 바로 다시 줄 수 있다. 이것이 Use-After-Free 검출에 어떤 빈틈을 남길까?**
(미답변)

---
