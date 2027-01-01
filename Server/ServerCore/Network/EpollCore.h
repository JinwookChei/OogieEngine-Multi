#pragma once
#include "Types.h"

/*
		[EpollObject]
		epoll에 등록할 수 있는 것의 부모 클래스. Listener와 Session이 상속한다.
		EpollCore는 이 두 함수만 알면 되므로, 상대가 Listener인지 Session인지 몰라도 된다.
*/
class EpollObject
{
public:
	virtual ~EpollObject() = default;

	virtual Int32 GetFd() const = 0;               // epoll이 지켜볼 소켓 번호
	virtual void Dispatch(UInt32 events) = 0;      // 소식이 왔을 때 할 일. events에 소식의 종류(EPOLLIN 등)가 들어 있다
};

/*
		[EpollCore]
		epoll 하나를 만들고 닫는다. 지켜볼 소켓을 등록하고, 소식이 오면 그 객체에 전달한다.
		epoll도 소켓처럼 커널이 주는 번호(fd)로 다룬다.

		워커 스레드는 IsStopped()가 true가 될 때까지 Dispatch를 반복한다.
		서버를 끌 때 Stop()을 부르면 잠든 워커가 모두 깨어나서 반복을 끝낸다.
*/
class EpollCore
{
public:
	EpollCore();
	~EpollCore();

	// 복사하면 같은 epoll을 두 번 닫게 되므로 막는다
	EpollCore(const EpollCore&) = delete;
	EpollCore& operator=(const EpollCore&) = delete;

	// pObject의 소켓을 지켜보기 시작한다
	//   events : 알고 싶은 소식 (EPOLLIN = 읽을 것이 있다, EPOLLOUT = 보낼 수 있다)
	//   실패   : 이미 등록한 소켓이거나, 닫힌 소켓일 때 등
	// events에 EPOLLONESHOT을 함께 넣으면 소식을 한 번만 알려 주고 그 소켓의 알림을 끈다.
	// 그래서 워커가 여러 개여도 한 소켓은 한 번에 워커 하나만 처리한다
	bool Register(EpollObject* pObject, UInt32 events);

	// 등록한 소켓의 소식 종류를 바꾸고, EPOLLONESHOT으로 꺼진 알림을 다시 켠다
	// 소식을 다 처리한 뒤 마지막에 부른다. 부르지 않으면 그 소켓의 소식은 더 이상 오지 않는다
	//   실패 : 등록하지 않은 소켓이거나, 닫힌 소켓일 때 등
	bool Modify(EpollObject* pObject, UInt32 events);

	// pObject의 소켓을 그만 지켜본다. 소켓을 닫지는 않는다
	//   실패 : 등록하지 않은 소켓이거나, 닫힌 소켓일 때 등
	bool Unregister(EpollObject* pObject);

	// 소식이 올 때까지 기다렸다가, 소식이 온 객체의 Dispatch를 부른다. 여러 스레드가 함께 불러도 된다
	//   timeoutMs : 최대 기다릴 시간(밀리초). -1이면 소식이 올 때까지, 0이면 기다리지 않는다
	//   반환값    : epoll 자체가 고장 났을 때만 false. 시간이 다 된 것은 오류가 아니다
	bool Dispatch(Int32 timeoutMs);

	// 종료를 알리고, Dispatch에서 잠든 스레드를 모두 깨운다
	void Stop();
	bool IsStopped() const { return isStopped_; }

private:
	Int32 epollFd_ = -1;
	Int32 wakeFd_ = -1;                  // 잠든 스레드를 깨우는 초인종 (eventfd)
	Atomic<bool> isStopped_ = false;
};
