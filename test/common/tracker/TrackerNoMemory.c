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

/*
 * Checks that an allocation the memory tracker has no memory to record gives
 * no memory, as the size functions expect, rather than ending the program.
 * The program is linked with --wrap=malloc, so each call to malloc from the
 * library comes here, and one of them can be made to give no memory. It also
 * checks that a thread with no memory for a count of its own starts no
 * measurement, and leaves the one another thread has running as it was.
 */

#include <stdio.h>
#include <stdlib.h>
#include "../../../src/common/memory.h"
#include "../../../src/common/threading.h"

void *__real_malloc(size_t size);
void *__wrap_malloc(size_t size);

/* The call to malloc, counted from the last call to failCall, that gives no
   memory. 0 for none. */
static int failAt = 0;
static int calls = 0;

void *__wrap_malloc(size_t size) {
	if (failAt > 0 && ++calls == failAt) {
		return NULL;
	}
	return __real_malloc(size);
}

static void failCall(int call) {
	calls = 0;
	failAt = call;
}

static int check(int passed, const char *message) {
	if (passed == 0) {
		fprintf(stderr, "%s\n", message);
		return 1;
	}
	return 0;
}

#ifndef FIFTYONE_DEGREES_NO_THREADING

/* What the other thread's start returned. */
static bool otherStarted = true;

/* Starts a measurement with no memory for its count, and stops as a caller
   that doesn't check the start would. The main thread waits for this one, so
   only one of them uses the counter of calls at a time. */
static void *startWithNoMemory(void *unused) {
	(void)unused;
	failCall(1);
	otherStarted = fiftyoneDegreesMemoryTrackingStartMeasuring();
	failCall(0);
	fiftyoneDegreesMemoryTrackingStopMeasuring();
	return NULL;
}

#endif

int main(void) {
	void *memory;
	bool started;
	int failed = 0;

	fiftyoneDegreesMemoryTrackingStartMeasuring();

	/* The first call to malloc gives the memory and the second the record. */
	failCall(2);
	memory = fiftyoneDegreesMalloc(64);
	failCall(0);
	failed += check(memory == NULL,
		"An allocation with no memory for its record gave memory.");
	failed += check(fiftyoneDegreesMemoryTrackingGetAllocated() == 0,
		"An allocation with no memory for its record was counted.");
	failed += check(fiftyoneDegreesMemoryTrackingGetMax() == 0,
		"An allocation with no memory for its record changed the maximum.");
	fiftyoneDegreesFree(memory);

	/* Aligned memory does not come from malloc here, so the first call to
	   malloc is the record. */
	failCall(1);
	memory = fiftyoneDegreesMallocAligned(16, 64);
	failCall(0);
	failed += check(memory == NULL,
		"An aligned allocation with no memory for its record gave memory.");
	failed += check(fiftyoneDegreesMemoryTrackingGetAllocated() == 0,
		"An aligned allocation with no memory for its record was counted.");
	failed += check(fiftyoneDegreesMemoryTrackingGetMax() == 0,
		"An aligned allocation with no memory for its record changed the "
		"maximum.");
	fiftyoneDegreesFreeAligned(memory);

	/* With memory for the record, the next allocation is counted and freed. */
	memory = fiftyoneDegreesMalloc(64);
	failed += check(memory != NULL, "An allocation gave no memory.");
	failed += check(fiftyoneDegreesMemoryTrackingGetAllocated() == 64,
		"An allocation was not counted.");
	fiftyoneDegreesFree(memory);
	failed += check(fiftyoneDegreesMemoryTrackingGetAllocated() == 0,
		"A freed allocation is still counted.");

	fiftyoneDegreesMemoryTrackingStopMeasuring();

	/* The first call to malloc gives the thread its own count. Without one,
	   nothing starts, and the standard functions stay in use. */
	failCall(1);
	started = fiftyoneDegreesMemoryTrackingStartMeasuring();
	failed += check(calls == 1, "Starting did not ask for memory once.");
	failCall(0);
	failed += check(started == false,
		"A start with no memory for its count did not fail.");
	failed += check(fiftyoneDegreesMalloc == fiftyoneDegreesMemoryStandardMalloc,
		"A start with no memory for its count changed the allocation "
		"functions.");
	memory = fiftyoneDegreesMalloc(64);
	failed += check(memory != NULL,
		"An allocation gave no memory after a start with none for its count.");
	failed += check(fiftyoneDegreesMemoryTrackingGetAllocated() == 0,
		"An allocation was counted after a start with no memory for its "
		"count.");
	fiftyoneDegreesFree(memory);
	fiftyoneDegreesMemoryTrackingStopMeasuring();
	failed += check(fiftyoneDegreesMalloc == fiftyoneDegreesMemoryStandardMalloc,
		"Stopping changed the allocation functions after a start with no "
		"memory for its count.");

	/* With memory again, the same thread measures. */
	started = fiftyoneDegreesMemoryTrackingStartMeasuring();
	failed += check(started, "A start with memory for its count failed.");
	fiftyoneDegreesMemoryTrackingStopMeasuring();

#ifndef FIFTYONE_DEGREES_NO_THREADING
	{
		/* Another thread with no memory for its count leaves this thread's
		   measurement running, with what it has counted. */
		FIFTYONE_DEGREES_THREAD thread;
		started = fiftyoneDegreesMemoryTrackingStartMeasuring();
		failed += check(started, "A start with memory for its count failed.");
		memory = fiftyoneDegreesMalloc(64);
		FIFTYONE_DEGREES_THREAD_CREATE(thread, startWithNoMemory, NULL);
		FIFTYONE_DEGREES_THREAD_JOIN(thread);
		failed += check(otherStarted == false,
			"Another thread's start with no memory for its count did not "
			"fail.");
		failed += check(
			fiftyoneDegreesMalloc == fiftyoneDegreesMemoryTrackingMalloc,
			"Another thread's failed start ended the tracking.");
		failed += check(fiftyoneDegreesMemoryTrackingGetAllocated() == 64,
			"Another thread's failed start changed this thread's count.");
		fiftyoneDegreesFree(memory);
		failed += check(fiftyoneDegreesMemoryTrackingGetAllocated() == 0,
			"A freed allocation is still counted after another thread's "
			"failed start.");
		failed += check(fiftyoneDegreesMemoryTrackingGetMax() == 64,
			"The maximum is wrong after another thread's failed start.");
		fiftyoneDegreesMemoryTrackingStopMeasuring();
	}
#endif
	return failed;
}
