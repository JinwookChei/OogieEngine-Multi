#include "pch.h"
#include <arpa/inet.h>    // inet_pton, inet_ntop, sockaddr_in, htons
#include "NetAddress.h"

/*
	[바이트 순서를 바꾸는 함수] h = host(우리 CPU), n = network
	     보낼 때 : htonl(IP), htons(포트)
	     받을 때 : ntohl(IP), ntohs(포트)
*/

NetAddress::NetAddress(const sockaddr_in& address)
{
	ip_ = ntohl(address.sin_addr.s_addr);
	port_ = ntohs(address.sin_port);
}

bool NetAddress::Parse(const char* pIp, UInt16 port, NetAddress& outAddress)
{
	// inet_pton: IP 글자를 숫자로 바꾼다. 결과는 네트워크 순서다
	//   반환값  1 : 성공,  0 : IP 모양이 아님,  -1 : 주소 종류가 잘못됨
	in_addr ipAddress = {};
	if (::inet_pton(AF_INET, pIp, &ipAddress) != 1)
		return false;

	outAddress.ip_ = ntohl(ipAddress.s_addr);
	outAddress.port_ = port;
	return true;
}

sockaddr_in NetAddress::ToSockAddr() const
{
	sockaddr_in address = {};
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(ip_);
	address.sin_port = htons(port_);
	return address;
}

String NetAddress::GetIpString() const
{
	in_addr ipAddress = {};
	ipAddress.s_addr = htonl(ip_);

	// inet_ntop: 숫자를 IP 글자로 바꾼다. INET_ADDRSTRLEN(16)은 가장 긴 "255.255.255.255"와 끝의 0까지 들어가는 크기다
	char buffer[INET_ADDRSTRLEN] = {};
	::inet_ntop(AF_INET, &ipAddress, buffer, sizeof(buffer));
	return String(buffer);
}
