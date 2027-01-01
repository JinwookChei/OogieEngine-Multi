#include "pch.h"
#include <sys/socket.h>
#include <netinet/in.h>   // IPPROTO_TCP, sockaddr_in, htons
#include <netinet/tcp.h>  // TCP_NODELAY
#include <unistd.h>       // close
#include "SocketUtils.h"
#include "NetAddress.h"

namespace SocketUtils
{
	/*
		[socket() 인자]
		1. 주소 종류
		     AF_INET     = IPv4 (192.168.0.10 같은 주소)  ← 사용
		     AF_INET6    = IPv6
		     AF_UNIX     = 파일 경로. 같은 컴퓨터 안의 프로그램끼리 통신할 때 쓴다
		2. 소켓 종류
		     SOCK_STREAM = TCP. 연결을 맺고, 보낸 순서대로 빠짐없이 도착한다. 메시지의 경계는 없다  ← 사용
		     SOCK_DGRAM  = UDP. 연결 없이 메시지 단위로 보낸다. 사라지거나 순서가 바뀔 수 있다
		   소켓 종류에 |로 붙이는 옵션
		     SOCK_NONBLOCK = 논블로킹. 할 일이 없으면 기다리지 않고 바로 돌아온다  ← 사용
		     SOCK_CLOEXEC  = 다른 프로그램을 실행할 때(exec) 소켓이 넘어가지 않게 한다  ← 사용
		3. 프로토콜
		     0           = 앞의 두 값에 맞는 것을 자동으로 고른다 (SOCK_STREAM이면 TCP, SOCK_DGRAM이면 UDP)  ← 사용
		     IPPROTO_TCP, IPPROTO_UDP = 직접 지정할 때 쓴다
		반환값: 소켓 번호(fd). 실패하면 -1이고 이유는 errno에 있다

		예) TCP: socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)
		    UDP: socket(AF_INET, SOCK_DGRAM  | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)

		[자주 쓰는 소켓 옵션] 소켓을 만든 뒤 setsockopt()로 켠다
		     SO_REUSEADDR = 서버를 껐다가 바로 켜도 같은 포트를 다시 쓸 수 있게 한다
		     TCP_NODELAY  = 작은 데이터를 모으지 않고 바로 보낸다 (Nagle 알고리즘 끄기). TCP 전용
		     SO_LINGER    = 닫을 때 아직 못 보낸 데이터를 어떻게 할지 정한다
		     SO_KEEPALIVE = 주기적으로 TCP 프로토콜 연결 상태를 확인해서 끊어진 연결을 감지한다.
		     SO_RCVBUF, SO_SNDBUF = 커널의 받기, 보내기 버퍼 크기
	*/
	Int32 CreateSocket()
	{
		// 실패하면 -1(= INVALID_SOCKET_FD)이 그대로 나간다
		return ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
	}

	void Close(Int32& socket)
	{
		if (socket == INVALID_SOCKET_FD)
			return;

		::close(socket);
		socket = INVALID_SOCKET_FD;
	}

	bool SetReuseAddress(Int32 socket, bool enable)
	{
		// 커널은 켬/끔을 4바이트 정수로 받는다. bool(1바이트)의 주소를 넘기면 실패한다
		const Int32 value = enable ? 1 : 0;
		return ::setsockopt(socket, SOL_SOCKET, SO_REUSEADDR, &value, sizeof(value)) == 0;
	}

	bool SetTcpNoDelay(Int32 socket, bool enable)
	{
		// 소켓이 아니라 TCP의 옵션이라 레벨이 IPPROTO_TCP다
		const Int32 value = enable ? 1 : 0;
		return ::setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &value, sizeof(value)) == 0;
	}

	bool SetLinger(Int32 socket, bool enable, Int32 seconds)
	{
		linger option = {};
		option.l_onoff = enable ? 1 : 0;
		option.l_linger = seconds;
		return ::setsockopt(socket, SOL_SOCKET, SO_LINGER, &option, sizeof(option)) == 0;
	}

	/*
		[주소 = IP + 포트]
		IP   : 어느 컴퓨터인지
		포트 : 그 컴퓨터의 어느 프로그램인지
		컴퓨터 한 대에 IP가 여러 개일 수 있다 (자기 자신용 127.0.0.1, 공유기에서 받은 192.168.x.x 등).
		INADDR_ANY를 쓰면 그중 어느 IP로 들어오든 받는다. 다른 PC의 클라이언트도 접속해야 하므로 이것을 쓴다.

		[바이트 순서]
		우리 CPU는 숫자를 작은 자리부터 저장하고(리틀 엔디언), 네트워크는 큰 자리부터 쓴다(빅 엔디언).
		예) 포트 7777 = 0x1E61 이 메모리에 놓이는 순서
		     우리 CPU : 61 1E
		     네트워크 : 1E 61
		그래서 주소에 넣기 전에 순서를 바꾼다.
		     htons (host to network short) : 2바이트. 포트에 쓴다
		     htonl (host to network long)  : 4바이트. IP에 쓴다
	*/
	bool BindAnyAddress(Int32 socket, UInt16 port)
	{
		sockaddr_in address = {};
		address.sin_family = AF_INET;                 // 주소 종류. CreateSocket과 같아야 한다
		address.sin_addr.s_addr = htonl(INADDR_ANY);  // 어느 IP로 들어오든 받는다
		address.sin_port = htons(port);

		// bind는 주소 종류가 달라도 받을 수 있게 sockaddr*로 받는다. 실제 크기는 세 번째 인자로 알려 준다
		return ::bind(socket, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0;
	}

	bool Listen(Int32 socket)
	{
		// SOMAXCONN: 기다리는 줄의 최대 길이. 시스템이 정해 둔 큰 값을 쓴다
		return ::listen(socket, SOMAXCONN) == 0;
	}

	/*
		[accept와 accept4]
		둘 다 기다리는 줄에서 접속 하나를 꺼내 새 소켓을 돌려준다.
		     accept  : 새 소켓이 블로킹으로 나온다. 듣는 소켓이 논블로킹이어도 물려받지 않는다
		     accept4 : 네 번째 인자로 새 소켓의 옵션을 정할 수 있다 (Linux 전용)  ← 사용

		[accept4() 인자]
		1. 듣는 소켓
		2. 접속한 쪽의 주소를 받을 곳
		3. 그곳의 크기. 부르기 전에 넣어 두면, 커널이 실제로 적은 크기로 바꿔 준다
		4. 새 소켓의 옵션 (SOCK_NONBLOCK, SOCK_CLOEXEC)
	*/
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
}
