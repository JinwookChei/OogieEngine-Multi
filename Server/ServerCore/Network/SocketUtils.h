#pragma once
#include "Types.h"

// 함수 선언에는 이름만 있으면 되므로 NetAddress.h는 .cpp에서 include한다
class NetAddress;

/*
		[SocketUtils]
		Linux 소켓 함수를 감싼 함수 모음. 소켓은 커널이 주는 번호(fd)로 다룬다.
		OS 헤더(<sys/socket.h>)는 .cpp에서만 include해서, 쓰는 쪽으로 퍼지지 않게 한다.
*/
namespace SocketUtils
{
	constexpr Int32 INVALID_SOCKET_FD = -1;

	// 논블로킹 TCP 소켓을 만든다. 실패하면 INVALID_SOCKET_FD를 돌려준다
	// fd가 모자라는 것은 서버에서 생길 수 있는 일이라 CRASH하지 않고, 부른 쪽이 판단한다
	Int32 CreateSocket();

	// 소켓을 닫고 INVALID_SOCKET_FD로 바꾼다. 이미 INVALID_SOCKET_FD면 아무 일도 하지 않는다
	void Close(Int32& socket);

	// 포트 바로 다시 쓰기 (SO_REUSEADDR)
	//   켬 : 서버를 껐다가 바로 켜도 같은 포트를 열 수 있다
	//   끔 : 이전 연결의 기록(TIME_WAIT)이 사라질 때까지 포트를 열지 못할 수 있다 (기본값)
	bool SetReuseAddress(Int32 socket, bool enable);

	// 작은 데이터 바로 보내기 (TCP_NODELAY)
	//   켬 : 작은 데이터도 바로 보낸다. 반응이 빨라야 하는 게임에 맞다
	//   끔 : 작은 데이터를 모았다가 보낸다 (Nagle 알고리즘). 회선은 아끼지만 늦어진다 (기본값)
	bool SetTcpNoDelay(Int32 socket, bool enable);

	// 닫을 때 아직 보내지 못한 데이터를 처리하는 방법 (SO_LINGER)
	//   끔      : Close는 바로 끝나고, 남은 데이터는 커널이 마저 보낸다 (기본값)
	//   켬, 0초 : 남은 데이터를 버리고 연결을 바로 끊는다
	//   켬, N초 : 다 보낼 때까지 Close가 최대 N초 기다린다. 그동안 스레드가 멈춘다
	// seconds는 켤 때만 쓰인다
	bool SetLinger(Int32 socket, bool enable, Int32 seconds);

	// 소켓에 포트 붙이기 (bind). 이 컴퓨터의 어느 IP로 들어온 접속이든 받는다
	//   port 0 : 비어 있는 포트를 커널이 골라 준다
	//   실패   : 다른 프로그램이 이미 쓰고 있는 포트일 때 등
	// SetReuseAddress는 이 함수보다 먼저 불러야 한다
	bool BindAnyAddress(Int32 socket, UInt16 port);

	// 접속 받을 준비하기 (listen). 들어온 접속이 기다리는 줄을 만든다
	// BindAnyAddress로 포트를 붙인 뒤에 부른다
	bool Listen(Int32 socket);

	// 접속 하나 받기 (accept). 기다리는 줄에서 한 명을 꺼내, 그 유저와 통신할 새 소켓을 돌려준다
	//   성공 : 새 소켓 번호(논블로킹). outAddress에는 접속한 쪽의 주소를 담는다
	//   실패 : INVALID_SOCKET_FD. outAddress는 바꾸지 않는다
	// 줄에 아무도 없을 때도 실패로 돌아온다. 이때 errno는 EAGAIN이고, 오류가 아니라 "다 받았다"는 뜻이다
	Int32 Accept(Int32 listenSocket, NetAddress& outAddress);
}
