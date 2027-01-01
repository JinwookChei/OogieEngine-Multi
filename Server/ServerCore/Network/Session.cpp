#include "pch.h"
#include <sys/epoll.h>    // EPOLLIN, EPOLLONESHOT
#include <sys/socket.h>   // recv
#include <cerrno>
#include "Session.h"
#include "SocketUtils.h"

Session::~Session()
{
	Disconnect();
}

bool Session::Start(EpollCore* pCore, Int32 socket, const NetAddress& address)
{
	// 이미 유저를 맡고 있다
	if (socket_ != SocketUtils::INVALID_SOCKET_FD)
		return false;

	pCore_ = pCore;
	socket_ = socket;
	address_ = address;

	// 등록하는 순간 다른 워커가 Dispatch를 부를 수 있으므로, 등록은 마지막에 한다
	if (pCore_->Register(this, EPOLLIN | EPOLLONESHOT) == false)
	{
		SocketUtils::Close(socket_);
		return false;
	}

	return true;
}

void Session::Disconnect()
{
	if (socket_ == SocketUtils::INVALID_SOCKET_FD)
		return;

	// 번호로 등록을 해제하므로, 소켓을 닫기 전에 먼저 해제한다
	pCore_->Unregister(this);
	SocketUtils::Close(socket_);
	OnDisconnected();
}

Int32 Session::GetFd() const
{
	return socket_;
}

/*
	[recv()의 반환값]
	     0보다 크다 : 그만큼 읽었다
	     0          : 상대가 접속을 끊었다. "데이터가 없다"는 뜻이 아니다
	     -1         : errno를 본다
	                    EAGAIN : 지금은 읽을 데이터가 없다 (오류가 아니다)
	                    EINTR  : 시그널 때문에 중간에 돌아왔다 (오류가 아니다)
	                    나머지 : 접속이 망가졌다. 예) ECONNRESET = 상대가 강제로 끊었다
*/
void Session::Dispatch(UInt32)
{
	// 한 번만 읽는다. 쉬지 않고 보내는 유저가 있어도 워커를 독차지하지 못한다.
	// 남은 데이터는 커널에 있으므로, 알림을 다시 켜면 바로 다시 불린다
	const Int32 recvSize = static_cast<Int32>(::recv(socket_, recvBuffer_, RECV_BUFFER_SIZE, 0));

	if (recvSize == 0)
	{
		Disconnect();
		return;
	}

	if (recvSize < 0 && errno != EAGAIN && errno != EINTR)
	{
		Disconnect();
		return;
	}

	if (recvSize > 0)
		OnRecv(recvBuffer_, recvSize);

	// OnRecv 안에서 접속을 끊었으면 다시 켤 알림이 없다
	if (socket_ == SocketUtils::INVALID_SOCKET_FD)
		return;

	pCore_->Modify(this, EPOLLIN | EPOLLONESHOT);
}
