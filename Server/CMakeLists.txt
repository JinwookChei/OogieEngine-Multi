cmake_minimum_required(VERSION 3.16)
project(OogieEngineServer LANGUAGES CXX)

# 구성(Debug/Release)을 지정하지 않으면 Debug로 빌드한다
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Debug or Release" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)      # VS Code / clangd 자동 완성용

find_package(Threads REQUIRED)

# ---------- ServerCore (정적 라이브러리) ----------
# 새 .cpp를 만들면 아래 목록에 추가한다
add_library(ServerCore STATIC
    ServerCore/Container/LockFreeStack.cpp
    ServerCore/Memory/Allocator/Allocator.cpp
    ServerCore/Core/CoreGlobal.cpp
    ServerCore/Thread/TLS/CoreTLS.cpp
    ServerCore/Lock/DeadLockProfiler.cpp
    ServerCore/Lock/Lock.cpp
    ServerCore/Memory/Memory.cpp
    ServerCore/Memory/Pool/MemoryPool.cpp
    ServerCore/Memory/Pool/MutexMemoryPool.cpp
    ServerCore/Memory/Pool/LockFreeMemoryPool.cpp
    ServerCore/Memory/Pool/ObjectPool.cpp
    ServerCore/Thread/ThreadManager.cpp
    ServerCore/Network/SocketUtils.cpp
    ServerCore/Network/NetAddress.cpp
    ServerCore/Network/EpollCore.cpp
    ServerCore/Network/Listener.cpp
    ServerCore/Network/Session.cpp
    ServerCore/Utility/Types.cpp
)
# PUBLIC: ServerCore를 링크하는 실행 파일에도 같은 설정이 전달된다
# 새 폴더를 만들면 여기에 추가한다. 그래야 #include "Lock.h"처럼 폴더 이름 없이 쓸 수 있다
target_include_directories(ServerCore PUBLIC
    ServerCore/Container
    ServerCore/Core
    ServerCore/Lock
    ServerCore/Memory
    ServerCore/Memory/Allocator
    ServerCore/Memory/Pool
    ServerCore/PCH
    ServerCore/Thread
    ServerCore/Thread/TLS
    ServerCore/Network
    ServerCore/Utility
)
# atomic: 16바이트 CAS(LockFreeStack의 주소 + 순번)를 제공하는 libatomic
target_link_libraries(ServerCore PUBLIC Threads::Threads atomic)
target_compile_options(ServerCore PUBLIC -Wall -Wextra)
# 코드가 쓰는 _DEBUG는 GCC가 정의해 주지 않으므로 Debug 구성에서 직접 정의한다
target_compile_definitions(ServerCore PUBLIC $<$<CONFIG:Debug>:_DEBUG>)

# ---------- 실행 파일 ----------
# pch.h는 프로젝트마다 있다. 자기 폴더가 ServerCore의 폴더보다 먼저 검색되어 자기 pch.h를 쓴다
add_executable(GameServer
    GameServer/GameServer.cpp
    GameServer/Benchmark/Benchmark.cpp
    GameServer/Test/Test.cpp
)
target_include_directories(GameServer PRIVATE
    GameServer/Benchmark
    GameServer/PCH
    GameServer/Test
)
target_link_libraries(GameServer PRIVATE ServerCore)

add_executable(DummyClient DummyClient/DummyClient.cpp)
target_include_directories(DummyClient PRIVATE DummyClient/PCH)
target_link_libraries(DummyClient PRIVATE ServerCore)
