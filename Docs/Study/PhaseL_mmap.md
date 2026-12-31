# 🗺️ mmap 정리 (Linux 가상 메모리)

> 💡 **한 줄 요약**: `mmap`은 "이 주소 범위를 이런 권한으로 쓰겠다"고 커널에 등록하는 시스템 콜이다. 등록만 해 두고, 실제 RAM은 처음 접근할 때 붙는다.

> 📝 측정값은 2026-12-29 Ubuntu 22.04(커널 5.19, x64, 페이지 4096바이트)에서 직접 잰 것이다. 다른 PC에서는 달라질 수 있다.

---

## 1. 왜 필요한가

프로그램이 보는 주소는 가상 주소다. CPU는 접근할 때마다 페이지 테이블을 보고 실제 RAM 위치로 바꾼다. 등록되지 않은 주소에 접근하면 실패한다. `mmap`은 그 **등록을 요청하는 창구**다.

- 큰 메모리를 OS에서 직접 받을 때 (glibc의 `malloc`도 큰 요청은 안에서 `mmap`을 쓴다)
- 페이지마다 접근 권한을 다르게 주고 싶을 때 → 우리 `StompAllocator`
- 파일을 메모리처럼 읽고 쓰고 싶을 때
- 프로세스끼리 메모리를 공유할 때

---

## 2. 함수 모양

```cpp
#include <sys/mman.h>

void* mmap(void* addr, size_t length, int prot, int flags, int fd, off_t offset);
int munmap(void* addr, size_t length);
int mprotect(void* addr, size_t length, int prot);
```

| 인자 | 뜻 | StompAllocator에서 |
|---|---|---|
| `addr` | 원하는 시작 주소. `nullptr`이면 커널이 고른다 | `nullptr` |
| `length` | 크기(바이트). 페이지 단위로 올림된다. 0이면 실패 | `totalSize` |
| `prot` | 접근 권한 | `PROT_READ \| PROT_WRITE` |
| `flags` | 매핑 종류 | `MAP_PRIVATE \| MAP_ANONYMOUS` |
| `fd` | 연결할 파일. 익명 매핑이면 -1 | `-1` |
| `offset` | 파일의 어디부터. 페이지 크기의 배수 | `0` |

**prot (권한)**

| 값 | 허용 |
|---|---|
| `PROT_NONE` | 아무 접근도 안 됨 → 가드 페이지 |
| `PROT_READ` | 읽기 |
| `PROT_WRITE` | 쓰기 |
| `PROT_EXEC` | 코드 실행 |

**flags (종류)**

| 값 | 뜻 |
|---|---|
| `MAP_ANONYMOUS` | 파일 없이 0으로 채워진 메모리 |
| `MAP_PRIVATE` | 내가 쓴 내용은 나만 본다 (쓰는 순간 복사, Copy-on-Write) |
| `MAP_SHARED` | 쓴 내용을 다른 프로세스와 공유하고, 파일이면 파일에도 반영된다 |
| `MAP_FIXED` | `addr`을 반드시 그 주소로. 이미 있던 매핑을 **말없이 덮어쓰므로** 주의 |

---

## 3. 호출하면 일어나는 일

```
① mmap(100MB)      커널: "이 범위는 이 프로세스 것"이라고 장부(VMA)에 기록. RAM은 아직 없음
② p[0] = 1         CPU: 페이지 테이블에 없음 → 페이지 폴트 → 커널로 진입
③ 커널              장부 확인 → 허용된 주소다 → 0으로 채운 RAM 한 페이지를 연결
④ 돌아와서 재실행    p[0] = 1 성공. 이후 이 페이지는 폴트 없이 접근
```

장부에 없거나 권한이 맞지 않으면 ③에서 커널이 `SIGSEGV`를 보낸다. 이것이 Segmentation fault다.

**측정: 실제 메모리(RSS)는 언제 늘어나나**

| 시점 | RSS |
|---|---|
| `mmap` 전 | 약 1.9MB |
| 100MB `mmap` 직후 | 약 1.9MB (그대로) |
| 그중 50MB에 쓴 뒤 | 약 53MB |

---

## 4. 해제: munmap

- **크기를 직접 넘긴다.** 커널은 "이 주소로 받았던 것 전체"가 아니라 "이 범위"를 해제한다.
- 그래서 **일부만 해제**할 수도 있다. 3페이지 중 가운데만 해제하면 앞뒤는 계속 쓸 수 있고 가운데만 `SIGSEGV`가 난다 (측정으로 확인).
- 이 성질 때문에 크기를 작게 넘겨도 **성공(0)을 돌려준다.** 남은 페이지는 조용히 샌다.
- 시작 주소는 페이지 경계여야 한다. 아니면 -1과 `EINVAL`.

---

## 5. 권한 바꾸기: mprotect

이미 받은 페이지의 권한을 바꾼다. 시작 주소는 페이지 경계여야 한다.

- `PROT_READ`로 바꾸면 읽기는 되고 쓰기는 `SIGSEGV` (측정으로 확인)
- `PROT_NONE`으로 바꾸면 읽기도 쓰기도 안 된다 → **가드 페이지**

---

## 6. VirtualAlloc과 비교

| | VirtualAlloc (Windows) | mmap (Linux) |
|---|---|---|
| 시작 주소 단위 | 64KB | 4KB (페이지) |
| 실패 시 반환값 | `nullptr` | `MAP_FAILED` (`(void*)-1`) |
| 예약과 커밋 | `MEM_RESERVE` / `MEM_COMMIT`로 나뉨 | 나누는 플래그 없음. `PROT_NONE`으로 잡고 `mprotect`로 연다 |
| 해제 | `VirtualFree(주소, 0, MEM_RELEASE)`, OS가 크기를 기억 | `munmap(주소, 크기)`, 크기는 내가 기억 |
| 권한 변경 | `VirtualProtect` | `mprotect` |
| 파일 연결 | `CreateFileMapping` → `MapViewOfFile` | 같은 `mmap`에 fd를 넘김 |

---

## 7. 비용

| 동작 (20만 회 평균) | 1회 시간 |
|---|---|
| `malloc(64)`, 쓰기, `free` | 약 11ns |
| `mmap(4096)`, 쓰기, `munmap` | 약 2,800ns |

시스템 콜 두 번에 페이지 폴트까지 더해져 약 250배 느리다. 그래서 평소에는 메모리 풀이나 `malloc`을 쓰고, `mmap`을 객체마다 부르는 방식은 Debug 전용으로 둔다.

---

## 8. 매핑 개수 한도

- 권한이 같은 익명 매핑이 붙어 있으면 커널은 장부에서 **하나로 합친다.** 3페이지짜리 `mmap`을 1000번 했는데 `/proc/self/maps`는 2줄만 늘었다.
- 가드 페이지처럼 권한이 다른 페이지가 끼면 합칠 수 없다. 1000개에 가드를 하나씩 두자 약 2000줄이 늘었다.
- 프로세스당 매핑 개수에는 한도(`vm.max_map_count`, 이 PC는 65530)가 있다. 할당 하나가 2개씩 쓰므로, 가드 페이지를 둔 Stomp 할당은 **동시에 약 3만 2천 개**가 한계라고 계산된다. 넘으면 `mmap`이나 `mprotect`가 실패한다.

---

## 9. 자주 하는 실수

> ⚠️ 실패를 `nullptr`과 비교한다 → `MAP_FAILED`와 비교해야 한다.

> ⚠️ `munmap`에 원래보다 작은 크기를 넘긴다 → 오류 없이 누수된다. Windows에서 옮긴 직후의 `StompAllocator`가 실제로 이 상태였다 (5000바이트 할당/해제 1000회에 1000페이지 누수).

> ⚠️ `mmap`이 성공했으니 RAM이 확보됐다고 생각한다 → RAM은 접근할 때 붙는다. 그때 시스템 메모리가 모자라면 OOM Killer가 프로세스를 종료시킬 수 있다.

---

## 10. 직접 확인하는 방법

```bash
# 공식 설명
man 2 mmap

# 프로그램이 부르는 시스템 콜 보기
strace -f -e trace=mmap,munmap,mprotect ./Server/Build/Debug/GameServer

# 현재 셸의 메모리 장부 보기
cat /proc/self/maps

# 매핑 개수 한도
cat /proc/sys/vm/max_map_count
```

---

## 🧩 복습 질문

**Q1. 100MB를 `mmap`한 직후 실제 메모리 사용량이 거의 늘지 않는 이유는?**
(미답변)

**Q2. 8192바이트를 `mmap`하고 `munmap(주소, 4096)`을 호출하면 반환값과 남는 메모리는 어떻게 되나?**
(미답변)
