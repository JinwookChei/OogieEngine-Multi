#pragma once

/*
	벤치마크: 1회당 걸린 시간(ns)을 재서 출력한다.
	최적화가 켜진 Release에서만 의미가 있으므로 Debug에서는 SKIP을 출력한다.
*/
void BenchMallocSingle();    // 스레드 1개: malloc → 1바이트 쓰기 → free
void BenchPoolSingle();      // 스레드 1개: MemoryPool Pop → 1바이트 쓰기 → Push

// 스레드 1, 2, 4, 8개: 모든 스레드가 동시에 할당/해제를 반복할 때의 전체 처리량(백만 회/초)
void BenchMallocMulti();
void BenchPoolMulti();       // 모든 스레드가 MemoryPool 하나를 함께 쓴다
