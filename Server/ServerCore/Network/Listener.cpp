#include "pch.h"
#include <sys/epoll.h>    // EPOLLIN, EPOLLONESHOT
#include <fcntl.h>        // open
#include <cerrno>
#include <chrono>
#include <thread>
#include "Listener.h"
#include "NetAddress.h"
#include "SocketUtils.h"

// 자리만 차지할 fd를 하나 만든다. /dev/null은 읽고 쓸 것이 없는 빈 파일이다
static Int32 OpenSpareFd()
{
	return ::open("/dev/null", O_RDONLY | O_CLOEXEC);
}

Listener::~Listener()
{
	Close();
}

bool Listener::Start(EpollCore* pCore, UInt16 port, std::function<void(Int32, const NetAddress&)> onAccept)
{
	// 이미 열려 있다
	if (listenSocket_ != SocketUtils::INVALID_SOCKET_FD)
		return false;

	listenSocket_ = SocketUtils::CreateSocket();
	if (listenSocket_ == SocketUtils::INVALID_SOCKET_FD)
		return false;

	pCore_ = pCore;
	onAccept_ = std::move(onAccept);
	spareFd_ = OpenSpareFd();

	// 앞의 것이 실패하면 뒤의 것은 부르지 않는다.
	// 등록하는 순간 다른 워커가 Dispatch를 부를 수 있으므로, 등록은 모든 준비를 마친 뒤 마지막에 한다
	const bool started = spareFd_ != SocketUtils::INVALID_SOCKET_FD
		&& SocketUtils::SetReuseAddress(listenSocket_, true)
		&& SocketUtils::BindAnyAddress(listenSocket_, port)
		&& SocketUtils::Listen(listenSocket_)
		&& pCore_->Register(this, EPOLLIN | EPOLLONESHOT);

	if (started == false)
		Close();

	return started;
}

void Listener::Close()
{
	if (listenSocket_ == SocketUtils::INVALID_SOCKET_FD)
		return;

	// 번호로 등록을 해제하므로, 소켓을 닫기 전에 먼저 해제한다
	pCore_->Unregister(this);
	SocketUtils::Close(listenSocket_);
	SocketUtils::Close(spareFd_);
}

bool Listener::RejectOne()
{
	SocketUtils::Close(spareFd_);

	NetAddress address;
	Int32 clientSocket = SocketUtils::Accept(listenSocket_, address);
	const bool rejected = clientSocket != SocketUtils::INVALID_SOCKET_FD;
	const bool empty = rejected == false && errno == EAGAIN;

	SocketUtils::Close(clientSocket);
	spareFd_ = OpenSpareFd();

	// 내준 자리를 다른 스레드가 먼저 가져갔다. 바로 다시 깨어나 CPU를 낭비하지 않게 잠깐 쉰다
	if (rejected == false && empty == false)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));

	return rejected;
}

Int32 Listener::GetFd() const
{
	return listenSocket_;
}

void Listener::Dispatch(UInt32)
{
	while (true)
	{
		NetAddress address;
		const Int32 clientSocket = SocketUtils::Accept(listenSocket_, address);

		if (clientSocket != SocketUtils::INVALID_SOCKET_FD)
		{
			onAccept_(clientSocket, address);
			continue;
		}

		// 이번 한 번만 실패한 것이므로 다음 접속을 계속 받는다
		//   EINTR        : 시그널 때문에 중간에 돌아왔다
		//   ECONNABORTED : 받기 전에 유저가 접속을 끊었다
		if (errno == EINTR || errno == ECONNABORTED)
			continue;

		// fd가 모자란다 (EMFILE: 우리 프로세스의 한도, ENFILE: 시스템 전체의 한도)
		// 줄에 남겨 두면 epoll이 쉬지 않고 깨우므로, 받아서 바로 끊는다
		if ((errno == EMFILE || errno == ENFILE) && RejectOne())
			continue;

		// EAGAIN : 줄이 비었다. 다 받았다는 뜻이다
		break;
	}

	// 꺼진 알림을 다시 켠다
	pCore_->Modify(this, EPOLLIN | EPOLLONESHOT);
}
