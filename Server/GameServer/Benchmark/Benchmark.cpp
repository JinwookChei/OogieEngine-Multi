#include "pch.h"
#include <algorithm>     // std::sort
#include <chrono>
#include <cstdlib>       // malloc, free
#include <functional>
#include <iostream>
#include <thread>        // yield
#include <vector>
#include "ThreadManager.h"
#include "MemoryPool.h"
#include "Benchmark.h"

// 두 벤치마크가 같은 조건을 쓰도록 한곳에 둔다
static constexpr Int32 DATA_SIZE = 64;               // 사용자가 쓰는 크기
static constexpr Int32 REPEAT_COUNT = 1'000'000;     // 한 번 잴 때 반복하는 횟수
static constexpr Int32 ROUND_COUNT = 11;             // 재는 횟수. 중앙값을 쓰므로 홀수로 둔다

using Clock = std::chrono::steady_clock;

// 시작부터 끝까지 걸린 시간을 반복 횟수로 나눈다 = 1회당 ns. Debug에서는 쓰지 않아 maybe_unused를 붙인다
[[maybe_unused]] static double GetNsPerOp(Clock::time_point begin, Clock::time_point end)
{
	const std::chrono::duration<double, std::nano> elapsed = end - begin;
	return elapsed.count() / REPEAT_COUNT;
}

// 다른 프로그램 때문에 한두 번 튀는 값이 섞이므로 평균 대신 중앙값을 대표로 쓴다
[[maybe_unused]] static void PrintResult(const char* pName, std::vector<double> results)
{
	std::sort(results.begin(), results.end());

	std::cout << "[" << pName << "] 중앙값 " << results[results.size() / 2]
		<< " ns (최소 " << results.front() << ", 최대 " << results.back() << ")" << std::endl;
}

void BenchMallocSingle()
{
#ifdef _DEBUG
	std::cout << "[BenchMallocSingle] SKIP (Release에서만 잰다)" << std::endl;
#else
	std::vector<double> results;

	for (Int32 round = 0; round < ROUND_COUNT; ++round)
	{
		const Clock::time_point begin = Clock::now();

		for (Int32 i = 0; i < REPEAT_COUNT; ++i)
		{
			void* pData = ::malloc(DATA_SIZE);

			// volatile: 컴파일러가 쓰기와 malloc/free를 통째로 지우지 못하게 한다
			*static_cast<volatile Int8*>(pData) = 1;

			::free(pData);
		}

		const Clock::time_point end = Clock::now();
		results.push_back(GetNsPerOp(begin, end));
	}

	PrintResult("BenchMallocSingle", results);
#endif // _DEBUG
}

void BenchPoolSingle([[maybe_unused]] MemoryPoolType type, const char* pName)
{
#ifdef _DEBUG
	std::cout << "[BenchPoolSingle " << pName << "] SKIP (Release에서만 잰다)" << std::endl;
#else
	// 풀의 블록에는 헤더가 앞에 붙는다
	const Int32 blockSize = static_cast<Int32>(sizeof(MemoryHeader)) + DATA_SIZE;
	MemoryPool* pPool = MemoryPool::Create(type, blockSize);

	std::vector<double> results;

	for (Int32 round = 0; round < ROUND_COUNT; ++round)
	{
		const Clock::time_point begin = Clock::now();

		// 맨 처음 Pop만 새로 할당하고, 그 뒤로는 같은 블록을 계속 재사용한다
		for (Int32 i = 0; i < REPEAT_COUNT; ++i)
		{
			void* pData = MemoryHeader::AttachHeader(pPool->Pop(), blockSize);

			*static_cast<volatile Int8*>(pData) = 1;

			pPool->Push(MemoryHeader::DetachHeader(pData));
		}

		const Clock::time_point end = Clock::now();
		results.push_back(GetNsPerOp(begin, end));
	}

	delete pPool;
	PrintResult(pName, results);
#endif // _DEBUG
}

static constexpr Int32 THREAD_COUNTS[] = { 1, 2, 4, 8 };
static constexpr Int32 MULTI_REPEAT_COUNT = 500'000;    // 스레드 하나가 반복하는 횟수
static constexpr Int32 MULTI_ROUND_COUNT = 5;

// 스레드 threadCount개가 work를 동시에 실행하게 하고, 전체 처리량(백만 회/초)을 돌려준다
// work: 할당 → 쓰기 → 해제를 MULTI_REPEAT_COUNT번 반복하는 함수
[[maybe_unused]] static double MeasureThroughput(Int32 threadCount, const std::function<void()>& work)
{
	Atomic<Int32> readyCount = 0;
	Atomic<bool> start = false;

	for (Int32 i = 0; i < threadCount; ++i)
	{
		GThreadManager->Launch([&]()
			{
				// 스레드를 만드는 시간이 섞이지 않도록, 모두 준비된 뒤 한꺼번에 출발한다
				readyCount.fetch_add(1);
				while (start.load() == false)
					std::this_thread::yield();

				work();
			});
	}

	while (readyCount.load() < threadCount)
		std::this_thread::yield();

	const Clock::time_point begin = Clock::now();
	start.store(true);
	GThreadManager->Join();
	const Clock::time_point end = Clock::now();

	const std::chrono::duration<double> elapsed = end - begin;
	const double totalCount = static_cast<double>(threadCount) * MULTI_REPEAT_COUNT;
	return totalCount / elapsed.count() / 1'000'000.0;
}

// 스레드 수마다 여러 번 재서 중앙값을 출력한다
[[maybe_unused]] static void RunMulti(const char* pName, const std::function<void()>& work)
{
	for (Int32 threadCount : THREAD_COUNTS)
	{
		std::vector<double> results;
		for (Int32 round = 0; round < MULTI_ROUND_COUNT; ++round)
			results.push_back(MeasureThroughput(threadCount, work));

		std::sort(results.begin(), results.end());

		std::cout << "[" << pName << "] 스레드 " << threadCount << "개: " << results[results.size() / 2]
			<< " 백만 회/초 (최소 " << results.front() << ", 최대 " << results.back() << ")" << std::endl;
	}
}

void BenchMallocMulti()
{
#ifdef _DEBUG
	std::cout << "[BenchMallocMulti] SKIP (Release에서만 잰다)" << std::endl;
#else
	RunMulti("BenchMallocMulti", []()
		{
			for (Int32 i = 0; i < MULTI_REPEAT_COUNT; ++i)
			{
				void* pData = ::malloc(DATA_SIZE);
				*static_cast<volatile Int8*>(pData) = 1;
				::free(pData);
			}
		});
#endif // _DEBUG
}

void BenchPoolMulti([[maybe_unused]] MemoryPoolType type, const char* pName)
{
#ifdef _DEBUG
	std::cout << "[BenchPoolMulti " << pName << "] SKIP (Release에서만 잰다)" << std::endl;
#else
	const Int32 blockSize = static_cast<Int32>(sizeof(MemoryHeader)) + DATA_SIZE;
	MemoryPool* pPool = MemoryPool::Create(type, blockSize);

	RunMulti(pName, [&]()
		{
			for (Int32 i = 0; i < MULTI_REPEAT_COUNT; ++i)
			{
				void* pData = MemoryHeader::AttachHeader(pPool->Pop(), blockSize);
				*static_cast<volatile Int8*>(pData) = 1;
				pPool->Push(MemoryHeader::DetachHeader(pData));
			}
		});
	delete pPool;
#endif // _DEBUG
}
