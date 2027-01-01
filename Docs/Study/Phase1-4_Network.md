# 🌐 Phase 1-4. 네트워크 (epoll)

> 💡 **목표**: Linux epoll로 여러 클라이언트의 접속과 송수신을 처리하는 네트워크 계층을 만든다.

> 🗺️ 인터랙티브 다이어그램: Docs/Diagrams/Phase1-4_Epoll.html — 워커가 자고 깨는 과정, 두 워커가 한 유저를 동시에 맡는 사고, EPOLLONESHOT과 Modify가 막는 과정

> 💡 혼자 실행되는 예제: Docs/Examples/EpollOneShot.cpp — EPOLLONESHOT이 있을 때와 없을 때, 처리 중에 온 패킷이 다른 워커를 깨우는지 비교

| Step | 파일 | 한 줄 요약 | 상태 |
|---|---|---|---|
| 1-1 | `Network/SocketUtils.h/.cpp` | 논블로킹 TCP 소켓 만들기와 닫기 | ✅ |
| 1-2 | `Network/SocketUtils.h/.cpp` | 소켓 옵션 | ✅ |
| 1-3 | `Network/SocketUtils.h/.cpp` | 주소 연결과 대기 | ✅ |
| 2 | `Network/NetAddress.h/.cpp` | IP와 포트를 묶고 바이트 순서 변환을 숨기는 클래스 | ✅ |
| 3-1 | `Network/EpollCore.h/.cpp` | epoll을 만들고 소켓을 등록하고 빼기 | ✅ |
| 3-2 | `Network/EpollCore.h/.cpp` | 소식을 기다렸다가 객체에 전달하기 | ✅ |
| 3-3 | `Network/EpollCore.h/.cpp` | 잠든 워커를 깨워서 종료하기 | ✅ |
| 4 | `Network/EpollCore.h/.cpp` | 한 유저를 워커 하나만 맡게 하기 (`EPOLLONESHOT`, `Modify`) | ✅ |
| 5-1 | `Network/SocketUtils.h/.cpp` | 접속 한 명 받기 (`Accept`) | ✅ |
| 5-2 | `Network/Listener.h/.cpp` | 포트를 열고 온 접속을 모두 받기 (`Listener`) | ✅ |
| 5-3 | `Network/Listener.h/.cpp` | 접속이 너무 많을 때 바로 끊기 (`RejectOne`) | ✅ |
| 6-1 | `Network/Session.h/.cpp` | 유저가 보낸 데이터 받기 (`Session`) | ✅ |

---

## Step 1-1. 소켓 만들기와 닫기

### 🎯 목표
논블로킹 TCP 소켓을 만들고 안전하게 닫는 함수 두 개를 만든다.

### 📖 개념 1 — 소켓은 번호다
Linux는 파일, 소켓, epoll을 모두 **파일 디스크립터(fd)**라는 `int` 번호로 다룬다. `socket()`을 부르면 커널이 소켓을 만들고, 쓰지 않는 번호 중 가장 작은 것을 준다. 실패하면 `-1`이다.

### 📖 개념 2 — 블로킹과 논블로킹

| | 받을 데이터가 없을 때 `recv`는 |
|---|---|
| 블로킹 (기본) | 데이터가 올 때까지 스레드가 멈춘다 |
| 논블로킹 | 바로 `-1`을 돌려준다. `errno`는 `EAGAIN` |

스레드 몇 개로 여러 명을 처리하므로, 한 명을 기다리느라 스레드가 멈추면 다른 사람도 멈춘다. 그래서 논블로킹을 쓴다.

### 🧱 핵심 코드

```cpp
Int32 CreateSocket()
{
	return ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
}

void Close(Int32& socket)
{
	if (socket == INVALID_SOCKET_FD)
		return;

	::close(socket);
	socket = INVALID_SOCKET_FD;
}
```

| 인자 | 값 | 뜻 |
|---|---|---|
| 주소 종류 | `AF_INET` | IPv4 |
| 소켓 종류 | `SOCK_STREAM` | TCP (UDP는 `SOCK_DGRAM`) |
| 옵션 | `SOCK_NONBLOCK`, `SOCK_CLOEXEC` | 논블로킹 / 다른 프로그램을 실행할 때 소켓이 넘어가지 않음 |
| 프로토콜 | `0` | 앞의 두 값에 맞는 것을 자동으로 고름 |

- `INVALID_SOCKET_FD`가 `-1`이라, `socket()`의 실패 값을 그대로 돌려줘도 약속이 지켜진다.
- OS 헤더(`<sys/socket.h>`, `<unistd.h>`)는 `.cpp`에서만 include한다.

> 📝 `socket()` 인자와 `Close`의 첫 버전은 직접 작성했다. 리뷰 후 수정과 헤더 선언, 주석은 요청으로 Claude가 작성했다.

### ⚠️ 겪은 실수
- **`::socket`을 찾을 수 없음**: `<sys/socket.h>`를 include하지 않았다.
- **함수 내용을 `.h`에 씀**: 여러 `.cpp`가 include하면 중복 정의 오류가 난다. 헤더에는 선언만 둔다.
- **소켓 생성 실패에 `CRASH`를 씀**: fd 부족은 코드의 실수가 아니라 일어날 수 있는 상황이다. 서버가 죽으면 이미 접속한 사람까지 끊기므로, 실패 값을 돌려주고 부른 쪽이 판단한다.

### 🧪 테스트 (`GameServer/Test/Test.cpp`)

| 함수 | 확인 | 기대 결과 |
|---|---|---|
| `SocketCreateClose` | TCP, 논블로킹, CLOEXEC / 닫힌 뒤 커널에서도 닫힘, 변수는 `INVALID_SOCKET_FD` / 두 번 닫아도 그대로 / fd 한도를 0으로 낮추면 크래시 없이 실패 값 | OK |

> 📝 요청으로 Claude가 작성 (2026-12-31). `SOCK_NONBLOCK`을 뺀 복사본과 `::close`를 뺀 복사본에서는 각각 FAIL이 나오는 것도 확인했다.

### 🧩 복습 질문

**Q1. `Close`가 닫은 뒤에 `socket`을 `-1`로 바꾸지 않으면, 실수로 두 번 닫았을 때 어떤 사고가 날 수 있을까?**
> 🔺 내 답: 소켓은 닫았는데 FD를 사용할 수가 있다.
> 💬 보충: 커널은 가장 작은 빈 번호를 다시 준다. 닫은 7번이 새 접속자 B에게 가면, 두 번째 `close(7)`은 B의 연결을 끊고 `send(7)`은 B에게 데이터를 보낸다. 오류가 나지 않아 찾기 어렵다. `-1`로 바꾸는 것은 그 변수 하나만 지키므로, 복사해 둔 fd는 따로 막아야 한다 (소켓은 `Session` 하나만 갖게 한다).

**Q2. 논블로킹 `recv`가 `-1`을 돌려줬다. 이것만 보고 연결을 끊으면 왜 안 될까?**
> ❌ 내 답: 모르겠네요.
> 💬 보충: 논블로킹 `recv`는 "지금 받을 데이터가 없음"도 `-1`로 알려 준다. `errno`를 봐야 한다. `EAGAIN`/`EWOULDBLOCK`이면 연결은 정상이므로 기다리고, `EINTR`이면 다시 시도하고, 그 외(`ECONNRESET` 등)는 연결을 정리한다. 반환값 `0`은 상대가 연결을 정상적으로 끝냈다는 뜻이다.

---

## Step 1-2. 소켓 옵션

### 🎯 목표
게임 서버에 필요한 소켓 옵션 세 개를 켜고 끄는 함수를 만든다.

### 📖 개념

| 옵션 | 하는 일 |
|---|---|
| `SO_REUSEADDR` | `TIME_WAIT`가 남아 있어도 같은 포트를 쓸 수 있게 한다. 서버를 껐다가 바로 다시 켤 때 필요하다 |
| `TCP_NODELAY` | Nagle 알고리즘을 끈다. 앞서 보낸 데이터의 ACK를 기다리지 않고 작은 데이터를 바로 보낸다 |
| `SO_LINGER` | 닫을 때 남은 데이터를 어떻게 할지 정한다 |

`TIME_WAIT`는 연결을 먼저 끊은 쪽에 남는 기록이다(Linux는 60초). 늦게 도착한 옛 데이터가 새 연결에 섞이지 않게 한다.

| `SO_LINGER` 설정 | `close()`를 부르면 |
|---|---|
| 끔 (기본) | 바로 돌아오고, 남은 데이터는 커널이 마저 보낸다 |
| 켬, 0초 | 남은 데이터를 버리고 연결을 즉시 끊는다(RST) |
| 켬, N초 | 다 보내거나 N초가 지날 때까지 기다린다 |

### 🧱 핵심 코드

```cpp
bool SetTcpNoDelay(Int32 socket, bool enable)
{
	const Int32 value = enable ? 1 : 0;
	return ::setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &value, sizeof(value)) == 0;
}
```

- 커널은 켬/끔을 4바이트 정수로 받는다. 그래서 `bool`을 `Int32`에 옮겨 담아 넘긴다.
- `SO_REUSEADDR`, `SO_LINGER`의 레벨은 `SOL_SOCKET`, `TCP_NODELAY`는 TCP의 옵션이라 `IPPROTO_TCP`다.
- `SO_LINGER`만 값이 정수가 아니라 `linger` 구조체다.

> 📝 요청으로 Claude가 작성 (2026-12-31).

### 🧪 테스트 (`GameServer/Test/Test.cpp`)

| 함수 | 확인 | 기대 결과 |
|---|---|---|
| `SocketOptions` | 켜고 끈 값을 커널에서 다시 읽어 비교 / 닫힌 소켓에는 `false` | OK |

> 📝 요청으로 Claude가 작성 (2026-12-31). 실제 접속으로도 확인했다. `SO_REUSEADDR` 없이 `TIME_WAIT`가 남은 포트를 다시 쓰면 `Address already in use`로 실패하고, 켜면 성공했다.

### 🧩 복습 질문

**Q1. 캐릭터 이동 패킷은 20바이트 정도로 작고 자주 보낸다. `TCP_NODELAY`를 켜지 않으면 다른 유저 화면에서 어떻게 보일까?**
> ✅ 끊겼다가 순간이동 하는 것처럼 보인다.
> 💬 보충: 보내는 쪽은 ACK를 기다리고(Nagle), 받는 쪽은 ACK를 약 40ms 미룬다(지연 ACK). 10바이트를 두 번 나눠 보내고 답을 받는 왕복 시간을 같은 컴퓨터 안에서 재 보니 끔 44.4ms, 켬 0.04ms였다 (100번 평균, 1회 측정).

**Q2. 서버가 "강퇴되었습니다" 메시지를 보내고 바로 `Close`한다. 이 소켓이 `SO_LINGER` 켬, 0초라면 어떤 일이 생길 수 있을까?**
> ❌ 내 답: 모르겠어요.
> 💬 보충: 메시지가 상대에게 도착하지 않을 수 있다. `send()`의 성공은 커널의 보내기 버퍼에 넣었다는 뜻일 뿐이고, 켬 0초로 닫으면 남은 데이터를 버린다. 1MB를 보내고 바로 닫아 보니 기본은 전부 도착했고, 켬 0초는 64KB만 도착한 뒤 `Connection reset by peer`가 났다. 짧은 메시지는 도착할 때도 많아서 문제를 놓치기 쉽다.

---

## Step 1-3. 주소 연결과 대기

### 🎯 목표
소켓에 포트를 붙이고(`bind`), 접속을 받을 준비를 하는(`listen`) 함수를 만든다.

### 📖 개념

| 순서 | 함수 | 가게에 비유하면 |
|---|---|---|
| 1 | `socket` | 전화기를 산다 |
| 2 | `bind` | 전화번호를 붙인다 |
| 3 | `listen` | 전화를 받을 수 있게 켠다 |
| 4 | `accept` | 걸려 온 전화를 받는다 (`Listener`에서) |

**주소는 IP와 포트 두 개다.** IP는 어느 컴퓨터인지, 포트는 그 컴퓨터의 어느 프로그램인지를 가리킨다. 컴퓨터에는 IP가 여러 개일 수 있다(자기 자신용 `127.0.0.1`, 공유기에서 받은 `192.168.x.x` 등). `INADDR_ANY`를 쓰면 어느 IP로 들어오든 받는다. 나중에 Windows 클라이언트가 접속해야 하므로 이것을 쓴다.

**네트워크에서는 숫자의 바이트 순서가 다르다.** 우리 CPU는 숫자를 작은 자리부터 저장하고(리틀 엔디언), 네트워크는 큰 자리부터 쓴다(빅 엔디언). 포트 7777은 16진수로 `0x1E61`이다.

| | 메모리에 놓이는 순서 |
|---|---|
| 우리 CPU | `61 1E` |
| 네트워크 | `1E 61` |

그래서 주소에 넣기 전에 포트는 `htons`(host to network short, 2바이트), IP는 `htonl`(host to network long, 4바이트)로 순서를 바꾼다.

**`listen`은 대기 줄을 만든다.** 들어온 접속을 커널이 줄에 세워 두고, 서버가 `accept`로 하나씩 꺼낸다. 줄의 최대 길이로 `SOMAXCONN`을 쓴다.

### 🧱 핵심 코드

```cpp
bool BindAnyAddress(Int32 socket, UInt16 port)
{
	sockaddr_in address = {};
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_ANY);
	address.sin_port = htons(port);
	return ::bind(socket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0;
}
```

- `bind`는 IPv4, IPv6 등 여러 주소 구조체를 하나의 함수로 받으려고 `sockaddr*`를 쓴다. 그래서 `reinterpret_cast`와 실제 크기가 필요하다.
- `SetReuseAddress`는 `BindAnyAddress`보다 먼저 불러야 한다.

> 📝 요청으로 Claude가 작성 (2026-12-31).

### 🧪 테스트 (`GameServer/Test/Test.cpp`)

| 함수 | 확인 | 기대 결과 |
|---|---|---|
| `SocketBindListen` | 지정한 포트로 열림 / 이미 쓰는 포트는 실패 / 실제 접속 / 닫힌 소켓에는 `false` | OK |

> 📝 요청으로 Claude가 작성 (2026-12-31). `htons`를 뺀 복사본과 `INADDR_ANY`를 `127.0.0.1`로 바꾼 복사본에서는 각각 FAIL이 나오는 것도 확인했다.

### 🧩 복습 질문

**Q1. `htons`를 빼먹고 7777을 그대로 넣었다. `bind`는 성공할까? 클라이언트가 7777로 접속하면 어떻게 될까?**
> 🔺 내 답: bind실패. 접속실패한다.
> 💬 보충: `bind`는 **성공**한다. 7777(`0x1E61`)의 바이트가 뒤집혀 24862(`0x611E`)로 읽히는데, 이것도 쓸 수 있는 포트 번호라 커널은 실수인지 알 수 없다. 서버는 24862에서 기다리므로 7777 접속은 `Connection refused`로 실패한다. 서버 쪽에는 오류가 나지 않아 원인을 찾기 어렵다.

**Q2. 서버가 `listen`까지만 하고 `accept`를 한 번도 부르지 않았다. 클라이언트의 `connect`는 성공할까, 실패할까?**
> ❌ 내 답: 성공하지 않는다.
> 💬 보충: **성공**한다. 연결을 맺는 일(3-way handshake)은 커널이 `accept`와 상관없이 끝내고 줄에 세워 둔다. `accept`는 이미 맺어진 연결을 줄에서 꺼내는 함수다. 클라이언트가 미리 보낸 데이터도 커널 버퍼에 쌓여 있다가 나중에 읽힌다. 그래서 `connect` 성공은 서버 프로그램이 나를 처리하기 시작했다는 뜻이 아니다. 줄이 가득 차면 그때는 새 접속이 지연되거나 실패한다.

---

## Step 2. NetAddress

### 🎯 목표
IP와 포트를 하나로 묶은 클래스를 만들고, 바이트 순서 변환을 이 클래스 안에 숨긴다.

### 📖 개념
주소를 쓸 때마다 `sockaddr_in`을 직접 채우면, 한 곳에서만 `htons`를 빼먹어도 엉뚱한 포트로 가는 버그가 생긴다. 그래서 **안에서는 우리 CPU 순서로 갖고, 커널과 주고받을 때만 바꾼다.**

| 위치 | 바이트 순서 |
|---|---|
| `NetAddress`의 멤버 | 우리 CPU 순서 |
| `sockaddr_in` | 네트워크 순서 |

> 💡 **비유**: 지갑에는 원화만 두고 공항에서만 환전하면, 지금 든 돈이 어느 나라 돈인지 헷갈릴 일이 없다.

### 🧱 핵심 코드

```cpp
bool NetAddress::Parse(const char* pIp, UInt16 port, NetAddress& outAddress)
{
	in_addr ipAddress = {};
	if (::inet_pton(AF_INET, pIp, &ipAddress) != 1)
		return false;

	outAddress.ip_ = ntohl(ipAddress.s_addr);
	outAddress.port_ = port;
	return true;
}
```

- `inet_pton`은 성공이 `1`, 잘못된 글자가 `0`, 잘못된 주소 종류가 `-1`이다. 그래서 `1`이 아니면 모두 실패로 본다.
- 생성자는 실패를 돌려줄 수 없어서, 글자를 바꾸는 일은 `static bool Parse`로 만들었다.
- 헤더에는 `struct sockaddr_in;`으로 이름만 알리고(전방 선언), 실제 include는 `.cpp`에서 한다.

> 📝 클래스 구조와 `Parse`의 첫 버전은 직접 작성했다. 나머지 함수와 수정, 주석은 요청으로 Claude가 작성했다 (2026-12-31).

### ⚠️ 겪은 실수
- **받을 때 `htonl`을 씀**: 커널에서 받은 값은 `ntohl`, `ntohs`로 바꾼다. 하는 일은 같지만 이름이 방향을 알려 준다.
- **포트를 바꾸지 않고 저장함**: `sin_port`도 네트워크 순서라 `ntohs`가 필요하다.
- **`sin_addr`를 숫자처럼 씀**: `sin_addr`는 구조체이고, 숫자는 그 안의 `s_addr`다.

### 🧪 테스트 (`GameServer/Test/Test.cpp`)

| 함수 | 확인 | 기대 결과 |
|---|---|---|
| `NetAddressConvert` | 글자와 `sockaddr_in`을 오가도 값이 같음 / 네트워크 순서로 들어감 / 잘못된 글자 6가지를 거르고 원래 값을 유지 | OK |

> 📝 요청으로 Claude가 작성 (2026-12-31). 포트의 순서 변환을 양쪽 모두 뺀 복사본과, 실패를 `-1`로만 검사한 복사본에서는 각각 FAIL이 나오는 것도 확인했다.

### 🧩 복습 질문

**Q1. `port_`에 이미 `htons`한 값을 저장해 두고, `ToSockAddr`에서 `htons`를 한 번 더 불렀다. 7777번으로 접속하려던 클라이언트는 몇 번 포트로 가게 될까?**
> ✅ 의도와 다른 포트로 간다.
> 💬 보충: 24862번으로 간다. 두 번 뒤집으면 원래 순서로 돌아와서, `htons`를 한 번도 부르지 않은 것과 같다.

**Q2. 같은 PC에서 클라이언트 두 개가 우리 서버에 접속했다. 서버가 보는 두 클라이언트의 주소는 무엇이 같고 무엇이 다를까?**
> ✅ IP주소가 같고, 포트가다르다.
> 💬 보충: 클라이언트는 보통 `bind`를 하지 않아서, `connect`할 때 커널이 빈 포트를 골라 준다. 같은 공유기를 쓰는 유저들도 서버에는 같은 IP로 보이므로, 유저는 IP가 아니라 서버가 붙인 세션 ID로 구분한다.

---

## Step 3-1. epoll에 소켓 등록하기

### 🎯 목표
epoll을 만들고 닫는 클래스를 만들고, 지켜볼 소켓을 등록하고 뺀다.

### 📖 개념
epoll은 커널이 갖고 있는 **지켜볼 소켓 목록**이다. 목록에 넣어 두면 소식이 있는 소켓을 커널이 알려 준다.

| 함수 | 하는 일 |
|---|---|
| `epoll_create1` | 목록을 만든다. 목록도 번호(fd)로 다룬다 |
| `epoll_ctl` | 목록에 넣고(`ADD`), 바꾸고(`MOD`), 뺀다(`DEL`) |
| `epoll_wait` | 소식이 올 때까지 기다린다 (Step 3-2) |

등록할 때 `data.ptr`에 객체 주소를 맡기면, 커널은 소식을 알릴 때 그 주소를 그대로 돌려준다. 그래서 소켓 번호로 객체를 찾는 표가 필요 없다.

### 🧱 핵심 코드

```cpp
bool EpollCore::Register(EpollObject* pObject, UInt32 events)
{
	epoll_event event = {};
	event.events = events;
	event.data.ptr = pObject;
	return ::epoll_ctl(epollFd_, EPOLL_CTL_ADD, pObject->GetFd(), &event) == 0;
}
```

- `EpollObject`는 `GetFd`와 `Dispatch`만 가진 부모 클래스다. `EpollCore`는 상대가 `Listener`인지 `Session`인지 몰라도 된다.
- epoll 만들기에 실패하면 `ASSERT_CRASH`로 멈춘다. 시작할 때 한 번 만들고, 없으면 서버가 아무 일도 할 수 없기 때문이다. 등록 실패는 운영 중에 생길 수 있어서 `false`를 돌려준다.
- 복사하면 같은 epoll을 두 번 닫게 되므로 복사를 막았다.

> 📝 요청으로 Claude가 작성 (2027-01-01).

### 🧪 테스트 (`GameServer/Test/Test.cpp`)

| 함수 | 확인 | 기대 결과 |
|---|---|---|
| `EpollRegister` | 등록과 해제가 커널의 목록(`/proc/self/fdinfo`)에 반영됨 / 두 번 등록, 두 번 해제, 닫힌 소켓은 실패 / 소멸자가 epoll을 닫음 | OK |

> 📝 요청으로 Claude가 작성 (2027-01-01). 해제를 하지 않는 복사본, 객체 주소를 맡기지 않는 복사본, epoll을 닫지 않는 복사본에서는 각각 FAIL이 나오는 것도 확인했다.

### 🧩 복습 질문

**Q1. 유저 1000명 중 3명만 데이터를 보냈다. 소켓마다 `recv`를 불러 보는 방식은 epoll보다 무엇이 낭비일까?**
> ✅ 소켓마다 `recv`를 불러보는 방식은 유저 소켓 1000개를 모두 선형적으로 탐색해야 하지만, epoll을 사용하면 커널에서 recv 버퍼가 쌓인 소켓만 알려주기 때문에 CPU를 아낄 수 있다.
> 💬 보충: 1000번 중 997번은 `EAGAIN`만 받고 돌아온다. `recv`는 부를 때마다 커널에 들어갔다 나오는 시스템 콜이라 단순한 반복문보다 훨씬 비싸다.

**Q2. `EpollObject`를 `Unregister`하지 않고 `delete`했는데, 소켓은 아직 열려 있다. 그 소켓에 데이터가 오면 어떤 일이 생길까?**
> 🔺 내 답: 소켓의 recv 버퍼는 쌓이지만 우리 프로세스로 가져오지 못한다. 메모리 누수 발생.
> 💬 보충: 더 큰 문제는 이미 해제된 메모리를 쓰는 것(Use-After-Free)이다. epoll 목록에는 객체 주소(`data.ptr`)가 남아 있어서, 데이터가 오면 `epoll_wait`가 그 주소를 그대로 돌려준다. 그 주소로 `Dispatch`를 부르면 크래시가 나거나, 그 자리에 새로 만들어진 다른 객체를 건드릴 수 있다. 그래서 `delete`하기 전에 `Unregister`해야 한다.

---

## Step 3-2. 소식 기다리기

### 🎯 목표
소식이 올 때까지 기다렸다가, 소식이 온 객체의 `Dispatch`를 부른다.

### 📖 개념 1 — 얼마나 기다릴까 (`timeoutMs`)

| 값 | 소식이 없으면 |
|---|---|
| `-1` | 소식이 올 때까지 잠든다. CPU를 쓰지 않는다 |
| `0` | 바로 돌아온다. 반복해서 부르면 CPU 코어 하나를 거의 다 쓴다 (바쁜 대기) |
| `10` | 최대 10ms 기다린다. 그 전에 소식이 오면 바로 돌아온다 |

### 📖 개념 2 — 알려 주는 방식

| 방식 | 언제 알려 주나 |
|---|---|
| 레벨 트리거 (기본값, 사용) | 읽을 것이 남아 있는 동안 계속 |
| 엣지 트리거 (`EPOLLET`) | 새 데이터가 도착했을 때만. `EAGAIN`이 나올 때까지 모두 읽어야 한다 |

### 📖 개념 3 — `errno`
커널은 실패한 이유를 음수로 돌려주고, C 라이브러리(glibc)가 그 값을 `errno`에 적은 뒤 `-1`을 돌려준다. `errno`는 스레드마다 하나씩 있다. 성공해도 지워지지 않으므로 **실패했을 때만, 바로 다음에** 확인한다.

### 🧱 핵심 코드

```cpp
bool EpollCore::Dispatch(Int32 timeoutMs)
{
	epoll_event events[MAX_EVENT_COUNT];

	const Int32 eventCount = ::epoll_wait(epollFd_, events, MAX_EVENT_COUNT, timeoutMs);
	if(eventCount == -1)
	{
		if(errno != EINTR)
			return false;
	}

	for(int i = 0; i < eventCount; ++i)
	{
		EpollObject* pObject = static_cast<EpollObject*>(events[i].data.ptr);
		pObject->Dispatch(events[i].events);
	}

	return true;
}
```

- 반환값이 `0`이면 시간이 다 된 것이고 오류가 아니다.
- `EINTR`은 기다리는 중에 시그널이 와서 깬 것이라 오류로 보지 않는다. 이때 `eventCount`가 `-1`이라 반복문은 돌지 않는다.
- 배열의 크기가 아니라 받은 개수만큼만 반복한다.

> 📝 직접 작성했다 (2027-01-01).

### ⚠️ 겪은 실수
- **`EINTR` 대신 `EAGAIN`과 비교함**: 기다리는 중에 시그널이 오면 멀쩡한 epoll을 고장으로 보고 `false`를 돌려줬다. `EAGAIN`은 논블로킹 `recv`에서 받을 것이 없다는 뜻이다.
- **소식의 종류 대신 소켓 번호를 넘김**: `pObject->Dispatch(pObject->GetFd())`로 썼다. 둘 다 정수라 컴파일러가 경고하지 않았고, 테스트에서 발견했다.

### 🧪 테스트 (`GameServer/Test/Test.cpp`)

| 함수 | 확인 | 기대 결과 |
|---|---|---|
| `EpollDispatch` | 데이터가 온 객체만 소식의 종류와 함께 불림 / 두 객체를 한 번에 처리 / 시간 초과와 시그널은 오류가 아님 / 닫힌 epoll은 `false` | OK |

> 📝 요청으로 Claude가 작성 (2027-01-01). 위의 두 실수가 있던 코드에서는 FAIL이 나왔고, 고친 뒤 OK가 됐다.

### 🧩 복습 질문

**Q1. 레벨 트리거로 등록한 소켓에 데이터가 왔는데, 객체의 `Dispatch`가 아무것도 읽지 않고 돌아왔다. `EpollCore::Dispatch`를 반복해서 부르는 스레드에는 어떤 일이 생길까?**
> 💬 (해설 요청) 데이터가 커널 버퍼에 그대로 남아 있어서, 다음 `epoll_wait(-1)`이 잠들지 않고 바로 돌아온다. 이것이 끝없이 반복되어 CPU 코어 하나를 거의 다 쓴다. 초인종이 울렸는데 문을 열지 않으면 계속 울리는 것과 같다. 소식을 받으면 읽거나, 더 볼 필요가 없으면 `Unregister`한다.

**Q2. `epoll_event` 배열을 지역 변수가 아니라 `EpollCore`의 멤버로 두고, 워커 스레드 여러 개가 같은 `EpollCore`의 `Dispatch`를 부르면 무엇이 문제일까?**
> 💬 (해설 요청) 배열이 하나뿐이라, 스레드 A가 받은 소식을 처리하는 동안 스레드 B의 `epoll_wait`가 같은 배열을 덮어쓴다. A의 소식은 처리되지 않고, B의 소식은 두 스레드가 동시에 처리하게 된다 (데이터 레이스). 지역 배열은 스레드마다 자기 스택에 따로 생기므로 락 없이 안전하다.

---

## Step 3-3. 잠든 워커 깨워서 종료하기

### 🎯 목표
서버를 끌 때, 소식을 기다리며 잠든 워커를 모두 깨워서 끝낸다.

### 📖 개념
워커는 `Dispatch(-1)`에서 소식이 올 때까지 잠든다. 종료 변수를 `true`로 바꿔도 잠든 워커는 확인하지 못한다. 워커를 깨우는 것은 epoll에 오는 소식뿐이다.

그래서 `eventfd`를 만들어 epoll에 등록해 둔다. `eventfd`는 안에 숫자 하나가 있는 알림용 fd이고, 숫자가 0보다 커지면 `EPOLLIN` 소식이 된다.

> 💡 **비유**: 잠든 워커를 깨우는 초인종이다.

종료 순서: `Stop()` → 종료 변수를 `true`로 바꿈 → 초인종을 누름 → 워커가 깨어남 → `IsStopped()`를 확인하고 반복을 끝냄

### 🧱 핵심 코드

```cpp
void EpollCore::Stop()
{
	isStopped_ = true;
	::eventfd_write(wakeFd_, 1);
}
```

- 변수를 먼저 바꿔야, 깨어난 워커가 바로 `true`를 본다.
- 초인종은 `EpollObject`가 아니라서 `data.ptr`에 `nullptr`을 맡긴다. `Dispatch`는 `nullptr`이면 건너뛴다. 이 검사가 없으면 크래시가 난다.
- `isStopped_`는 여러 스레드가 함께 읽고 쓰므로 `Atomic<bool>`이다.

> 📝 요청으로 Claude가 작성 (2027-01-01).

### 🧪 테스트 (`GameServer/Test/Test.cpp`)

| 함수 | 확인 | 기대 결과 |
|---|---|---|
| `EpollStop` | `Stop` 전에는 워커 4개가 잠들어 있음 / `Stop` 한 번으로 모두 끝남 / 종료 뒤에 온 스레드도 잠들지 않음 / 연 fd를 모두 닫음 | OK |

> 📝 요청으로 Claude가 작성 (2027-01-01). 초인종을 누르지 않는 복사본과 eventfd를 닫지 않는 복사본에서는 FAIL이, `nullptr` 검사를 뺀 복사본에서는 크래시가 나는 것도 확인했다. ThreadSanitizer 경고는 0개다.

### 🧩 복습 질문

**Q1. 초인종 없이 워커가 `Dispatch(100)`을 반복하면서 `IsStopped`를 확인해도 종료할 수 있다. 그래도 초인종이 있으면 무엇이 더 좋을까?**
(미답변)

**Q2. 워커 4개가 자고 있다. 처음 깨어난 워커가 초인종의 숫자를 읽으면 숫자가 `0`으로 돌아간다. 나머지 워커 3개는 어떻게 될 수 있을까?**
(미답변)

---

## Step 4. 한 유저를 워커 하나만 맡게 하기

### 🎯 목표
`EPOLLONESHOT`으로 꺼진 알림을 다시 켜는 `Modify`를 만든다.

### 📖 개념 1 — 왜 필요한가
워커가 여러 개면 한 유저의 패킷 두 개를 두 워커가 동시에 처리할 수 있다. 100골드로 물약과 검을 함께 사는 사고가 생길 수 있다.

> 💡 **한 줄 요약**: 가져갈 때 자동으로 꺼지고(`EPOLLONESHOT`), 다 끝나면 내가 다시 켠다(`Modify`).

> 💡 **비유**: 의사가 환자의 차트를 가져가면 다른 의사는 그 환자를 볼 수 없다. 진료가 끝나면 차트를 돌려놓는다.

### 📖 개념 2 — 두 방식의 비교

| | epoll 하나 공유 + `EPOLLONESHOT` (선택) | 워커마다 epoll 하나씩 |
|---|---|---|
| 일 나누기 | 쉬는 워커가 가져가서 고르다 | 한 워커에 몰릴 수 있다 |
| 추가 비용 | 소식마다 `epoll_ctl`을 한 번 더 부른다 | 없다 |
| 한 워커가 오래 걸리면 | 다른 워커가 나머지 유저를 처리한다 | 그 워커의 유저가 모두 기다린다 |

워커가 게임 로직도 처리하므로, 한 워커가 오래 걸려도 다른 유저가 멈추지 않는 쪽을 골랐다. 성능 비교는 Echo 서버 이후에 잰다.

### 🧱 핵심 코드

```cpp
bool EpollCore::Modify(EpollObject* pObject, UInt32 events)
{
	epoll_event event = {};
	event.events = events;
	event.data.ptr = pObject;
	return ::epoll_ctl(epollFd_, EPOLL_CTL_MOD, pObject->GetFd(), &event) == 0;
}
```

- 알림이 꺼져도 소켓은 epoll 목록에 남아 있다. 그래서 `ADD`가 아니라 `MOD`를 쓴다.
- `MOD`는 맡긴 값까지 통째로 바꾼다. `data.ptr`을 비워 두면 `nullptr`이 되어 초인종으로 취급된다.

> 📝 방식은 비교한 뒤 직접 골랐고, 코드는 Claude가 작성했다 (2027-01-02).

### 🧪 테스트 (`GameServer/Test/Test.cpp`)

| 함수 | 확인 | 기대 결과 |
|---|---|---|
| `EpollOneShot` | 꺼진 동안 조용함 / `Modify`로 켜면 기다리던 소식이 옴 / 워커 4개가 데이터 100개를 겹치지 않고 빠짐없이 처리 | OK |

> 📝 Claude가 작성 (2027-01-02). `EPOLLONESHOT`을 뺀 복사본과 `data.ptr`을 비운 복사본에서는 각각 FAIL이 나오는 것도 확인했다. ThreadSanitizer 경고는 0개다.

### 🧩 복습 질문

**Q1. 워커가 깨어나자마자, 데이터를 읽기 전에 `Modify`로 알림을 다시 켜면 어떤 문제가 생길까?**
(미답변)

**Q2. 알림이 꺼져 있는 동안 유저가 접속을 끊었다. 서버는 이것을 언제 알게 될까?**
(미답변)

---

## Step 5-1. 접속 한 명 받기

### 🎯 목표
기다리는 줄에서 유저 한 명을 꺼내, 그 유저와 통신할 소켓과 주소를 얻는다.

### 📖 개념 1 — 듣는 소켓과 유저 소켓

> 💡 **비유**: 듣는 소켓은 식당 입구의 안내 직원이고, `accept`가 돌려주는 새 소켓은 그 손님의 테이블이다. 안내 직원은 입구에 남아 다음 손님을 받는다.

### 📖 개념 2 — `accept`와 `accept4`

| | `accept` | `accept4` (사용) |
|---|---|---|
| 인자 | 3개 | 4개 (마지막이 옵션) |
| 새 소켓 | 블로킹 | `SOCK_NONBLOCK`으로 바로 논블로킹 |

Linux에서는 듣는 소켓이 논블로킹이어도 새 소켓은 물려받지 않는다.

### 🧱 핵심 코드

```cpp
Int32 Accept(Int32 listenSocket, NetAddress& outAddress)
{
	sockaddr_in address = {};
	socklen_t addressSize = sizeof(address);

	const Int32 clientSocket = ::accept4(listenSocket, reinterpret_cast<sockaddr*>(&address), &addressSize, SOCK_NONBLOCK | SOCK_CLOEXEC);
	if (clientSocket == INVALID_SOCKET_FD)
		return INVALID_SOCKET_FD;

	outAddress = NetAddress(address);
	return clientSocket;
}
```

- `addressSize`에는 부르기 전에 크기를 넣는다. 0이면 커널이 주소를 적지 않는다.
- 줄에 아무도 없으면 `EAGAIN`으로 실패한다. 오류가 아니라 "다 받았다"는 뜻이다.

> 📝 `accept4`를 부르는 부분까지 직접 작성했고, 결과 처리와 주석은 요청으로 Claude가 작성했다 (2027-01-02).

### 🧪 테스트 (`GameServer/Test/Test.cpp`)

| 함수 | 확인 | 기대 결과 |
|---|---|---|
| `SocketAccept` | 두 명의 접속을 한 명씩 받음 / 주소가 맞음 / 새 소켓이 논블로킹 / 새 소켓으로 데이터가 들어옴 / 아무도 없으면 `EAGAIN` | OK |

> 📝 요청으로 Claude가 작성 (2027-01-02). `SOCK_NONBLOCK`을 뺀 복사본, `addressSize`를 0으로 둔 복사본, 주소를 담지 않는 복사본에서는 각각 FAIL이 나오는 것도 확인했다.

### 🧩 복습 질문

**Q1. 유저 1000명이 접속해 있다. 듣는 소켓과 유저 소켓은 각각 몇 개일까?**
> ✅ 듣는 소켓은 1개, 유저 소켓은 1000개.
> 💬 보충: epoll에는 이 1001개와 종료용 초인종(`eventfd`)이 등록된다. 유저가 많아지면 프로세스가 가질 수 있는 fd 개수가 모자랄 수 있다.

**Q2. `accept4`의 옵션에서 `SOCK_NONBLOCK`을 빼먹었다. 그 유저의 데이터를 `recv`로 읽는 워커에게 어떤 일이 생길 수 있을까?**
> ✅ 소켓의 recv 버퍼가 비어 있으면 Blocking된다.
> 💬 보충: 멈춘 워커는 다른 유저도 처리하지 못하고, `epoll_wait`가 아니라 `recv`에서 자고 있어서 `Stop()`의 초인종도 듣지 못한다. 그런 유저가 워커 수만큼 생기면 서버 전체가 멈춘다.

---

## Step 5-2. 입구 담당자 만들기

### 🎯 목표
포트를 열고, 접속이 오면 모두 받아서 "새 유저가 왔다"고 알려 주는 클래스를 만든다.

### 📖 개념 1 — 부품을 조립한다

| 하는 일 | 쓰는 부품 |
|---|---|
| 문을 연다 | `SocketUtils` |
| 접속이 올 때까지 기다린다 | `EpollCore` |
| 한 명씩 받는다 | `SocketUtils::Accept` |
| 받은 유저를 넘긴다 | 콜백 `onAccept_` |

받은 유저를 어떻게 할지는 `Listener`가 정하지 않는다. 그래서 `Session`을 몰라도 된다. 받은 소켓을 닫는 책임은 콜백을 받은 쪽에 있다.

### 📖 개념 2 — 접속이 들어오는 순서
1. 유저가 접속하면 epoll이 워커를 깨운다.
2. 워커가 `Listener::Dispatch`를 부른다.
3. 줄이 빌 때까지 `Accept`를 반복하고, 한 명마다 콜백을 부른다.
4. 줄이 비면(`EAGAIN`) `Modify`로 알림을 다시 켠다.

### 🧱 핵심 코드

```cpp
const bool started = SocketUtils::SetReuseAddress(listenSocket_, true)
	&& SocketUtils::BindAnyAddress(listenSocket_, port)
	&& SocketUtils::Listen(listenSocket_)
	&& pCore_->Register(this, EPOLLIN | EPOLLONESHOT);

if (started == false)
	Close();
```

- `&&`는 앞이 실패하면 뒤를 부르지 않는다. 그래서 실패 처리를 한 곳에 모을 수 있다.
- 등록은 마지막이다. 등록하는 순간 다른 워커가 `Dispatch`를 부를 수 있다.
- `Dispatch`에서 `EINTR`와 `ECONNABORTED`는 한 번만 실패한 것이라 계속 받는다.

> 📝 `.cpp`의 틀과 소멸자는 직접 작성했고, 나머지는 요청으로 Claude가 작성했다 (2027-01-02).

### 🧪 테스트 (`GameServer/Test/Test.cpp`)

| 함수 | 확인 | 기대 결과 |
|---|---|---|
| `ListenerAccept` | 워커 4개로 25명씩 두 번 접속을 모두 한 번씩 받음 / 콜백이 겹치지 않음 / 쓰는 포트면 실패 / 닫으면 접속 거절 / 같은 포트로 다시 열림 / 남는 소켓 없음 | OK |

> 📝 요청으로 Claude가 작성 (2027-01-02). 일부러 망가뜨린 복사본 세 개에서는 각각 FAIL이 나오는 것도 확인했다. ThreadSanitizer 경고는 0개다.

### 🧩 복습 질문

**Q1. 유저 3명이 동시에 접속했다. 반복하지 않고 `Accept`를 한 번만 부른 뒤 `Modify`를 부르면, 나머지 2명은 영영 들어오지 못할까?**
(미답변)

**Q2. `Start`에서 `Listen`이 실패했는데, 소켓을 닫지 않고 `false`만 돌려주면 무엇이 문제일까?**
(미답변)

---

## Step 5-3. 접속이 너무 많을 때

### 🎯 목표
프로세스가 가질 수 있는 fd가 모자라도 서버가 CPU를 낭비하지 않게 한다.

### 📖 개념 1 — 무엇이 문제인가
fd가 모자라면 `accept4`가 `EMFILE`로 실패한다. 받지 못한 유저는 줄에 그대로 남는다. 레벨 트리거 epoll은 줄이 비지 않은 것을 보고 바로 다시 깨운다. 워커는 깨어나고 실패하기를 쉬지 않고 반복한다.

### 📖 개념 2 — 비상용 fd

> 💡 **비유**: 만석인 식당에서 손님을 문 앞에 세워 두면 계속 문을 두드린다. 비상용 의자에 잠깐 앉혀 "오늘은 만석입니다"라고 알리고 돌려보낸다.

1. 평소에 쓸모없는 fd 하나(`/dev/null`)를 갖고 있는다.
2. 자리가 모자라면 그것을 닫아 한 자리를 만든다.
3. 그 자리로 유저를 받아서 바로 끊는다.
4. 비상용 fd를 다시 연다.

### 🧪 측정 (Release, 워커 1개, 1초, 3회 실행)

| | `Dispatch` 횟수 | CPU 사용률 | 넘친 7명 |
|---|---|---|---|
| 고치기 전 | 약 182만 번 | 약 100% | 연결된 채 계속 기다린다 |
| 고친 뒤 | 1번 | 0.1% 미만 | 바로 끊긴 것을 안다 |

| 함수 | 확인 | 기대 결과 |
|---|---|---|
| `ListenerFdLimit` | 자리 3개에 10명 접속 → 3명 받고 7명 끊음 / 그 뒤 조용함 / 자리가 나면 다시 받음 | OK |

> 📝 코드와 테스트는 요청으로 Claude가 작성했다 (2027-01-02). 이 처리를 뺀 복사본에서는 FAIL이 나오는 것도 확인했다.

### ⚠️ 한계
비상용 fd를 닫은 순간 다른 스레드가 그 자리를 먼저 가져갈 수 있다. 이때는 1ms 쉬고 다시 시도한다.

### 🧩 복습 질문

**Q1. 동시 접속이 몰려 서버의 fd가 모두 떨어지면 어떤 일이 생기고, 어떻게 막았는가?** (면접 대비)
(미답변)

---

## Step 6-1. 유저가 보낸 데이터 받기

### 🎯 목표
유저 한 명을 맡아서, 보낸 데이터를 읽고 끊긴 것을 알아차리는 클래스를 만든다.

### 📖 개념 1 — `Session`은 테이블 담당 직원이다
`Listener`가 입구 담당자라면 `Session`은 손님 한 명을 맡는 직원이다. 유저마다 소켓, 주소, 받은 데이터를 따로 가진다.

### 📖 개념 2 — `recv`의 반환값

| 반환값 | 뜻 | 할 일 |
|---|---|---|
| 0보다 크다 | 그만큼 읽었다 | `OnRecv`, 알림 다시 켜기 |
| 0 | 상대가 접속을 끊었다 | `Disconnect` |
| -1, `EAGAIN` 또는 `EINTR` | 오류가 아니다 | 알림만 다시 켜기 |
| -1, 나머지 | 접속이 망가졌다 | `Disconnect` |

### 🧱 핵심 코드

```cpp
const Int32 recvSize = static_cast<Int32>(::recv(socket_, recvBuffer_, RECV_BUFFER_SIZE, 0));

if (recvSize == 0)
{
	Disconnect();
	return;
}
```

- 소식 한 번에 한 번만 읽는다. 쉬지 않고 보내는 유저가 워커를 독차지하지 못한다.
- `OnRecv` 안에서 끊을 수 있으므로, `Modify` 전에 소켓이 열려 있는지 확인한다.
- `Modify`를 부르는 순간 다른 워커가 이 객체를 가져갈 수 있다. 그 뒤에는 멤버를 건드리지 않는다.

### ⚠️ 겪은 실수: ThreadSanitizer의 잘못된 경고
테스트는 모두 통과했는데 ThreadSanitizer가 데이터 레이스 5개를 경고했다.

1. **의심**: `EPOLLONESHOT`으로 한 번에 워커 하나만 들어오는데 왜 겹친다고 할까?
2. **확인**: 겹치지 않는 똑같은 작은 프로그램을 `EPOLL_CTL_ADD`와 `EPOLL_CTL_MOD`로 만들었다. `ADD`는 조용하고 `MOD`만 경고했다. 도구가 `MOD`의 순서를 모르는 것이었다.
3. **해결**: 검사용 빌드에서만 `__tsan_release`, `__tsan_acquire`로 순서를 알려 주었다.
4. **검증**: 10번 실행해 경고 0개. `EPOLLONESHOT`을 일부러 뺀 복사본에서는 여전히 경고가 나온다. 진짜 문제를 가린 것이 아니다.

### 🧪 테스트 (`GameServer/Test/Test.cpp`)

| 함수 | 확인 | 기대 결과 |
|---|---|---|
| `SessionRecv` | 워커 4개, 유저 9명이 20,000바이트씩 번갈아 보내도 섞이거나 빠지지 않음 / 정상 종료, 강제 종료, 서버가 끊기를 한 번씩만 알려 줌 / 데이터가 없어도 끊지 않음 / 남는 소켓 없음 | OK |

> 📝 코드와 테스트는 요청으로 Claude가 작성했다 (2027-01-02). 반환값 0을 무시한 복사본과 `EAGAIN`을 오류로 본 복사본에서는 FAIL이 나오는 것도 확인했다.

### 🧩 복습 질문

**Q1. 클라이언트가 `"HELLO"`와 `"WORLD"`를 따로 두 번 보냈다. 서버의 `OnRecv`도 꼭 두 번, 같은 모양으로 불릴까?** (면접 대비)
(미답변)

---
