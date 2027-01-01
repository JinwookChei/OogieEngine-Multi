// EPOLLONESHOT과 EPOLL_CTL_MOD를 이해하기 위한 예제 (서버 코드와 별개로 혼자 실행된다)
//   빌드와 실행 : g++ Docs/Examples/EpollOneShot.cpp -o /tmp/oneshot && /tmp/oneshot
#include <iostream>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

// 소식이 있는지 0.1초 동안 기다려 본다. 워커 한 명이 깨어나는지 보는 것과 같다
void CheckNews(int epollFd)
{
	epoll_event event;
	int count = epoll_wait(epollFd, &event, 1, 100);

	if (count == 1)
		std::cout << "   -> 워커가 깨어났다" << std::endl;
	else
		std::cout << "   -> 아무도 깨어나지 않았다" << std::endl;
}

void Run(unsigned int events)
{
	// 서로 연결된 소켓 두 개. user가 보내면 server가 받는다
	int sockets[2];
	socketpair(AF_UNIX, SOCK_STREAM, 0, sockets);
	int user = sockets[0];
	int server = sockets[1];
	char buffer[100];

	int epollFd = epoll_create1(0);

	// 1. 등록한다 (Register)
	epoll_event event = {};
	event.events = events;
	epoll_ctl(epollFd, EPOLL_CTL_ADD, server, &event);

	// 2. 유저가 첫 번째 패킷을 보낸다
	std::cout << "1) 물약 구매가 도착" << std::endl;
	send(user, "potion", 6, 0);
	CheckNews(epollFd);

	// 3. 워커 A가 패킷을 읽고 처리하기 시작한다. 아직 끝나지 않았다
	recv(server, buffer, sizeof(buffer), 0);

	// 4. 처리하는 중에 두 번째 패킷이 온다
	std::cout << "2) 처리하는 중에 검 구매가 도착" << std::endl;
	send(user, "sword", 5, 0);
	CheckNews(epollFd);

	// 5. 처리가 끝나서 알림을 다시 켠다 (Modify)
	std::cout << "3) 처리를 끝내고 알림을 다시 켬" << std::endl;
	epoll_ctl(epollFd, EPOLL_CTL_MOD, server, &event);
	CheckNews(epollFd);

	close(epollFd);
	close(user);
	close(server);
}

int main()
{
	std::cout << "[ EPOLLONESHOT 없음 ]" << std::endl;
	Run(EPOLLIN);

	std::cout << std::endl << "[ EPOLLONESHOT 있음 ]" << std::endl;
	Run(EPOLLIN | EPOLLONESHOT);
}
