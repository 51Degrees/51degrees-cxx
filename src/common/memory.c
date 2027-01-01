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

#include "memory.h"
#include "fiftyone.h"

#ifndef FIFTYONE_DEGREES_MEMORY_TRACKER_SHARDS
#ifndef FIFTYONE_DEGREES_NO_THREADING
#define FIFTYONE_DEGREES_MEMORY_TRACKER_SHARDS 20
#else
#define FIFTYONE_DEGREES_MEMORY_TRACKER_SHARDS 1
#endif
#else 
#endif

static int shardDivider = sizeof(void*) * 3;

/*
 * The tracker's state is set up once, by the first thread to need it, and is
 * never torn down, because a thread that read a tracking function before the
 * allocation functions were pointed back can still call it at any time.
 */
#define SETUP_NONE 0 /* Not set up */
#define SETUP_RUNNING 1 /* One thread is setting up */
#define SETUP_DONE 2 /* Set up, and stays so */

#ifndef FIFTYONE_DEGREES_NO_THREADING

/*
 * Threads read the set up flag while another thread sets it, so every access
 * is atomic. Reading SETUP_DONE also makes the set up visible, as acquire
 * order there pairs with the interlocked exchange that stores it, which is a
 * full barrier. Visual Studio reads with an interlocked exchange that changes
 * nothing, which is a full barrier on every processor.
 */
static long setUp = SETUP_NONE;
#ifdef _MSC_VER
#define SETUP_READ() INTERLOCK_EXCHANGE(setUp, SETUP_NONE, SETUP_NONE)
#else
#define SETUP_READ() __atomic_load_n(&setUp, __ATOMIC_ACQUIRE)
#endif
#define SETUP_CLAIM() \
	(INTERLOCK_EXCHANGE(setUp, SETUP_RUNNING, SETUP_NONE) == SETUP_NONE)
#define SETUP_FINISH() INTERLOCK_EXCHANGE(setUp, SETUP_DONE, SETUP_RUNNING)

/*
 * Stores an allocation function pointer in one atomic access with release
 * order, so a thread that reads the new pointer with
 * FIFTYONE_DEGREES_ALLOCATOR_READ also sees what this thread did before,
 * such as starting a measurement. Visual Studio stores an aligned pointer
 * sized volatile in one access, after a full barrier.
 */
#ifdef _MSC_VER
#define ALLOCATOR_WRITE(v, t, n) \
	(MemoryBarrier(), *(t volatile*)&(v) = (n))
#else
#define ALLOCATOR_WRITE(v, t, n) __atomic_store_n(&(v), (n), __ATOMIC_RELEASE)
#endif

#define STATE_LOCK() FIFTYONE_DEGREES_MUTEX_LOCK(&state.lock)
#define STATE_UNLOCK() FIFTYONE_DEGREES_MUTEX_UNLOCK(&state.lock)
#define SHARD_LOCK(s) FIFTYONE_DEGREES_MUTEX_LOCK(&state.locks[s])
#define SHARD_UNLOCK(s) FIFTYONE_DEGREES_MUTEX_UNLOCK(&state.locks[s])

/* A static variable each thread has its own copy of. */
#ifdef _MSC_VER
#define THREAD_LOCAL static __declspec(thread)
#else
#define THREAD_LOCAL static __thread
#endif

#else

static long setUp = SETUP_NONE;
#define SETUP_READ() setUp
#define SETUP_CLAIM() (setUp == SETUP_NONE ? (setUp = SETUP_RUNNING, true) : false)
#define SETUP_FINISH() (setUp = SETUP_DONE)
#define ALLOCATOR_WRITE(v, t, n) ((v) = (n))
#define STATE_LOCK()
#define STATE_UNLOCK()
#define SHARD_LOCK(s)
#define SHARD_UNLOCK(s)
#define THREAD_LOCAL static

#endif

#define WRITE_TRACKING_FUNCTIONS() \
	ALLOCATOR_WRITE( \
		fiftyoneDegreesMalloc, \
		fiftyoneDegreesMallocFunction, \
		fiftyoneDegreesMemoryTrackingMalloc); \
	ALLOCATOR_WRITE( \
		fiftyoneDegreesMallocAligned, \
		fiftyoneDegreesMallocAlignedFunction, \
		fiftyoneDegreesMemoryTrackingMallocAligned); \
	ALLOCATOR_WRITE( \
		fiftyoneDegreesFree, \
		fiftyoneDegreesFreeFunction, \
		fiftyoneDegreesMemoryTrackingFree); \
	ALLOCATOR_WRITE( \
		fiftyoneDegreesFreeAligned, \
		fiftyoneDegreesFreeFunction, \
		fiftyoneDegreesMemoryTrackingFreeAligned)

#define WRITE_STANDARD_FUNCTIONS() \
	ALLOCATOR_WRITE( \
		fiftyoneDegreesMalloc, \
		fiftyoneDegreesMallocFunction, \
		fiftyoneDegreesMemoryStandardMalloc); \
	ALLOCATOR_WRITE( \
		fiftyoneDegreesMallocAligned, \
		fiftyoneDegreesMallocAlignedFunction, \
		fiftyoneDegreesMemoryStandardMallocAligned); \
	ALLOCATOR_WRITE( \
		fiftyoneDegreesFree, \
		fiftyoneDegreesFreeFunction, \
		fiftyoneDegreesMemoryStandardFree); \
	ALLOCATOR_WRITE( \
		fiftyoneDegreesFreeAligned, \
		fiftyoneDegreesFreeFunction, \
		fiftyoneDegreesMemoryStandardFreeAligned)

typedef struct memory_allocation_t {
	fiftyoneDegreesTreeNode tree; /* Tree node data structure */
	size_t size; /* The amount of memory allocated at pointer */
	uint64_t count; /* The id of the count the memory was added to */
} allocation;

/**
 * A count of the memory allocated. One is shared by every thread, and a thread
 * that measures has its own. The id is new each time the count starts again,
 * so memory is only ever taken from the count it was added to.
 */
typedef struct memory_count_t {
	uint64_t id; /* 0 until the count starts */
	size_t allocated;
	size_t max;
} memoryCount;

/**
 * The measurement of one thread. They are in a list and not in the threads, so
 * any thread can read a count that's left, or stop it.
 */
typedef struct memory_measurement_t {
	uint64_t id; /* The same until the measurement stops */
	memoryCount count; /* What the thread has counted */
	struct memory_measurement_t *next; /* The next in the list, or NULL */
} measurement;

typedef struct memory_allocation_tree_t {
	fiftyoneDegreesTreeRoot roots[FIFTYONE_DEGREES_MEMORY_TRACKER_SHARDS];
#ifndef FIFTYONE_DEGREES_NO_THREADING
	fiftyoneDegreesMutex locks[FIFTYONE_DEGREES_MEMORY_TRACKER_SHARDS];
	fiftyoneDegreesMutex lock;
#endif
	measurement *measurements; /* One for each thread that measures */
	uint64_t lastId; /* The last id given to a count or a measurement */
	memoryCount shared; /* The count for every thread, while none measures */
} allocationTree;

static allocationTree state;

/* The id of the measurement this thread started and hasn't stopped, or 0. */
THREAD_LOCAL uint64_t threadMeasurement = 0;

bool fiftyoneDegreesMemoryAdvance(
	fiftyoneDegreesMemoryReader *reader,
	size_t advanceBy) {
	if (reader == NULL || reader->current == NULL) {
		return false;
	}
	if (reader->current > reader->lastByte ||
		advanceBy > (size_t)(reader->lastByte - reader->current)) {
		return false;
	}
	reader->current += advanceBy;
	return true;
}

void* fiftyoneDegreesMemoryStandardMalloc(size_t size) {
	return malloc(size);
}

void* fiftyoneDegreesMemoryStandardMallocAligned(int alignment, size_t size) {
	size += size % alignment;
#if defined( _MSC_VER) || defined(__MINGW32__) || defined(__MINGW64__)
	return _aligned_malloc(size, alignment);
#elif defined (__APPLE__)
	void *pointer;
	if (posix_memalign(&pointer, alignment, size) == 0) {
		return pointer;
	}
	else {
		return NULL;
	}

#else
	return aligned_alloc(alignment, size);
#endif
}

static int getShardFromPointer(void *pointer) {
	// Cast through uintptr_t, which is the size of a pointer on every
	// platform, before widening to 64 bits.
	return (((uint64_t)(uintptr_t)pointer) / shardDivider) %
		FIFTYONE_DEGREES_MEMORY_TRACKER_SHARDS;
}

/**
 * Returns the key the tracker records an allocation under, the address with
 * every bit inverted. The record then holds nothing that points to the
 * memory, so the address sanitizer's leak checker still reports memory the
 * tracker records but nothing else points to.
 */
static int64_t getKeyFromPointer(void *pointer) {
	return (int64_t)~(uint64_t)(uintptr_t)pointer;
}

/**
 * Starts the count again from nothing, with a new id. The caller holds the
 * state lock, or is setting up.
 */
static void startCount(memoryCount *count) {
	count->id = ++state.lastId;
	count->allocated = 0;
	count->max = 0;
}

/**
 * Creates the tracker's locks and trees the first time any thread needs
 * them. A thread that finds another setting up waits for it, which takes
 * only as long as creating the locks.
 */
static void ensureSetUp() {
	int i;
	if (SETUP_READ() == SETUP_DONE) {
		return;
	}
	if (SETUP_CLAIM()) {
		for (i = 0; i < FIFTYONE_DEGREES_MEMORY_TRACKER_SHARDS; i++) {
#ifndef FIFTYONE_DEGREES_NO_THREADING
			FIFTYONE_DEGREES_MUTEX_CREATE(state.locks[i]);
#endif
			fiftyoneDegreesTreeRootInit(&state.roots[i]);
		}
#ifndef FIFTYONE_DEGREES_NO_THREADING
		FIFTYONE_DEGREES_MUTEX_CREATE(state.lock);
#endif
		startCount(&state.shared);
		SETUP_FINISH();
		return;
	}
	while (SETUP_READ() != SETUP_DONE) {
	}
}

/**
 * Gets the pointer in the list to the calling thread's measurement, or to the
 * end of the list if the thread doesn't measure, or another thread has stopped
 * its measurement. The caller holds the state lock.
 */
static measurement** findMeasurement() {
	measurement **found = &state.measurements;
	while (*found != NULL && (*found)->id != threadMeasurement) {
		found = &(*found)->next;
	}
	return found;
}

/**
 * True if exactly one thread measures. The caller holds the state lock.
 */
static bool isOneMeasuring() {
	return state.measurements != NULL && state.measurements->next == NULL;
}

/**
 * Gets the count to read or reset, which is the calling thread's own if it
 * measures, or that of the thread that does if there is only one, or the
 * shared one. The caller holds the state lock.
 */
static memoryCount* getCountToRead() {
	measurement *own = *findMeasurement();
	if (own != NULL) {
		return &own->count;
	}
	return isOneMeasuring() ? &state.measurements->count : &state.shared;
}

/**
 * Gets the count the calling thread's memory belongs to, or NULL while only
 * other threads measure, as their measurements leave it out. The caller holds
 * the state lock.
 */
static memoryCount* getCount() {
	measurement *own = *findMeasurement();
	if (own != NULL) {
		return &own->count;
	}
	return state.measurements != NULL ? NULL : &state.shared;
}

/**
 * Gets the id of the count the calling thread's memory belongs to, or 0 if it
 * isn't counted. Read before the memory is allocated, so that an allocation
 * that is still running when a count starts is left out of it.
 */
static uint64_t getCountId() {
	memoryCount *count;
	uint64_t id;
	ensureSetUp();
	STATE_LOCK();
	count = getCount();
	id = count == NULL ? 0 : count->id;
	STATE_UNLOCK();
	return id;
}

/**
 * Adds the memory at pointer to the count with the id, and records it. Does
 * neither if that count has ended or the id is 0. Returns false if there is no
 * memory for the record, and then counts nothing, so the caller frees the
 * memory and returns none, as an allocation with no memory does.
 */
static bool trackAllocation(void* pointer, size_t size, uint64_t id) {
	allocation *record, *stale;
	memoryCount *count;
	int shard;

	if (pointer == NULL || id == 0) {
		return true;
	}

	// Create a new tree node to record the allocation. It is made before the
	// lock, so it's freed again if the count turns out to have ended.
	record = (allocation*)malloc(sizeof(allocation));
	if (record == NULL) {
		return false;
	}

	// Check and count under one lock, so a count can't end between them.
	// Memory that isn't counted is not recorded, so its free is not either.
	STATE_LOCK();
	count = getCount();
	if (count == NULL || count->id != id) {
		STATE_UNLOCK();
		free(record);
		return true;
	}
	count->allocated += size;
	if (count->allocated > count->max) {
		count->max = count->allocated;
	}
	STATE_UNLOCK();

	shard = getShardFromPointer(pointer);
	assert(shard < FIFTYONE_DEGREES_MEMORY_TRACKER_SHARDS);
	fiftyoneDegreesTreeNodeInit(&record->tree, &state.roots[shard]);
	record->tree.key = getKeyFromPointer(pointer);
	record->size = size;
	record->count = id;

	// A record for the same address is left from memory the standard free
	// released after tracking ended, as the address is live again. It is
	// replaced, as the tree holds one record for each address.
	SHARD_LOCK(shard);
	stale = (allocation*)fiftyoneDegreesTreeFind(
		&state.roots[shard],
		record->tree.key);
	if (stale != NULL) {
		fiftyoneDegreesTreeDelete(&stale->tree);
	}
	fiftyoneDegreesTreeInsert(&record->tree);
	SHARD_UNLOCK(shard);
	free(stale);
	return true;
}

static void untrackAllocation(void *pointer) {
	size_t size;
	uint64_t id;
	int shard;
	allocation* record;
	memoryCount* count;

	// The standard free accepts a null pointer, and the API relies on that
	// throughout its clean up paths, so the tracking free must accept one
	// too rather than assert on a record it will never find.
	if (pointer == NULL) {
		return;
	}
	ensureSetUp();
	shard = getShardFromPointer(pointer);

	// Get the size of the memory being freed and free the tracking memory.
	SHARD_LOCK(shard);
	record = (allocation*)fiftyoneDegreesTreeFind(
		&state.roots[shard],
		getKeyFromPointer(pointer));
	// Memory the tracker did not allocate has no record, as when another
	// thread frees memory it allocated before the size functions pointed the
	// allocation functions here. It is freed without being counted.
	if (record == NULL) {
		SHARD_UNLOCK(shard);
		return;
	}
	size = record->size;
	id = record->count;
	fiftyoneDegreesTreeDelete(&record->tree);
	SHARD_UNLOCK(shard);
	free(record);

	// Only taken from the count it was added to, which may have ended, or
	// belong to another thread that measures.
	STATE_LOCK();
	count = getCount();
	if (count != NULL && count->id == id) {
		count->allocated -= size;
	}
	STATE_UNLOCK();
}

void* fiftyoneDegreesMemoryTrackingMallocAligned(
	int alignment,
	size_t size) {
	uint64_t id = getCountId();
	void* pointer = MemoryStandardMallocAligned(alignment, size);
	if (trackAllocation(pointer, size + size % alignment, id) == false) {
		MemoryStandardFreeAligned(pointer);
		return NULL;
	}
	return pointer;
}

void* fiftyoneDegreesMemoryTrackingMalloc(size_t size) {
	uint64_t id = getCountId();
	void* pointer = MemoryStandardMalloc(size);
	if (trackAllocation(pointer, size, id) == false) {
		MemoryStandardFree(pointer);
		return NULL;
	}
	return pointer;
}

void fiftyoneDegreesMemoryStandardFree(void *pointer) {
	free(pointer);
}

void fiftyoneDegreesMemoryStandardFreeAligned(void* pointer) {
#if defined( _MSC_VER) || defined(__MINGW32__) || defined(__MINGW64__)
	_aligned_free(pointer);
#else
	free(pointer);
#endif
}

void fiftyoneDegreesMemoryTrackingFree(void *pointer) {
	// The record goes before the memory, as another thread can be given the
	// same address once it is freed.
	untrackAllocation(pointer);
	MemoryStandardFree(pointer);
}

void fiftyoneDegreesMemoryTrackingFreeAligned(void* pointer) {
	untrackAllocation(pointer);
	MemoryStandardFreeAligned(pointer);
}

size_t fiftyoneDegreesMemoryTrackingGetMax() {
	size_t max;
	ensureSetUp();
	STATE_LOCK();
	max = getCountToRead()->max;
	STATE_UNLOCK();
	return max;
}

size_t fiftyoneDegreesMemoryTrackingGetAllocated() {
	size_t allocated;
	ensureSetUp();
	STATE_LOCK();
	allocated = getCountToRead()->allocated;
	STATE_UNLOCK();
	return allocated;
}

void fiftyoneDegreesMemoryTrackingReset() {
	ensureSetUp();
	STATE_LOCK();
	startCount(getCountToRead());
	STATE_UNLOCK();
}

void fiftyoneDegreesSetUpMemoryTracking() {
	fiftyoneDegreesMemoryTrackingReset();
	STATE_LOCK();
	WRITE_TRACKING_FUNCTIONS();
	STATE_UNLOCK();
}

size_t fiftyoneDegreesUnsetMemoryTracking() {
	size_t memAlloced = MemoryTrackingGetAllocated();
	STATE_LOCK();
	// A thread that measures still needs the tracking functions, and points
	// them back when it stops.
	if (state.measurements == NULL) {
		WRITE_STANDARD_FUNCTIONS();
	}
	STATE_UNLOCK();
	fiftyoneDegreesMemoryTrackingReset();
	return memAlloced;
}

void (FIFTYONE_DEGREES_CALL_CONV
	*fiftyoneDegreesMemoryTrackingMeasuringStarted)(void) = NULL;

bool fiftyoneDegreesMemoryTrackingStartMeasuring() {
	measurement *own;
	ensureSetUp();
	STATE_LOCK();
	own = *findMeasurement();
	if (own == NULL) {
		// The thread takes a new id even with no memory for its own count, so
		// that a stop it calls next finds no measurement and ends no other
		// thread's.
		threadMeasurement = ++state.lastId;
		own = (measurement*)malloc(sizeof(measurement));
		if (own == NULL) {
			// Nothing starts. The counts and the allocation functions are as
			// they were, so any other thread's measurement goes on.
			STATE_UNLOCK();
			return false;
		}
		own->id = threadMeasurement;
		own->next = state.measurements;
		state.measurements = own;
	}
	startCount(&own->count);
	startCount(&state.shared);
	WRITE_TRACKING_FUNCTIONS();
	STATE_UNLOCK();
	if (fiftyoneDegreesMemoryTrackingMeasuringStarted != NULL) {
		fiftyoneDegreesMemoryTrackingMeasuringStarted();
	}
	return true;
}

void fiftyoneDegreesMemoryTrackingStopMeasuring() {
	measurement **found, *ended;
	ensureSetUp();
	STATE_LOCK();
	found = findMeasurement();
	if (threadMeasurement == 0 && isOneMeasuring()) {
		// The only measurement ends, whichever thread stops it. A thread whose
		// own was stopped already ends no other.
		found = &state.measurements;
	}
	threadMeasurement = 0;
	ended = *found;
	if (ended != NULL) {
		*found = ended->next;
	}
	startCount(&state.shared);
	// Any other thread that measures still needs the tracking functions, so
	// the last one to stop points them back.
	if (state.measurements == NULL) {
		WRITE_STANDARD_FUNCTIONS();
	}
	STATE_UNLOCK();
	free(ended);
}

#ifdef FIFTYONE_DEGREES_MEMORY_TRACK_ENABLED

/**
 * Enable memory tracking.
 */

void *(FIFTYONE_DEGREES_CALL_CONV *fiftyoneDegreesMalloc)(size_t size) =
fiftyoneDegreesMemoryTrackingMalloc;

void* (FIFTYONE_DEGREES_CALL_CONV* fiftyoneDegreessMallocAligned)(
	int alignment,
	size_t size) = fiftyoneDegreesMemoryTrackingMallocAligned;

void (FIFTYONE_DEGREES_CALL_CONV *fiftyoneDegreesFree)(void* pointer) =
fiftyoneDegreesMemoryTrackingFree;

void (FIFTYONE_DEGREES_CALL_CONV *fiftyoneDegreesFreeAligned)(void* pointer) =
fiftyoneDegreesMemoryTrackingFreeAligned;

#else

/**
 * Disable memory tracking.
 */

void* (FIFTYONE_DEGREES_CALL_CONV* fiftyoneDegreesMalloc)(size_t size) =
fiftyoneDegreesMemoryStandardMalloc;

void* (FIFTYONE_DEGREES_CALL_CONV* fiftyoneDegreesMallocAligned)(
	int alignment,
	size_t size) = fiftyoneDegreesMemoryStandardMallocAligned;

void (FIFTYONE_DEGREES_CALL_CONV *fiftyoneDegreesFree)(void *pointer) =
fiftyoneDegreesMemoryStandardFree;

void (FIFTYONE_DEGREES_CALL_CONV *fiftyoneDegreesFreeAligned)(void* pointer) =
fiftyoneDegreesMemoryStandardFreeAligned;

#endif