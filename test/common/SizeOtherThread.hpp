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
#include <functional>
#include <thread>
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
 * The size of the block the other thread allocates.
 */
static const size_t otherThreadBlockSize = 1024 * 1024;

/**
 * The block the other thread allocated, and whether the allocation functions
 * pointed at the memory tracker when it did.
 */
static void* otherThreadBlock = nullptr;
static bool otherThreadTracked = false;

/**
 * How many measurements have started.
 */
static int otherThreadMeasurements = 0;

/**
 * Called by the measuring thread once a measurement has started. Has another
 * thread allocate a block, and waits for it, so the block is always allocated
 * during the measurement, however the host schedules the two threads.
 */
static void FIFTYONE_DEGREES_CALL_CONV allocateOnOtherThread() {
	otherThreadMeasurements++;
	if (otherThreadBlock != nullptr) {
		return;
	}
	std::thread other([]() {
		otherThreadTracked =
			readMalloc() == fiftyoneDegreesMemoryTrackingMalloc;
		// Allocates as the library does, through the allocation function's own
		// name, so the test covers that read.
		otherThreadBlock = fiftyoneDegreesMalloc(otherThreadBlockSize);
	});
	other.join();
}

/**
 * Checks that a size function counts only the memory its own thread
 * allocates. The size is measured once alone, then again while another
 * thread allocates a block during the measurement and holds it until the
 * measurement has ended. Both sizes must be the same, and once the block is
 * freed the tracker must hold no record of it.
 * @param measure calls the size function and returns the size
 */
inline void expectSizeIgnoresOtherThread(
	const std::function<size_t()>& measure) {
	if (fiftyoneDegreesThreadingGetIsThreadSafe() == false) {
		return;
	}

	// Standard allocation functions until the size function starts, so the
	// block is tracked only if the measurement has begun.
	fiftyoneDegreesUnsetMemoryTracking();
	const size_t alone = measure();
	ASSERT_GT(alone, (size_t)0);

	otherThreadBlock = nullptr;
	otherThreadTracked = false;
	otherThreadMeasurements = 0;
	fiftyoneDegreesMemoryTrackingMeasuringStarted = allocateOnOtherThread;
	const size_t withOther = measure();
	fiftyoneDegreesMemoryTrackingMeasuringStarted = nullptr;

	EXPECT_EQ(1, otherThreadMeasurements) <<
		"The size function should measure once.";
	ASSERT_NE(nullptr, otherThreadBlock) <<
		"The other thread allocated nothing.";
	EXPECT_TRUE(otherThreadTracked) <<
		"The other thread's block did not go through the tracker.";
	EXPECT_EQ(alone, withOther) <<
		"The size counted memory another thread allocated.";

	// The block was allocated while the size was measured and is freed after
	// it, so the tracker must have no record of it to subtract.
	fiftyoneDegreesMemoryTrackingReset();
	fiftyoneDegreesMemoryTrackingFree(otherThreadBlock);
	otherThreadBlock = nullptr;
	EXPECT_EQ((size_t)0, fiftyoneDegreesMemoryTrackingGetAllocated())
		<< "The tracker kept a record of memory another thread allocated "
		"while the size was measured.";
}

#endif
