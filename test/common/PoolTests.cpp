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

#include "pch.h"
#include "Base.hpp"
#include "PoolWaits.hpp"
#include <stdio.h>
#include <sys/stat.h>
#include <atomic>
#include <thread>
#include <vector>

#include "../../src/common/exceptions.h"
#include "../../src/common/pool.h"
#include "../../src/common/threading.h"

// Note: fiftyone.h short names can't be used as conflicts with Pool class.

// Items shared by more threads than there are items, and the gets each
// thread makes.
static const uint16_t sharedItems = 2;
static const int sharingThreads = 8;
static const int getsPerThread = 10000;

#ifndef _MSC_VER
#define _rmdir rmdir
#endif

typedef struct testResource_t {
	bool isSet;
} testResource;

typedef struct testResourceCounter_t {
	testResource* resources;
	int count;
} testResourceCounter;

 /**
  * File test class used to test the functionality of file.c.
  */
class Pool : public Base {
public:
	Pool() : Base() {}

protected:
	fiftyoneDegreesPool pool;
	static const uint16_t maxConcurrency = 4;
	testResource resources[Pool::maxConcurrency];

	/**
	 * Calls the base setup method to enable memory leak checking and memory
	 * allocation checking.
	 */
	void SetUp() {
		for (int i = 0; i < maxConcurrency; i++) {
			resources[i].isSet = false;
		}
		// The clean-up frees the pool even if a test ends before setting it up.
		fiftyoneDegreesPoolReset(&pool);
		Base::SetUp();
	}

	/**
	 * Calls the base teardown method to check for memory leaks and compare
	 * expected and actual memory allocations.
	 */
	void TearDown() {
		fiftyoneDegreesPoolFree(&pool);
		Base::TearDown();
	}

	bool IsResource(void* resource) {
		for (int i = 0; i < maxConcurrency; i++) {
			if (&resources[i] == resource) {
				return true;
			}
		}
		return false;
	}
};

void* createResource(
	fiftyoneDegreesPool* /*pool*/,
	void* state,
	fiftyoneDegreesException* /*exception*/) {
	testResourceCounter* counter = (testResourceCounter*)state;
	counter->resources[counter->count].isSet = true;
	counter->count++;
	return &counter->resources[counter->count - 1];
}

void freeResource(
	fiftyoneDegreesPool* /*pool*/,
	void* state) {
	testResource* resource = (testResource*)state;
	resource->isSet = false;
}

// Shared by every item of a pool too large for a resource each.
static testResource sharedResource;

void* createSharedResource(
	fiftyoneDegreesPool* /*pool*/,
	void* /*state*/,
	fiftyoneDegreesException* /*exception*/) {
	return &sharedResource;
}


/**
 * Check that a pool can be initialized and released without error.
 */
TEST_F(Pool, PoolInit) {
	// Arrange
	void* result;
	testResourceCounter counter;
	counter.count = 0;
	counter.resources = resources;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;

	// Act
	result = fiftyoneDegreesPoolInit(
		&pool,
		maxConcurrency,
		&counter,
		createResource,
		freeResource,
		exception);

	// Assert
	EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
	ASSERT_EQ(result, &pool);
}

/**
 * Check that a pool asked for more items than 16 bits can index, with room
 * for the null marker, holds the most it can rather than none.
 */
TEST_F(Pool, PoolInitMostItems) {
	// Arrange
	FIFTYONE_DEGREES_EXCEPTION_CREATE;

	// Act
	fiftyoneDegreesPoolInit(
		&pool,
		UINT16_MAX,
		nullptr,
		createSharedResource,
		nullptr,
		exception);

	// Assert
	ASSERT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
	EXPECT_EQ(UINT16_MAX - 1, pool.count);
	fiftyoneDegreesPoolItem* item = fiftyoneDegreesPoolItemGet(
		&pool,
		exception);
	ASSERT_NE(nullptr, item);
	EXPECT_EQ((void*)&sharedResource, item->resource);
	fiftyoneDegreesPoolItemRelease(item);
}

/**
 * Check that initializing the pool calls the createResource
 * method for all items.
 */
TEST_F(Pool, PoolResourcesCreated) {
	// Arrange
	testResourceCounter counter;
	counter.count = 0;
	counter.resources = resources;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;

	// Act
	fiftyoneDegreesPoolInit(
		&pool,
		maxConcurrency,
		&counter,
		createResource,
		freeResource,
		exception);

	// Assert
	for (int i = 0; i < maxConcurrency; i++) {
		ASSERT_TRUE(resources[i].isSet);
	}
	EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
}

/**
 * Check that the freeResource method is called on
 * all resources when freeing the pool.
 */
TEST_F(Pool, PoolResourcesFreed) {
	// Arrange
	testResourceCounter counter;
	counter.count = 0;
	counter.resources = resources;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
    fiftyoneDegreesPoolInit(
		&pool,
		maxConcurrency,
		&counter,
		createResource,
		freeResource,
		exception);

	// Act
	fiftyoneDegreesPoolFree(&pool);

	// Assert
	for (int i = 0; i < maxConcurrency; i++) {
		ASSERT_FALSE(resources[i].isSet);
	}
	EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
}

/**
 * Check that the resource created by the createResource method
 * is returned by the PoolGet method.
 */
TEST_F(Pool, PoolGet) {
	// Arrange
	testResourceCounter counter;
	counter.count = 0;
	counter.resources = resources;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
    fiftyoneDegreesPoolInit(
		&pool,
		1,
		&counter,
		createResource,
		freeResource,
		exception);

	// Act
	fiftyoneDegreesPoolItem *item = fiftyoneDegreesPoolItemGet(
		&pool,
		exception);

	// Assert
	EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
	ASSERT_EQ((void*)&resources[0], item->resource);

	// Cleanup
	fiftyoneDegreesPoolItemRelease(item);
}

/**
 * Check that the resources created by the createResource method
 * are returned by the PoolGet method, and that the same one is
 * not returned twice.
 */
TEST_F(Pool, PoolGetMultiple) {
	// Arrange
	testResourceCounter counter;
	counter.count = 0;
	counter.resources = resources;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	fiftyoneDegreesPoolInit(
		&pool,
		2,
		&counter,
		createResource,
		freeResource,
		exception);

	// Act
	fiftyoneDegreesPoolItem* item = fiftyoneDegreesPoolItemGet(
		&pool,
		exception);
	fiftyoneDegreesPoolItem* item2 = fiftyoneDegreesPoolItemGet(
		&pool,
		exception);

	// Assert
	EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
	ASSERT_TRUE(IsResource(item->resource));
	ASSERT_TRUE(IsResource(item2->resource));
	ASSERT_NE(item->resource, item2->resource);

	// Cleanup
	fiftyoneDegreesPoolItemRelease(item);
	fiftyoneDegreesPoolItemRelease(item2);
}

/**
 * Check that the head of the stack is different after gets and releases have
 * changed the stack, however many there were. A get reads the head and the
 * item after it, then replaces the head only if it is unchanged. A thread
 * that pauses between the two must find the head changed, or it puts back as
 * the head an item that another thread now holds, and two threads then use
 * the same resource.
 *
 * Here the head is A, then B, and a third item X is in use. Other gets and
 * releases take A and B, release X and A, and leave the head as A, then X,
 * with B in use. 65536 changes in all are made, which is when a 16 bit count
 * of changes comes back to the value it started at.
 *
 * A build without threads keeps no count of changes, so there the head is only
 * checked to give the right items.
 */
TEST_F(Pool, PoolHeadChangesAfterManyGetsAndReleases) {
	// Arrange
	testResourceCounter counter;
	counter.count = 0;
	counter.resources = resources;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	fiftyoneDegreesPoolInit(
		&pool,
		3,
		&counter,
		createResource,
		freeResource,
		exception);
	ASSERT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
	fiftyoneDegreesPoolItem* x = fiftyoneDegreesPoolItemGet(&pool, exception);

	// The head as a get that pauses would read it.
	const long long before = (long long)pool.head.exchange;
	int changes = 0;

	// Act
	fiftyoneDegreesPoolItem* a = fiftyoneDegreesPoolItemGet(&pool, exception);
	fiftyoneDegreesPoolItem* b = fiftyoneDegreesPoolItemGet(&pool, exception);
	fiftyoneDegreesPoolItemRelease(x);
	fiftyoneDegreesPoolItemRelease(a);
	changes += 4;
	while (changes < 65536) {
		fiftyoneDegreesPoolItem* item =
			fiftyoneDegreesPoolItemGet(&pool, exception);
		ASSERT_EQ(a, item);
		fiftyoneDegreesPoolItemRelease(item);
		changes += 2;
	}

	// Assert
	EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
	EXPECT_EQ(65536, changes);
	// Without threads nothing else can change the stack, so its changes aren't
	// counted.
	if (fiftyoneDegreesThreadingGetIsThreadSafe()) {
		EXPECT_NE(before, (long long)pool.head.exchange) <<
			"The head is the same as before the stack changed, so a get that "
			"read it before would take B, which is in use, as the next head.";
	}

	// The stack is A then X, so the next two gets return those and not B.
	fiftyoneDegreesPoolItem* first =
		fiftyoneDegreesPoolItemGet(&pool, exception);
	fiftyoneDegreesPoolItem* second =
		fiftyoneDegreesPoolItemGet(&pool, exception);
	EXPECT_EQ(a, first);
	EXPECT_EQ(x, second);

	// Cleanup
	fiftyoneDegreesPoolItemRelease(second);
	fiftyoneDegreesPoolItemRelease(first);
	fiftyoneDegreesPoolItemRelease(b);
}

/**
 * Check that when the only item in a pool is in use, a get waits until the
 * item is released and then returns it. A single threaded build cannot wait,
 * so the get returns null and sets the insufficient handles exception.
 */
TEST_F(Pool, PoolGetWaitsForRelease) {
	// Arrange
	testResourceCounter counter;
	counter.count = 0;
	counter.resources = resources;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	fiftyoneDegreesPoolInit(
		&pool,
		1,
		&counter,
		createResource,
		freeResource,
		exception);
	fiftyoneDegreesPoolItem* item = fiftyoneDegreesPoolItemGet(
		&pool,
		exception);
	ASSERT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);

	if (fiftyoneDegreesThreadingGetIsThreadSafe() == false) {
		// Act
		fiftyoneDegreesPoolItem* item2 = fiftyoneDegreesPoolItemGet(
			&pool,
			exception);

		// Assert
		EXPECT_EQ(nullptr, item2);
		EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_CHECK(
			FIFTYONE_DEGREES_STATUS_INSUFFICIENT_HANDLES));
		fiftyoneDegreesPoolItemRelease(item);
		return;
	}

	// Act
	std::atomic<void*> taken(nullptr);
	std::atomic<bool> failed(false);
	std::atomic<int> ended(0);
	std::thread waiter([this, &taken, &failed, &ended]() {
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		fiftyoneDegreesPoolItem* waited = fiftyoneDegreesPoolItemGet(
			&pool,
			exception);
		failed = waited == nullptr || FIFTYONE_DEGREES_EXCEPTION_FAILED;
		if (waited != nullptr) {
			taken = waited->resource;
			fiftyoneDegreesPoolItemRelease(waited);
		}
		ended++;
	});
	// The item is held until the thread waits for it, or ends without waiting,
	// which the checks below then fail.
	EXPECT_TRUE(untilPoolWait(&pool, 0, ended, 1)) <<
		"The pool didn't count a thread that waits.";
	const bool takenWhileInUse = taken.load() != nullptr;
	void* const released = item->resource;
	fiftyoneDegreesPoolItemRelease(item);
	waiter.join();

	// Assert
	EXPECT_FALSE(takenWhileInUse) <<
		"The get should wait while the only item is in use.";
	EXPECT_FALSE(failed.load()) << "The get should wait rather than fail.";
	EXPECT_EQ(released, taken.load()) <<
		"The waiting get should return the item that was released.";
}

/**
 * Check that more threads than items all get an item every time, that no
 * more threads hold an item at once than the pool has items, and that none
 * report a failure.
 */
TEST_F(Pool, PoolGetMoreThreadsThanItems) {
	// Arrange
	testResourceCounter counter;
	counter.count = 0;
	counter.resources = resources;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	fiftyoneDegreesPoolInit(
		&pool,
		sharedItems,
		&counter,
		createResource,
		freeResource,
		exception);
	ASSERT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
	if (fiftyoneDegreesThreadingGetIsThreadSafe() == false) {
		return;
	}
	std::atomic<int> holding(0);
	std::atomic<int> mostHolding(0);
	std::atomic<int> failures(0);

	// Act
	std::vector<std::thread> threads;
	for (int t = 0; t < sharingThreads; t++) {
		threads.emplace_back([this, &holding, &mostHolding, &failures]() {
			for (int i = 0; i < getsPerThread; i++) {
				FIFTYONE_DEGREES_EXCEPTION_CREATE;
				fiftyoneDegreesPoolItem* item = fiftyoneDegreesPoolItemGet(
					&pool,
					exception);
				if (item == nullptr || FIFTYONE_DEGREES_EXCEPTION_FAILED) {
					failures++;
					continue;
				}
				const int now = ++holding;
				int most = mostHolding.load();
				while (now > most &&
					mostHolding.compare_exchange_weak(most, now) == false) {
				}
				std::this_thread::yield();
				holding--;
				fiftyoneDegreesPoolItemRelease(item);
			}
		});
	}
	for (std::thread& thread : threads) {
		thread.join();
	}

	// Assert
	EXPECT_EQ(0, failures.load()) << "Every get should return an item.";
	EXPECT_LE(mostHolding.load(), (int)sharedItems) <<
		"More threads held an item at once than the pool has items.";
}
