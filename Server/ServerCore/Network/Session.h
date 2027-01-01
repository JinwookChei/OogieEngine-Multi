#pragma once
#include "Types.h"
#include "EpollCore.h"
#include "NetAddress.h"

/*
		[Session]
		접속한 유저 한 명을 맡는다. 유저가 보낸 데이터를 읽고, 접속이 끊긴 것을 알아차린다.
		데이터로 무엇을 할지는 이 클래스를 상속한 쪽이 OnRecv에서 정한다.

		     데이터가 온다 → epoll이 워커를 깨운다 → Dispatch → recv → OnRecv → 알림 다시 켜기

		EPOLLONESHOT으로 등록하므로 한 유저의 OnRecv는 한 번에 워커 하나만 부른다.
*/
class Session : public EpollObject
{
public:
	Session() = default;
	virtual ~Session();

	// 복사하면 같은 소켓을 두 번 닫게 되므로 막는다
	Session(const Session&) = delete;
	Session& operator=(const Session&) = delete;

	// 유저를 맡고 데이터를 받기 시작한다
	//   pCore  : 등록할 epoll. 소유하지 않으므로, 이 Session보다 오래 살아 있어야 한다
	//   socket : Accept로 받은 소켓. 이제부터 이 Session이 닫는다
	//   실패   : 이미 유저를 맡고 있으면 socket을 건드리지 않는다. 등록에 실패하면 socket을 닫고 돌아온다
	bool Start(EpollCore* pCore, Int32 socket, const NetAddress& address);

	// 접속을 끊는다. 이미 끊겼으면 아무 일도 하지 않는다
	void Disconnect();

	const NetAddress& GetAddress() const { return address_; }

	virtual Int32 GetFd() const override;

	// 온 데이터를 한 번 읽고, 꺼진 알림을 다시 켠다. EpollCore가 부른다
	virtual void Dispatch(UInt32 events) override;

protected:
	// 데이터가 왔을 때 불린다. pData는 이 함수가 끝날 때까지만 쓸 수 있다
	virtual void OnRecv(const BYTE* /*pData*/, Int32 /*size*/) {}

	// 접속이 끊겼을 때 한 번 불린다. 소멸자에서 끊길 때는 자식이 이미 사라졌으므로, 자식의 것은 불리지 않는다
	virtual void OnDisconnected() {}

private:
	static constexpr Int32 RECV_BUFFER_SIZE = 4096;

	Int32 socket_ = -1;
	NetAddress address_;
	EpollCore* pCore_ = nullptr;
	BYTE recvBuffer_[RECV_BUFFER_SIZE];
};
