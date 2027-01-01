/* *********************************************************************
 * This Original Work is copyright of 51 Degrees Mobile Experts Limited.
 * Copyright 2027 51 Degrees Mobile Experts Limited, Davidson House,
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
 * Checks that memory is counted only in the measurement or tracking that was
 * on when its allocation started, and is only taken from that count. The
 * program is linked with --wrap=malloc, so each call to malloc from the
 * library comes here, and one thread can be held inside the tracking malloc
 * until another has ended the measurement.
 */

#include <stdio.h>
#include <stdlib.h>
#include "../../../src/common/memory.h"
#include "../../../src/common/threading.h"

void *__real_malloc(size_t size);
void *__wrap_malloc(size_t size);

#ifndef FIFTYONE_DEGREES_NO_THREADING

#define LATE_SIZE 4096

/* Held by the main thread for as long as the late thread waits. */
static fiftyoneDegreesMutex hold;

/* Set by the late thread once it's inside malloc. */
static fiftyoneDegreesSignal *inside;

static void *late = NULL;

void *__wrap_malloc(size_t size) {
	if (size == LATE_SIZE) {
		FIFTYONE_DEGREES_SIGNAL_SET(inside);
		FIFTYONE_DEGREES_MUTEX_LOCK(&hold);
		FIFTYONE_DEGREES_MUTEX_UNLOCK(&hold);
	}
	return __real_malloc(size);
}

static void *allocateLate(void *unused) {
	(void)unused;
	late = fiftyoneDegreesMalloc(LATE_SIZE);
	return NULL;
}

#else

void *__wrap_malloc(size_t size) {
	return __real_malloc(size);
}

#endif

static int check(size_t expected, size_t actual, const char *message) {
	if (expected != actual) {
		fprintf(stderr, "%s Expected %zu and got %zu.\n",
			message, expected, actual);
		return 1;
	}
	return 0;
}

int main(void) {
	void *memory;
	int failed = 0;

	/* Tracking needs nothing set up first, as in a build that tracks from the
	   start. */
	memory = fiftyoneDegreesMemoryTrackingMalloc(64);
	failed += check(64, fiftyoneDegreesMemoryTrackingGetAllocated(),
		"The first allocation was not counted.");
	fiftyoneDegreesMemoryTrackingFree(memory);
	failed += check(0, fiftyoneDegreesMemoryTrackingGetAllocated(),
		"The first allocation is still counted.");

#ifndef FIFTYONE_DEGREES_NO_THREADING
	{
		FIFTYONE_DEGREES_THREAD thread;
		FIFTYONE_DEGREES_MUTEX_CREATE(hold);
		FIFTYONE_DEGREES_SIGNAL_CREATE(inside);
		/* A signal is set when it's created, so this clears it. */
		FIFTYONE_DEGREES_SIGNAL_WAIT(inside);
		FIFTYONE_DEGREES_MUTEX_LOCK(&hold);

		/* The other thread is inside the tracking malloc as the measurement
		   stops, and as every thread is tracked. */
		fiftyoneDegreesMemoryTrackingStartMeasuring();
		FIFTYONE_DEGREES_THREAD_CREATE(thread, allocateLate, NULL);
		FIFTYONE_DEGREES_SIGNAL_WAIT(inside);
		fiftyoneDegreesMemoryTrackingStopMeasuring();
		fiftyoneDegreesSetUpMemoryTracking();
		FIFTYONE_DEGREES_MUTEX_UNLOCK(&hold);
		FIFTYONE_DEGREES_THREAD_JOIN(thread);
		failed += check(0, fiftyoneDegreesMemoryTrackingGetAllocated(),
			"Memory from before the tracking started was counted.");
		fiftyoneDegreesFree(late);
		failed += check(0, fiftyoneDegreesMemoryTrackingGetAllocated(),
			"Memory that wasn't counted was taken from the count.");
		fiftyoneDegreesUnsetMemoryTracking();
		FIFTYONE_DEGREES_SIGNAL_CLOSE(inside);
		FIFTYONE_DEGREES_MUTEX_CLOSE(hold);
	}
#endif

	/* Memory one measurement counts is freed in the next. */
	fiftyoneDegreesMemoryTrackingStartMeasuring();
	memory = fiftyoneDegreesMalloc(64);
	failed += check(64, fiftyoneDegreesMemoryTrackingGetAllocated(),
		"An allocation was not counted.");
	fiftyoneDegreesMemoryTrackingStopMeasuring();
	fiftyoneDegreesMemoryTrackingStartMeasuring();
	fiftyoneDegreesFree(memory);
	failed += check(0, fiftyoneDegreesMemoryTrackingGetAllocated(),
		"Memory from another measurement was taken from the count.");
	fiftyoneDegreesMemoryTrackingStopMeasuring();
	return failed;
}
