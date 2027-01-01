#include "pch.h"
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <cerrno>
#include "EpollCore.h"
#include "SocketUtils.h"

/*
	[ThreadSanitizer에 순서 알려 주기]
	워커 A가 Modify로 알림을 켜면, 그 뒤에 깨어난 워커 B는 A가 한 일을 모두 볼 수 있다. 커널이 epoll의 락으로 순서를 지켜 준다.
	ThreadSanitizer는 EPOLL_CTL_MOD가 지켜 주는 순서를 몰라서, 겹치지 않는데도 데이터 레이스라고 경고한다.
	그래서 검사용 빌드(-fsanitize=thread)에서만 순서를 직접 알려 준다. 다른 빌드에는 들어가지 않는다.
*/
#if defined(__SANITIZE_THREAD__)
#include <sanitizer/tsan_interface.h>
#include <sys/syscall.h>  // SYS_epoll_ctl
#include <unistd.h>       // syscall
#endif

// 한 번에 받을 최대 소식 수. 넘친 소식은 다음 epoll_wait에서 받는다
constexpr Int32 MAX_EVENT_COUNT = 64;

EpollCore::EpollCore()
{
	// EPOLL_CLOEXEC: 다른 프로그램을 실행할 때(exec) epoll이 넘어가지 않게 한다
	epollFd_ = ::epoll_create1(EPOLL_CLOEXEC);

	// epoll이 없으면 서버가 아무 일도 할 수 없다. 시작할 때 한 번 만드는 것이라 바로 멈춘다
	ASSERT_CRASH(epollFd_ != -1);

	// eventfd: 안에 숫자 하나가 있는 알림용 fd. 숫자가 0보다 크면 "읽을 것이 있다"(EPOLLIN)는 소식이 된다
	wakeFd_ = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
	ASSERT_CRASH(wakeFd_ != -1);

	// EpollObject가 아니므로 주소 대신 nullptr을 맡긴다. Dispatch에서 이 값으로 초인종을 구별한다
	epoll_event event = {};
	event.events = EPOLLIN;
	event.data.ptr = nullptr;
	const Int32 result = ::epoll_ctl(epollFd_, EPOLL_CTL_ADD, wakeFd_, &event);
	ASSERT_CRASH(result == 0);
}

EpollCore::~EpollCore()
{
	// eventfd와 epoll도 fd이므로 소켓과 같은 방법으로 닫는다
	SocketUtils::Close(wakeFd_);
	SocketUtils::Close(epollFd_);
}

/*
	[epoll_ctl() 인자] 지켜볼 목록을 바꾸는 함수
	1. epoll 번호
	2. 할 일
	     EPOLL_CTL_ADD = 목록에 넣는다
	     EPOLL_CTL_MOD = 이미 넣은 소켓의 소식 종류를 바꾼다
	     EPOLL_CTL_DEL = 목록에서 뺀다
	3. 대상 소켓 번호
	4. epoll_event
	     events = 알고 싶은 소식
	     data   = 소식이 올 때 그대로 돌려받을 값. 커널은 보관만 한다
	반환값: 성공하면 0, 실패하면 -1이고 이유는 errno에 있다
*/
bool EpollCore::Register(EpollObject* pObject, UInt32 events)
{
	epoll_event event = {};
	event.events = events;
	event.data.ptr = pObject;    // 소식이 왔을 때 누구의 소식인지 바로 알 수 있게 주소를 맡긴다
	return ::epoll_ctl(epollFd_, EPOLL_CTL_ADD, pObject->GetFd(), &event) == 0;
}

bool EpollCore::Modify(EpollObject* pObject, UInt32 events)
{
	// MOD는 맡긴 값(data)까지 통째로 바꾸므로 주소도 다시 넣는다
	epoll_event event = {};
	event.events = events;
	event.data.ptr = pObject;

	// 알림을 켜는 순간 다른 워커가 이 객체를 가져갈 수 있다. 객체에서 읽을 것은 그 전에 읽는다
	const Int32 fd = pObject->GetFd();

#if defined(__SANITIZE_THREAD__)
	// 같은 시스템 콜을 직접 부른다. epoll_ctl 함수로 부르면 ThreadSanitizer가 fd의 사용 기록을 남겨 다시 경고한다
	__tsan_release(pObject);
	return ::syscall(SYS_epoll_ctl, epollFd_, EPOLL_CTL_MOD, fd, &event) == 0;
#else
	return ::epoll_ctl(epollFd_, EPOLL_CTL_MOD, fd, &event) == 0;
#endif
}

bool EpollCore::Unregister(EpollObject* pObject)
{
	// 뺄 때는 epoll_event가 필요 없다
	return ::epoll_ctl(epollFd_, EPOLL_CTL_DEL, pObject->GetFd(), nullptr) == 0;
}

bool EpollCore::Dispatch(Int32 timeoutMs)
{
	// 스레드마다 따로 갖도록 지역 배열로 둔다
	epoll_event events[MAX_EVENT_COUNT];

	const Int32 eventCount = ::epoll_wait(epollFd_, events, MAX_EVENT_COUNT, timeoutMs);
	if(eventCount == -1)
	{
		// 기다리는 중에 시그널이 와서 깬 것(EINTR)은 오류가 아니다
		if(errno != EINTR)
			return false;
	}

	for(Int32 i = 0; i < eventCount; ++i)
	{
		EpollObject* pObject = static_cast<EpollObject*>(events[i].data.ptr);

		// 초인종 소식이다. 깨어나는 것이 목적이라 할 일이 없다. eventfd의 숫자는 읽지 않고 그대로 둔다
		if(pObject == nullptr)
			continue;

#if defined(__SANITIZE_THREAD__)
		__tsan_acquire(pObject);
#endif
		pObject->Dispatch(events[i].events);
	}

	return true;
}

void EpollCore::Stop()
{
	// 먼저 바꿔 두어야, 깨어난 스레드가 IsStopped()에서 바로 true를 본다
	isStopped_ = true;
	::eventfd_write(wakeFd_, 1);
}
