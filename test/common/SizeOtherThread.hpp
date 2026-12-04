/* *********************************************************************
 * This Original Work is copyright of 51 Degrees Mobile Experts Limited.
 * Copyright 2026 51 Degrees Mobile Experts Limited, Davidson House,
 * Forbury Square, Reading, Berkshire, United Kingdom RG1 3EU.
 *
 * This Original Work is licensed under the European Union Public Licence
 * (EUPL) v.1.2 and is subject to its terms as set out below.
 *
 * If a copy of the EUPL was not distributed with this file, You can obtain
 * one at https://opensource.org/licenses/EUPL-1.2.
 *
 * The 'Compatible Licences' set out in the Appendix to the EUPL (as may be
 * amended by the European Commission) shall be deemed incompatible for
 * the purposes of the Work and the provisions of the compatibility
 * clause in Article 5 of the EUPL shall not apply.
 *
 * If using the Work as, or as part of, a network application, by
 * including the attribution notice(s) required under Article 5 of the EUPL
 * in the end user terms of the application under an appropriate heading,
 * such notice(s) shall fulfill the requirements of that article.
 * ********************************************************************* */

#ifndef FIFTYONE_DEGREES_TEST_SIZE_OTHER_THREAD_HPP
#define FIFTYONE_DEGREES_TEST_SIZE_OTHER_THREAD_HPP

#include "pch.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <thread>
#ifdef __linux__
#include <sched.h>
#endif
#include "../../src/common/memory.h"
#include "../../src/common/threading.h"

/**
 * Reads the allocation function pointer while the measuring thread stores it,
 * the same way the library reads it to call it.
 */
static inline fiftyoneDegreesMallocFunction readMalloc() {
	return FIFTYONE_DEGREES_ALLOCATOR_READ(
		fiftyoneDegreesMalloc,
		fiftyoneDegreesMallocFunction);
}

/**
 * The longest the other thread may take to answer the measuring thread when
 * both run at the same time on different processors. Answering then takes
 * about a microsecond or less. When the threads share a processor an answer
 * waits for the scheduler to switch threads, which takes much longer.
 */
static const long long otherThreadReplyMicroseconds = 100;

/**
 * Answers the other thread must give in a row before a measurement starts.
 */
static const int otherThreadReplies = 3;

/**
 * The longest each attempt waits for the other thread to answer. After that
 * the size is measured anyway.
 */
static const long long otherThreadWaitMilliseconds = 1000;

/**
 * The most measurements the check makes.
 */
static const int otherThreadMaxMeasurements = 100;

/**
 * Returns the number of processors this process may run on, or 0 if it is
 * not known. On Linux and with MSVC this is the process's affinity, which
 * std::thread::hardware_concurrency() does not take into account.
 */
static inline unsigned int otherThreadProcessors() {
#if defined(__linux__)
	cpu_set_t set;
	if (sched_getaffinity(0, sizeof(set), &set) == 0) {
		return (unsigned int)CPU_COUNT(&set);
	}
#elif defined(_MSC_VER)
	DWORD_PTR process = 0;
	DWORD_PTR systemMask = 0;
	if (GetProcessAffinityMask(GetCurrentProcess(), &process, &systemMask)) {
		unsigned int count = 0;
		for (; process != 0; process &= process - 1) {
			count++;
		}
		return count;
	}
#endif
	return std::thread::hardware_concurrency();
}

/**
 * Checks that a size function counts only the memory its own thread
 * allocates. The size is measured once alone, then again while another
 * thread allocates a block during the measurement and holds it until the
 * measurement has ended. Both sizes must be the same, and once the block is
 * freed the tracker must hold no record of it.
 *
 * The other thread spins and allocates as soon as the allocation functions
 * point at the memory tracker. Its block counts as allocated during the
 * measurement only if the functions still point at the tracker after the
 * allocation, because a measurement points them back before it stops. A
 * measurement can be shorter than the time the scheduler gives a thread, so
 * it starts only once the other thread has answered quickly enough to show
 * it is running on another processor at that moment, or once the wait for
 * an answer has run out. A measurement that still ends before the other
 * thread gets in is repeated. A process that may run on only one processor
 * never runs the two threads at the same time, so there the size is measured
 * without asking, and if no measurement holds the other thread's allocation
 * the check is skipped rather than failed. The check prints the counts it
 * took, as runners differ in how long the two threads take to meet.
 * @param measure calls the size function and returns the size
 */
inline void expectSizeIgnoresOtherThread(
	const std::function<size_t()>& measure) {
	if (fiftyoneDegreesThreadingGetIsThreadSafe() == false) {
		return;
	}
	const size_t blockSize = 1024 * 1024;
	const auto replyTime =
		std::chrono::microseconds(otherThreadReplyMicroseconds);
	const auto waitLimit =
		std::chrono::milliseconds(otherThreadWaitMilliseconds);
	// A single processor never runs the two threads at the same time.
	const bool ask = otherThreadProcessors() != 1;
	std::chrono::steady_clock::duration waited(0);
	std::chrono::steady_clock::duration measuring(0);
	int questions = 0;
	int unanswered = 0;

	// Standard allocation functions until the size function starts, so the
	// other thread can tell when the measurement has begun.
	fiftyoneDegreesUnsetMemoryTracking();
	const size_t alone = measure();
	ASSERT_GT(alone, (size_t)0);

	for (int attempt = 1; attempt <= otherThreadMaxMeasurements; attempt++) {
		void* block = nullptr;
		bool during = false;
		std::atomic<bool> spinning(false);
		std::atomic<bool> measured(false);
		std::atomic<int> question(0);
		std::atomic<int> answer(0);
		std::thread other([&]() {
			// Allocating and freeing a block of the same size first lets
			// allocators that can keep it ready do so, which shortens the
			// slowest of the allocations that have to fit in the measurement.
			fiftyoneDegreesMemoryStandardFree(
				fiftyoneDegreesMemoryStandardMalloc(blockSize));
			spinning = true;
			fiftyoneDegreesMallocFunction allocate = readMalloc();
			while (allocate != fiftyoneDegreesMemoryTrackingMalloc &&
				measured == false) {
				answer = question.load();
				allocate = readMalloc();
			}
			if (allocate == fiftyoneDegreesMemoryTrackingMalloc) {
				// Allocates as the library does, through the allocation
				// function's own name, so the test covers that read.
				block = fiftyoneDegreesMalloc(blockSize);
				during = readMalloc() == fiftyoneDegreesMemoryTrackingMalloc;
			}
		});
		while (spinning == false) {
			std::this_thread::yield();
		}

		// Measures once the other thread has answered in time, as it can
		// only do so while it runs on another processor. After a late answer
		// the processor is given up so the scheduler can move a thread. The
		// time is read again once the answer is in, so an answer seen late
		// because this thread was switched out does not count.
		bool running = false;
		int asked = 0;
		const auto waitStart = std::chrono::steady_clock::now();
		while (ask && running == false &&
			std::chrono::steady_clock::now() - waitStart < waitLimit) {
			running = true;
			for (int i = 0; i < otherThreadReplies && running; i++) {
				question = ++asked;
				const auto askedAt = std::chrono::steady_clock::now();
				while (answer != asked && running) {
					running =
						std::chrono::steady_clock::now() - askedAt < replyTime;
				}
				running = running &&
					std::chrono::steady_clock::now() - askedAt < replyTime;
			}
			if (running == false) {
				std::this_thread::yield();
			}
		}
		const auto measureStart = std::chrono::steady_clock::now();
		waited += measureStart - waitStart;
		questions += asked;
		if (running == false) {
			unanswered++;
		}
		const size_t withOther = measure();
		measuring += std::chrono::steady_clock::now() - measureStart;
		measured = true;
		other.join();

		if (during) {
			printf("The other thread allocated during measurement %d. "
				"Questions %d, unanswered measurements %d, waited %lld us, "
				"measured %lld us.\n",
				attempt,
				questions,
				unanswered,
				(long long)std::chrono::duration_cast<
					std::chrono::microseconds>(waited).count(),
				(long long)std::chrono::duration_cast<
					std::chrono::microseconds>(measuring).count());
			EXPECT_EQ(alone, withOther) <<
				"The size counted memory another thread allocated.";

			// The block was allocated while the size was measured and is
			// freed after it, so the tracker must have no record of it to
			// subtract.
			fiftyoneDegreesMemoryTrackingReset();
			fiftyoneDegreesMemoryTrackingFree(block);
			EXPECT_EQ((size_t)0, fiftyoneDegreesMemoryTrackingGetAllocated())
				<< "The tracker kept a record of memory another thread "
				"allocated while the size was measured.";
			return;
		}

		// The measurement ended before the other thread allocated, or while
		// it did. Free the block either way and measure again.
		if (block != nullptr) {
			fiftyoneDegreesMemoryTrackingFree(block);
		}
		fiftyoneDegreesMemoryTrackingReset();
	}
	if (ask == false) {
		// On one processor the other thread can only get in when the
		// scheduler switches threads inside a measurement, which may not
		// happen in any of them.
		GTEST_SKIP() << "This process may run on only one processor, so the "
			"other thread's allocation was in none of " <<
			otherThreadMaxMeasurements << " measurements. Measured " <<
			std::chrono::duration_cast<std::chrono::microseconds>(
				measuring).count() << " us.";
	}
	FAIL() << "None of " << otherThreadMaxMeasurements << " measurements "
		"held the other thread's allocation. Questions " << questions <<
		", unanswered measurements " << unanswered << ", waited " <<
		std::chrono::duration_cast<std::chrono::microseconds>(
			waited).count() << " us, measured " <<
		std::chrono::duration_cast<std::chrono::microseconds>(
			measuring).count() << " us.";
}

#endif
