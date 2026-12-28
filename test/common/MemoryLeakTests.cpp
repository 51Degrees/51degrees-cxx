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
 
#include "pch.h"
#include <atomic>
#include <functional>
#include <future>
#include <thread>
#include "Base.hpp"
#include "../../src/common/memory.h"
#include "../../src/common/threading.h"

/**
 * Memory Leak test class used to verify that the Base.cpp memory leak check
 * functionality works as expected.
 */
class MemoryLeak : public Base {
protected:

	/**
	 * Calls the base setup method to enable memory leak checking and memory
	 * allocation checking.
	 */
	void SetUp() {
		// Do nothing. The actuall SetUp is called in a test that verify the
		// memory leak checking logic.
	}

	/**
	 * Call the base teardown method to check
	 * for memory leaks and compare expected and actual memory allocations.
	 */
	void TearDown() {
		// Do nothing. The actuall TearDown is called in a test that verify the
		// memory leak checking logic.
	}
};

/**
 * Make sure the memory is allocated but not freed so the memroy leak can be
 * detected. This test follow how Base.cpp SetUp/TearDown process is done by
 * calling Base::SetUpMemoryCheck() at the start and
 * Base:::PerformanceMemoryCheck() at the end.
 */
TEST_F(MemoryLeak, MemoryLeakNotFreed) {
	Base::SetUpMemoryCheck();
	int *leakMem = (int *)fiftyoneDegreesMalloc(sizeof(int));
#ifdef _DEBUG
	// Memory leak feature mainly rely on Debug build so only perform this check
	// in debug mode.
	if (Base::PerformMemoryCheck() == 0) {
		// Free memory here to make sure the test does not actually leak.
		fiftyoneDegreesFree(leakMem);
		FAIL() << "Failed to detect memory leak.";
	}
#endif
	// Free allocated memory after check to make sure the test does not actually leak
	fiftyoneDegreesFree(leakMem);
}

/**
 * Make sure the memory is all freed so that no memory leak is detected.
 * This test follow how Base.cpp SetUp/TearDown process is done by calling
 * Base::SetUpMemoryCheck() at the start and Base:::PerformanceMemoryCheck()
 * at the end.
 */
TEST_F(MemoryLeak, MemoryLeakFreed) {
	Base::SetUpMemoryCheck();
	int *leakMem = (int *)fiftyoneDegreesMalloc(sizeof(int));
	fiftyoneDegreesFree(leakMem);
#ifdef _DEBUG
	// Memory leak feature mainly rely on Debug build so only perform this check
	// in debug mode.
	if (Base::PerformMemoryCheck() != 0) {
		FAIL() << "Failed to detect determine that all memory has been freed.";
	}
#endif
}

/**
 * Test that the tracking free and aligned free give memory the tracker holds
 * no record of to the standard free, uncounted. The size functions point the
 * allocation functions at the tracker while they load a data set, so another
 * thread can free memory it allocated before then through the tracking free.
 */
TEST_F(MemoryLeak, TrackingFree_UntrackedMemory) {
	void *untracked = fiftyoneDegreesMemoryStandardMalloc(sizeof(int));
	void *untrackedAligned = fiftyoneDegreesMemoryStandardMallocAligned(
		16,
		16);
	ASSERT_NE(nullptr, untracked);
	ASSERT_NE(nullptr, untrackedAligned);
	fiftyoneDegreesSetUpMemoryTracking();
	void *tracked = fiftyoneDegreesMalloc(sizeof(int));
	fiftyoneDegreesFree(untracked);
	fiftyoneDegreesFreeAligned(untrackedAligned);
	EXPECT_EQ(sizeof(int), fiftyoneDegreesMemoryTrackingGetAllocated());
	fiftyoneDegreesFree(tracked);
	EXPECT_EQ((size_t)0, fiftyoneDegreesMemoryTrackingGetAllocated());
	fiftyoneDegreesUnsetMemoryTracking();
}

/**
 * Test that while one thread measures, memory another thread allocates is
 * neither counted nor recorded, memory another thread frees is not taken from
 * the count, and every thread is tracked again once the measurement stops.
 */
TEST_F(MemoryLeak, Measuring_CountsOnlyTheMeasuringThread) {
	if (fiftyoneDegreesThreadingGetIsThreadSafe() == false) {
		return;
	}

	// A block another thread allocates while every thread is tracked.
	fiftyoneDegreesSetUpMemoryTracking();
	void *before = nullptr;
	std::thread([&]() { before = fiftyoneDegreesMalloc(64); }).join();
	ASSERT_NE(nullptr, before);

	fiftyoneDegreesMemoryTrackingStartMeasuring();
	void *mine = fiftyoneDegreesMalloc(16);
	void *during = nullptr;
	std::thread([&]() {
		during = fiftyoneDegreesMalloc(1024);
		fiftyoneDegreesFree(before);
	}).join();
	ASSERT_NE(nullptr, during);
	EXPECT_EQ((size_t)16, fiftyoneDegreesMemoryTrackingGetAllocated());
	EXPECT_EQ((size_t)16, fiftyoneDegreesMemoryTrackingGetMax());
	fiftyoneDegreesFree(mine);
	EXPECT_EQ((size_t)0, fiftyoneDegreesMemoryTrackingGetAllocated());
	fiftyoneDegreesMemoryTrackingStopMeasuring();
	EXPECT_TRUE(fiftyoneDegreesMalloc == fiftyoneDegreesMemoryStandardMalloc);
	EXPECT_TRUE(fiftyoneDegreesFree == fiftyoneDegreesMemoryStandardFree);

	// The block allocated during the measurement left no record to subtract.
	fiftyoneDegreesMemoryTrackingFree(during);
	EXPECT_EQ((size_t)0, fiftyoneDegreesMemoryTrackingGetAllocated());

	// Once the measurement stops, every thread is tracked again.
	fiftyoneDegreesSetUpMemoryTracking();
	void *after = nullptr;
	std::thread([&]() { after = fiftyoneDegreesMalloc(8); }).join();
	EXPECT_EQ((size_t)8, fiftyoneDegreesMemoryTrackingGetAllocated());
	fiftyoneDegreesFree(after);
	EXPECT_EQ((size_t)0, fiftyoneDegreesUnsetMemoryTracking());
}

/**
 * Test that threads which measure at the same time each get what they
 * allocated themselves.
 */
TEST_F(MemoryLeak, Measuring_EachThreadHasItsOwnCount) {
	if (fiftyoneDegreesThreadingGetIsThreadSafe() == false) {
		return;
	}
	const int measurements = 2000;
	std::atomic<int> ready(0);
	std::atomic<int> wrong(0);
	const auto measure = [&](const size_t size) {
		ready++;
		while (ready < 2) {
			std::this_thread::yield();
		}
		for (int i = 0; i < measurements; i++) {
			fiftyoneDegreesMemoryTrackingStartMeasuring();
			void * const first = fiftyoneDegreesMalloc(size);
			std::this_thread::yield();
			void * const second = fiftyoneDegreesMalloc(size);
			fiftyoneDegreesFree(first);
			fiftyoneDegreesFree(second);
			if (fiftyoneDegreesMemoryTrackingGetMax() != size * 2 ||
				fiftyoneDegreesMemoryTrackingGetAllocated() != 0) {
				wrong++;
			}
			fiftyoneDegreesMemoryTrackingStopMeasuring();
		}
	};
	std::thread other(measure, 16);
	measure(1024);
	other.join();
	EXPECT_EQ(0, wrong) << "of " << measurements * 2 << " measurements.";
}

/**
 * Test that while one thread measures, another can read its count, reset it,
 * and stop it, and that the first can then measure again.
 */
TEST_F(MemoryLeak, Measuring_AnotherThreadCanReadResetAndStop) {
	if (fiftyoneDegreesThreadingGetIsThreadSafe() == false) {
		return;
	}
	const auto onAnotherThread = [](const std::function<void()> &run) {
		std::thread(run).join();
	};
	fiftyoneDegreesMemoryTrackingStartMeasuring();
	void * const first = fiftyoneDegreesMalloc(64);
	onAnotherThread([] {
		EXPECT_EQ((size_t)64, fiftyoneDegreesMemoryTrackingGetMax());
		EXPECT_EQ((size_t)64, fiftyoneDegreesMemoryTrackingGetAllocated());
		fiftyoneDegreesMemoryTrackingReset();
		EXPECT_EQ((size_t)0, fiftyoneDegreesMemoryTrackingGetMax());
	});
	EXPECT_EQ((size_t)0, fiftyoneDegreesMemoryTrackingGetMax());

	// Freeing what was counted before the reset takes nothing from the count.
	fiftyoneDegreesFree(first);
	void * const second = fiftyoneDegreesMalloc(16);
	fiftyoneDegreesFree(second);
	EXPECT_EQ((size_t)16, fiftyoneDegreesMemoryTrackingGetMax());
	EXPECT_EQ((size_t)0, fiftyoneDegreesMemoryTrackingGetAllocated());

	onAnotherThread(fiftyoneDegreesMemoryTrackingStopMeasuring);
	EXPECT_TRUE(fiftyoneDegreesMalloc == fiftyoneDegreesMemoryStandardMalloc);
	EXPECT_EQ((size_t)0, fiftyoneDegreesMemoryTrackingGetMax());

	// Nothing is left of the measurement. Tracking counts every thread, and
	// this one can measure again.
	fiftyoneDegreesSetUpMemoryTracking();
	void * const tracked = fiftyoneDegreesMalloc(32);
	onAnotherThread([] {
		EXPECT_EQ((size_t)32, fiftyoneDegreesMemoryTrackingGetAllocated());
	});
	fiftyoneDegreesFree(tracked);
	EXPECT_EQ((size_t)0, fiftyoneDegreesUnsetMemoryTracking());
	fiftyoneDegreesMemoryTrackingStartMeasuring();
	fiftyoneDegreesFree(fiftyoneDegreesMalloc(8));
	EXPECT_EQ((size_t)8, fiftyoneDegreesMemoryTrackingGetMax());
	fiftyoneDegreesMemoryTrackingStopMeasuring();
}

/**
 * Test that when one of two measurements stops, every thread reads the count
 * of the one that's left, and that a thread whose measurement another thread
 * stopped doesn't end a later one.
 */
TEST_F(MemoryLeak, Measuring_TheOneLeftIsReadAndNotEndedByAnEarlierOne) {
	if (fiftyoneDegreesThreadingGetIsThreadSafe() == false) {
		return;
	}
	std::promise<void> started, stop, stopped, finish;
	size_t otherMax = 0, otherAfter = 0;

	fiftyoneDegreesMemoryTrackingStartMeasuring();
	void * const own = fiftyoneDegreesMalloc(100);
	std::thread other([&] {
		fiftyoneDegreesMemoryTrackingStartMeasuring();
		void * const memory = fiftyoneDegreesMalloc(50);
		otherMax = fiftyoneDegreesMemoryTrackingGetMax();
		fiftyoneDegreesFree(memory);
		started.set_value();
		stop.get_future().wait();
		fiftyoneDegreesMemoryTrackingStopMeasuring();
		otherAfter = fiftyoneDegreesMemoryTrackingGetMax();
		stopped.set_value();
		finish.get_future().wait();
		// Ends this test's measurement, then starts one of its own.
		fiftyoneDegreesMemoryTrackingStopMeasuring();
		fiftyoneDegreesMemoryTrackingStartMeasuring();
		fiftyoneDegreesFree(fiftyoneDegreesMalloc(7));
	});
	started.get_future().wait();
	EXPECT_EQ((size_t)100, fiftyoneDegreesMemoryTrackingGetMax());
	stop.set_value();
	stopped.get_future().wait();
	EXPECT_EQ((size_t)50, otherMax);
	EXPECT_EQ((size_t)100, otherAfter);
	std::thread([] {
		EXPECT_EQ((size_t)100, fiftyoneDegreesMemoryTrackingGetMax());
		EXPECT_EQ((size_t)100, fiftyoneDegreesMemoryTrackingGetAllocated());
	}).join();
	fiftyoneDegreesFree(own);
	finish.set_value();
	other.join();

	// This thread's measurement was stopped, so its own stop comes late and
	// leaves the other's. The next stop ends that one.
	fiftyoneDegreesMemoryTrackingStopMeasuring();
	EXPECT_EQ((size_t)7, fiftyoneDegreesMemoryTrackingGetMax());
	EXPECT_FALSE(fiftyoneDegreesMalloc == fiftyoneDegreesMemoryStandardMalloc);
	fiftyoneDegreesMemoryTrackingStopMeasuring();
	EXPECT_TRUE(fiftyoneDegreesMalloc == fiftyoneDegreesMemoryStandardMalloc);
}

/**
 * Test that ending tracking leaves the tracking functions in place while a
 * thread measures, and that they go when it stops.
 */
TEST_F(MemoryLeak, Measuring_GoesOnWhereTrackingEnds) {
	if (fiftyoneDegreesThreadingGetIsThreadSafe() == false) {
		return;
	}
	fiftyoneDegreesMemoryTrackingStartMeasuring();
	std::thread([] {
		fiftyoneDegreesSetUpMemoryTracking();
		fiftyoneDegreesUnsetMemoryTracking();
	}).join();
	fiftyoneDegreesFree(fiftyoneDegreesMalloc(24));
	EXPECT_EQ((size_t)24, fiftyoneDegreesMemoryTrackingGetMax());
	fiftyoneDegreesMemoryTrackingStopMeasuring();
	EXPECT_TRUE(fiftyoneDegreesMalloc == fiftyoneDegreesMemoryStandardMalloc);
}

/**
 * Test class whose set up method returns before taking the memory checkpoint,
 * as one that finds nothing to test with can.
 */
class MemoryLeakNoCheckpoint : public Base {
protected:
	void SetUp() override {
	}
};

/**
 * Test that a test which never took the checkpoint passes the memory check,
 * rather than being compared with a checkpoint it does not have.
 */
TEST_F(MemoryLeakNoCheckpoint, NoCheckpoint_Passes) {
}

// The googletest of the Visual Studio projects has no skip.
#ifdef GTEST_SKIP_

/**
 * Test class whose tests skip themselves after the memory checkpoint.
 */
class MemoryLeakSkip : public Base {
};

/**
 * Test that a test which skips itself after the checkpoint passes the memory
 * check, where googletest holds its record of the skip on the heap.
 */
TEST_F(MemoryLeakSkip, SkippedAfterCheckpoint_Passes) {
	GTEST_SKIP() << "Skipped so that the memory check must pass the test.";
}

/**
 * Test class that skips each test in its set up method, before the memory
 * checkpoint.
 */
class MemoryLeakSkipInSetUp : public Base {
protected:
	void SetUp() override {
		GTEST_SKIP() << "Skipped before the checkpoint, so that the memory "
			"check must pass the test.";
	}
};

/**
 * Test that a test which skips itself before the checkpoint passes the memory
 * check.
 */
TEST_F(MemoryLeakSkipInSetUp, SkippedBeforeCheckpoint_Passes) {
	FAIL() << "The test ran after its set up method skipped it.";
}

#endif
