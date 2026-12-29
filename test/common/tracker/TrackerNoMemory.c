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
 * checks that a thread with no memory for a count of its own measures with the
 * shared one.
 */

#include <stdio.h>
#include <stdlib.h>
#include "../../../src/common/memory.h"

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

int main(void) {
	void *memory;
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

	/* The first call to malloc gives the thread its own count. Without one, a
	   thread that measures alone still has its memory counted. */
	failCall(1);
	fiftyoneDegreesMemoryTrackingStartMeasuring();
	failed += check(calls == 1, "Starting did not ask for memory once.");
	failCall(0);
	memory = fiftyoneDegreesMalloc(64);
	failed += check(memory != NULL,
		"An allocation gave no memory after a start with none for its count.");
	failed += check(fiftyoneDegreesMemoryTrackingGetAllocated() == 64,
		"An allocation was not counted after a start with no memory for its "
		"count.");
	fiftyoneDegreesFree(memory);
	failed += check(fiftyoneDegreesMemoryTrackingGetAllocated() == 0,
		"A freed allocation is still counted after a start with no memory for "
		"its count.");
	failed += check(fiftyoneDegreesMemoryTrackingGetMax() == 64,
		"The maximum is wrong after a start with no memory for its count.");
	fiftyoneDegreesMemoryTrackingStopMeasuring();
	failed += check(fiftyoneDegreesMalloc == fiftyoneDegreesMemoryStandardMalloc,
		"Stopping did not put the standard functions back after a start with "
		"no memory for its count.");
	return failed;
}
