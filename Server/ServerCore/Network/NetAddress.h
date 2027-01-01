#pragma once
#include "Types.h"
#include "Container.h"

// 함수 선언에는 이름만 있으면 되므로 <netinet/in.h>는 .cpp에서 include한다
struct sockaddr_in;

/*
		[NetAddress]
		IP와 포트를 하나로 묶은 주소 (IPv4).
		멤버는 우리 CPU의 바이트 순서로 갖고, 커널 구조체(sockaddr_in)와 바꿀 때만 순서를 바꾼다.
		그래서 이 클래스를 쓰는 쪽은 바이트 순서를 신경 쓰지 않아도 된다.
*/
class NetAddress
{
public:
	// 글자("127.0.0.1")와 포트로 주소를 만든다
	//   성공 : outAddress에 담고 true
	//   실패 : IP 모양이 아니면 false. outAddress는 바꾸지 않는다
	static bool Parse(const char* pIp, UInt16 port, NetAddress& outAddress);

	NetAddress() = default;                     // 0.0.0.0:0
	NetAddress(const sockaddr_in& address);     // 커널에서 받은 주소로 만든다

	sockaddr_in ToSockAddr() const;             // 커널에 넘길 주소로 바꾼다

	UInt16 GetPort() const { return port_; }
	String GetIpString() const;                 // "127.0.0.1" 모양의 글자

private:
	UInt32 ip_ = 0;      // 우리 CPU 순서
	UInt16 port_ = 0;    // 우리 CPU 순서
};
