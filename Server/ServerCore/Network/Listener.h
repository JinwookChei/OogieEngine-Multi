#pragma once
#include <functional>
#include "Types.h"
#include "EpollCore.h"

// 함수 선언에는 이름만 있으면 되므로 NetAddress.h는 .cpp에서 include한다
class NetAddress;

/*
		[Listener]
		포트를 열고 접속을 받는 입구 담당자.
		접속한 유저를 어떻게 할지는 정하지 않는다. 받은 소켓을 onAccept 함수에 넘기기만 한다.

		     접속이 온다 → epoll이 워커를 깨운다 → Dispatch → 줄이 빌 때까지 Accept → 한 명마다 onAccept
*/
class Listener : public EpollObject
{
public:
	Listener() = default;
	virtual ~Listener();

	// 복사하면 같은 소켓을 두 번 닫게 되므로 막는다
	Listener(const Listener&) = delete;
	Listener& operator=(const Listener&) = delete;

	// 포트를 열고 접속을 받기 시작한다
	//   pCore    : 등록할 epoll. 소유하지 않으므로, 이 Listener보다 오래 살아 있어야 한다
	//   port     : 열 포트. 0이면 비어 있는 포트를 커널이 골라 준다
	//   onAccept : 새 유저가 올 때마다 워커 스레드에서 불린다. 받은 소켓을 닫는 책임은 이 함수 쪽에 있다
	//   실패     : 이미 열려 있거나, 다른 프로그램이 쓰고 있는 포트일 때 등. 만들던 소켓은 닫고 돌아온다
	bool Start(EpollCore* pCore, UInt16 port, std::function<void(Int32, const NetAddress&)> onAccept);

	// 접속을 그만 받고 소켓을 닫는다. 열려 있지 않으면 아무 일도 하지 않는다
	void Close();

	virtual Int32 GetFd() const override;

	// 기다리는 접속을 모두 받고, 꺼진 알림을 다시 켠다. EpollCore가 부른다
	virtual void Dispatch(UInt32 events) override;

private:
	// fd가 모자랄 때, 비상용 fd를 잠깐 내주고 한 명을 받아서 바로 끊는다
	//   true  : 한 명을 돌려보냈다
	//   false : 줄이 비었거나, 비상용 fd로도 받지 못했다
	bool RejectOne();

	Int32 listenSocket_ = -1;
	Int32 spareFd_ = -1;                       // 비상용 fd. 평소에는 자리만 차지하고 있다
	EpollCore* pCore_ = nullptr;
	std::function<void(Int32, const NetAddress&)> onAccept_;
};
