# 🐧 Phase L. Linux 이식

> 💡 **목표**: Windows에서 만든 서버를 Ubuntu로 옮긴다. 컴파일만 되게 하는 것이 아니라, 원래 하던 일을 그대로 하는지까지 확인한다.

> 🗺️ 인터랙티브 다이어그램: Docs/Diagrams/PhaseL_VirtualAlloc_vs_mmap.html — 두 OS의 할당 위치와 가드 페이지가 있을 때와 없을 때의 차이

> 🗺️ 인터랙티브 다이어그램: Docs/Diagrams/PhaseL_ABA.html — ABA 문제의 순서, MemoryPool에서 생기는 사고 두 가지, 순번 태그가 막는 과정

| Step | 파일 | 한 줄 요약 | 상태 |
|---|---|---|---|
| L-1 | `Server/CMakeLists.txt` 외 | CMake 구성, Windows 전용 코드 1:1 치환 | ✅ |
| L-2 | `Allocator.h/.cpp` | StompAllocator에 가드 페이지와 크기 기록 추가 | ✅ |
| L-3 | `LockFreeStack.h/.cpp`, `MemoryPool.h/.cpp` 외 | lock-free 스택(CAS, ABA, 순번 태그), 풀 세 종류를 일반 할당과 비교 | ✅ |
| L-4 | — | Visual Studio 서버 프로젝트 파일이 필요 없는지 확인 (삭제는 직접 하기로 함) | 🟡 |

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

## Step L-3. lock-free 스택과 풀 비교

### 🎯 목표
빈 블록 목록을 락 없이 관리하는 스택을 만들고, 일반 할당과 비교해 서버가 쓸 풀을 정한다.

### 📖 개념 1 — CAS
CAS는 "지금 값이 내가 본 값과 같으면 새 값으로 바꾼다"를 한 번에 하는 연산이다. 다르면 바꾸지 않고 최신 값을 알려 준다.

`Push`와 `Pop`은 맨 위를 읽고, 바꿀 값을 준비하고, CAS로 바꾼다. 그 사이 다른 스레드가 바꿨다면 최신 값으로 처음부터 다시 한다.

> 💡 lock-free는 SpinLock과 다르다. SpinLock은 락을 쥔 스레드가 멈추면 모두 기다린다. lock-free에서는 내 CAS가 실패했다면 다른 누군가가 맨 위를 바꾼 것이므로, 전체는 계속 나아간다.

### 📖 개념 2 — ABA 문제
CAS는 값이 같은지만 본다. 맨 위가 A였다가 다른 것으로 바뀌고 다시 A로 돌아와도 "안 바뀌었다"고 판단한다.

1. 스레드 1이 맨 위 A와 다음 B를 읽고 멈춘다.
2. 스레드 2가 A와 B를 꺼내고, A만 다시 넣는다. 이제 A의 다음은 C다.
3. 스레드 1의 CAS가 성공하고, 스레드 2가 쓰고 있는 B가 맨 위가 된다.

해결은 주소 옆에 **순번**을 두는 것이다. 바꿀 때마다 1씩 올리고 주소와 순번을 함께 비교하면, A가 돌아와도 순번이 다르다.

### 📖 개념 3 — 헤더는 한 번만 만든다
풀에서 꺼낸 블록에 헤더를 다시 생성하면 다음 블록 포인터(`pNext_`)까지 새로 쓴다. 그때 늦게 도착한 다른 스레드의 `Pop`이 같은 포인터를 읽고 있을 수 있다. 그래서 헤더는 메모리를 새로 받을 때 한 번만 만들고, 블록을 내줄 때는 크기만 적는다.

### 📖 개념 4 — 함께 고치는 변수가 속도를 정한다
변수를 고치려면 그 변수가 든 캐시 라인(64바이트)을 내 코어가 독차지해야 한다. 여러 스레드가 같은 변수를 고치면 라인이 코어 사이를 오가고, 스레드는 한 줄로 서게 된다. 락을 없애도 고칠 변수가 하나면 마찬가지다.

> 📝 "그러면 코어가 하나일 때는 차이가 없나?"라는 질문에서 시작해 직접 쟀다. 논리 코어 하나에 묶으니 풀이 오히려 2~7배 빨라졌다. 그래도 `malloc`보다 느렸는데, 원자적 연산 자체의 비용이 남기 때문이다.

### 🧱 핵심 코드
```cpp
// 맨 위. 주소와 순번을 16바이트 CAS 한 번으로 함께 비교하고 바꾼다
struct StackHead
{
	SListNode* pNode_ = nullptr;
	UInt64 tag_ = 0;
};
```
```cpp
// Push
do
{
	// CAS가 실패하면 expected가 최신 맨 위로 바뀌므로, 연결과 순번을 다시 맞춘다
	pNode->pNext_ = expected.pNode_;
	desired.tag_ = expected.tag_ + 1;
} while (!head_.compare_exchange_weak(expected, desired));
```
- 연결을 끝낸 뒤에 CAS로 공개한다. 순서가 바뀌면 다른 스레드가 끊긴 목록을 본다.
- `Pop`은 시도할 때마다 비었는지 다시 확인한다.

**풀의 구조**: 검사와 할당은 부모 `MemoryPool`에 한 번만 두고, "빈 블록을 어떻게 보관하는가"만 자식이 구현한다. `DEFAULT_MEMORY_POOL_TYPE` 한 줄로 서버 전체의 풀이 바뀐다.

| 자식 | 보관 방법 |
|---|---|
| `MallocMemoryPool` (기본) | 보관하지 않는다. 매번 할당하고 해제한다 |
| `MutexMemoryPool` | 목록을 Mutex로 보호한다 |
| `LockFreeMemoryPool` | `LockFreeStack`에 넣는다 |

| 처리량, 스레드 8개 (백만 회/초) | 처음 | 카운터를 Debug에서만 센 뒤 |
|---|---|---|
| `malloc` | 263.8 | 275.0 |
| `Malloc` 풀 | 18.3 | **172.4** |
| `Mutex` 풀 | 2.6 | 3.4 |
| `LockFree` 풀 | 2.9 | 3.5 |

> 📝 측정 전 예상은 "`LockFree`가 가장 빠르고 `malloc`이 가장 느리다"였다. 실제는 반대였고, 기본 풀을 `Malloc`으로 정했다. 측정 방법과 원인 실험은 `Docs/Portfolio/MemoryPool.md`에 있다. 스레드별 캐시는 Phase 7에서 필요하면 만든다.

### ⚠️ 겪은 실수
| 실수 | 결과 | 교훈 |
|---|---|---|
| CAS 실패 후 `pNext_`를 다시 연결하지 않음 | 40,000개 중 15,353~23,781개만 남음 | 실패하면 준비한 값을 모두 다시 만든다 |
| CAS로 공개한 뒤에 연결 | 개수는 맞지만 읽는 스레드가 끊긴 목록을 봄 | 준비를 끝낸 다음 공개한다 |
| `nullptr` 검사를 반복문 앞에서 한 번만 함 | 200번 중 197번 크래시 | 다시 시도할 때마다 조건도 다시 확인한다 |
| 순번 없는 스택을 풀에 넣음 (ABA) | 300번 중 300번 비정상 종료 | 주소가 같다고 상태가 같은 것은 아니다 |
| 소멸자가 블록을 꺼내기만 하고 해제하지 않음 | 240바이트 누수 | 보관하는 쪽이 끝까지 책임진다 |

### 🧪 테스트 (`GameServer/Test/Test.cpp`)
| 함수 | 확인 | 기대 결과 |
|---|---|---|
| `LockFreeStackAba` | 노드 8개를 스레드 4개가 2개씩 100,000번 꺼냈다 넣어도, 같은 노드를 동시에 받지 않고 끝난 뒤 8개가 한 번씩만 나오는지 | `OK` (Debug/Release) |
| `MallocMemoryPoolNoReserve` | 블록을 보관하지 않는지 (개수 검사는 Debug만), 16바이트 정렬 | `OK` |
| `MemoryPoolConcurrent` | 풀 세 종류를 스레드 4개가 함께 써도 데이터가 섞이지 않는지 | `OK` |

`LockFreeStackAba`는 순번을 일부러 끈 코드에서 40번 모두 FAIL을 내는 것까지 확인했다.

> 📝 `LockFreeStack`의 `Push`와 `Pop`, `LockFreeMemoryPool`은 사용자가 작성했다. 순번 태그, `Malloc`/`Mutex` 풀, 헤더 생성 방식 변경, 벤치마크, 테스트는 사용자 요청으로 Claude가 작성했다.

### 🧩 복습 질문
**Q1. 순번을 64비트 대신 16비트로 하면 어떤 일이 생길 수 있을까?**
(미답변)

**Q2. `Push`에서 블록을 보관하지 않고 바로 `free`한다면, `LockFreeStack::Pop`의 어느 줄이 위험해질까?**
(미답변)

**Q3. `PushBlock`이 블록을 보관해 놓고 실수로 `false`를 돌려주면 어떻게 될까?**
(미답변)

**Q4. 테스트는 모두 OK인데 ThreadSanitizer가 경고를 냈다면, 왜 그냥 넘어가면 안 될까?**
(미답변)

**Q5. 스레드별 캐시가 있을 때, 스레드 1이 받은 블록을 모두 스레드 2가 해제하는 일을 반복하면 두 스레드의 목록은 각각 어떻게 될까?**
(미답변)

---

## Step L-4. 정리

- Visual Studio 서버 파일 7개(`Server.sln`, `.vcxproj` 3개, `.filters` 3개)를 뺀 복사본에서 Debug와 Release를 빌드하고 테스트가 모두 통과하는 것을 확인했다 (2026-12-31). Ubuntu 빌드에는 필요 없다.

---
