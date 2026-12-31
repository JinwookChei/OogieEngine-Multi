# 🌐 Phase 1-4. 네트워크 (epoll)

> 💡 **목표**: Linux epoll로 여러 클라이언트의 접속과 송수신을 처리하는 네트워크 계층을 만든다.

| Step | 파일 | 한 줄 요약 | 상태 |
|---|---|---|---|
| 1-1 | `Network/SocketUtils.h/.cpp` | 논블로킹 TCP 소켓 만들기와 닫기 | ✅ |
| 1-2 | `Network/SocketUtils.h/.cpp` | 소켓 옵션 | ✅ |
| 1-3 | `Network/SocketUtils.h/.cpp` | 주소 연결과 대기 | ✅ |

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
