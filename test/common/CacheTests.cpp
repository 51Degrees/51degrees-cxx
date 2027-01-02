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
#include <algorithm>
#include "Allocator.hpp"
#include "Base.hpp"
#include "TestStrings.hpp"
#include "../../src/common/Exceptions.hpp"
#include "../../src/common/cache.h"
#include "../../src/common/memory.h"

#define TEST_CACHE(c,a,o) \
class CacheTest##c : public CacheTest { \
public: \
	void SetUp() { CacheTest::SetUp(); createCache(a,o); }; \
};

/**
* Unit tests for the cache implementation. These ensure that the cache behaves
* as intended.
*/
class CacheTest : public Base {
public:
	CacheTest() { cache = NULL; }
	virtual void SetUp() { Base::SetUp(); }
	void TearDown() {
		if (cache != NULL) {
			fiftyoneDegreesCacheFree(cache);
			cache = NULL;
		}
		Base::TearDown();
	}
	fiftyoneDegreesCache *cache;

	/**
	 * Load the string value of an integer from zero to nine into the node data.
	 * Frees old data if there is any. This is a mock function, so not all
	 * parameters are used.
	 */
	static void load(
		const void *state,
		fiftyoneDegreesData *data,
		const void *key,
		fiftyoneDegreesException * /*exception*/) {
		const char **values = (const char**)state;
		ASSERT_EQ(values, TEST_STRINGS) <<
			L"State passed for loading is not the expected array of strings";
		const char *value = *(int*)key < TEST_STRINGS_COUNT ? values[*(int*)key] : "";
		size_t size = (strlen(value) + 1) * sizeof(char);
		if (fiftyoneDegreesDataMalloc(data, size) != nullptr) {
			memcpy(data->ptr, value, size);
			data->used = (uint32_t)size;
		}
	}

	/**
	 * Loads the value as load does, but fails for keys beyond the test
	 * strings.
	 */
	static void loadOrFail(
		const void *state,
		fiftyoneDegreesData *data,
		const void *key,
		fiftyoneDegreesException *exception) {
		if (*(int*)key >= TEST_STRINGS_COUNT) {
			FIFTYONE_DEGREES_EXCEPTION_SET(
				FIFTYONE_DEGREES_STATUS_CORRUPT_DATA);
			return;
		}
		load(state, data, key, exception);
	}

	static void checkValue(long key, fiftyoneDegreesCacheNode *node) {
		ASSERT_EQ(key, node->tree.key) <<
			"The key in the returned node was incorrect.";
		ASSERT_STREQ(TEST_STRINGS[key], (char*)node->data.ptr) <<
			"The value returned by the cache was incorrect.";
	}

	/**
	 * Create a single threaded cache with the requested size ready to load the
	 * string representations of integers from zero to nine.
	 */
	void createCache(uint32_t capacity, uint16_t concurrency) {
		cache = fiftyoneDegreesCacheCreate(
			capacity,
			concurrency,
			load,
			fiftyoneDegreesCacheHash32,
			TEST_STRINGS);
	}

	/**
	* Check that the cache has be created with the expected parameters.
	*/ \
	void verify(int minCapacity, int concurrency) {
		ASSERT_LE(minCapacity, cache->capacity) <<
			"The cache capacity was not set correctly.";
		ASSERT_EQ(concurrency, cache->shardCount) <<
			"The cache should have a shard for each operation.";
		ASSERT_EQ((void*)TEST_STRINGS, (void*)cache->loaderState) <<
			"The cache parameters were not set correctly.";
		ASSERT_EQ(&load, (void*)cache->load) <<
			"The data load method was not set correctly.";
		ASSERT_EQ(0UL, cache->hits) <<
			"The cache hits were not initialised to zero.";
		ASSERT_EQ(0UL, cache->misses) <<
			"The cache misses were not initialised to zero.";
		EXPECT_LE(cache->shardCount, minCapacity / cache->shardCount) <<
			"Concurrency is too low for a successful test.";
	}
	
	/**
	* Get each value from the cache within a range, check it is correct, and 
	* release the node for possible eviction.
	* @param start the index in the source data to start at
	* @param end the index in the source data to end at
	*/
	void getAndCheck(int start, int end) {
		FIFTYONE_DEGREES_EXCEPTION_CREATE
		for (int i = start; i <= end; i++) {
			fiftyoneDegreesCacheNode *node = fiftyoneDegreesCacheGet(
				cache, 
				&i,
				exception);
			FIFTYONE_DEGREES_EXCEPTION_THROW
			const char *value = (const char*)node->data.ptr;
			ASSERT_STREQ(TEST_STRINGS[i], value) <<
				"The incorrect value was returned.";
			ASSERT_EQ(1, node->activeCount) <<
				"The number of references to the node is not correct.";
			ASSERT_EQ(i, node->tree.key) <<
				"The node's key does not match the key used to return it.";
			fiftyoneDegreesCacheRelease(node);
		}
	}

	/**
	* Get each value from the cache, check it is correct, and release the node
	* for possible eviction. Check the cache misses and hits.
	* @param hits the expected hits after the 2nd pass
	* @param misses the expected misses after the 2nd pass
	*/
	void getAndCheckAll(int hits, int misses) {
		// First pass from an empty cache
		getAndCheck(0, TEST_STRINGS_COUNT - 1);
		ASSERT_EQ(0UL, cache->hits) <<
			"There should not have been any cache hits as no values were repeated.";
		ASSERT_EQ((unsigned long)TEST_STRINGS_COUNT, cache->misses) <<
			"Every fetch should have been a miss as no values were repeated.";

		// Second pass from a cache populated with the last cache->capacity values
		getAndCheck(0, TEST_STRINGS_COUNT - 1);
		ASSERT_EQ((unsigned long)hits, cache->hits) <<
			"All values should have existed in the cache.";
		ASSERT_EQ((unsigned long)misses, cache->misses) <<
			"All values should have existed in the cache.";
	}

	/**
	* Check that a null is returned when there are no nodes available for 
	* eviction when the new value requires a free node to be stored in.
	*/
	void exhaust() {
		FIFTYONE_DEGREES_EXCEPTION_CREATE
		int count = TEST_STRINGS_COUNT;
		fiftyoneDegreesCacheNode *node;

		// Get all the values from the cache without releasing them. 
		for (int i = 0; i < TEST_STRINGS_COUNT; i++) {
			node = fiftyoneDegreesCacheGet(cache, &i, exception);
			FIFTYONE_DEGREES_EXCEPTION_THROW
			// Don't release the node, we want to check that null is returned
		}

		// Check that null is returned when the cache cannot evict anything to
		// make space for the new value
		node = fiftyoneDegreesCacheGet(cache, &count, exception);
		FIFTYONE_DEGREES_EXCEPTION_THROW
		ASSERT_EQ(NULL, node) <<
			"Get should have returned null, there are no free nodes to load the "
			"new value into.";
	}

	/**
	* Check that a load which fails returns null with the failure and leaves
	* its node free, so that more failures than the cache has nodes still
	* leave every value loadable.
	*/
	void failedLoads() {
		fiftyoneDegreesCacheFree(cache);
		cache = fiftyoneDegreesCacheCreate(
			2,
			1,
			loadOrFail,
			fiftyoneDegreesCacheHash32,
			TEST_STRINGS);
		ASSERT_NE(nullptr, cache);
		int missing = TEST_STRINGS_COUNT;
		for (int32_t i = 0; i <= cache->capacity; i++) {
			FIFTYONE_DEGREES_EXCEPTION_CREATE
			fiftyoneDegreesCacheNode *node = fiftyoneDegreesCacheGet(
				cache,
				&missing,
				exception);
			ASSERT_EQ(nullptr, node) <<
				"A load that failed should not return a node.";
			ASSERT_TRUE(FIFTYONE_DEGREES_EXCEPTION_CHECK(
				FIFTYONE_DEGREES_STATUS_CORRUPT_DATA)) <<
				"A load that failed should report the failure.";
		}
		getAndCheck(0, TEST_STRINGS_COUNT - 1);
	}

	/**
	* Check that the cache correctly evicts items without becoming corrupted or
	* leaking memory.
	*/
	void evict(int count, int secondStart) {
		getAndCheck(0, count - 1);
		ASSERT_EQ(0UL, cache->hits) <<
			"There should not have been any cache hits as no values were repeated.";
		ASSERT_EQ((unsigned long)count, cache->misses) <<
			"Every fetch should have been a miss as no values were repeated.";

		// Check values are loaded again rather than retrieved
		getAndCheck(secondStart, secondStart + count - 1);
		ASSERT_EQ(0UL, cache->hits) <<
			"The values being requested should have been evicted due to the size "
			"of the cache.";
		ASSERT_EQ((unsigned long)(count * 2), cache->misses) <<
			"The values being requested should have been evicted due to the size "
			"of the cache.";
	}

	/**
	* Performs a set number of cache fetches using a random key, checking that
	* the value returned is correct.
	*/
	void random() {
		FIFTYONE_DEGREES_EXCEPTION_CREATE
		long key;
		fiftyoneDegreesCacheNode *node;
		for (int i = 0; i < TEST_STRINGS_COUNT; i++) {
			key = rand() % TEST_STRINGS_COUNT;
			node = fiftyoneDegreesCacheGet(cache, &key, exception);
			FIFTYONE_DEGREES_EXCEPTION_THROW
			checkValue(key, node);
			fiftyoneDegreesCacheRelease(node);
		}
	}

	/**
	* Check that a node's reference is safe until it is released. By fetching more
	* unique values than the cache has capacity to store, the oldest values will
	* all be evicted unless they are being referenced.
	*/
	void respectReference() {
		FIFTYONE_DEGREES_EXCEPTION_CREATE
		long key = 0;

		// Hold a reference to a node
		fiftyoneDegreesCacheNode *storedNode = fiftyoneDegreesCacheGet(
			cache, 
			&key,
			exception);
		FIFTYONE_DEGREES_EXCEPTION_THROW

		// Flush the cache out by fetching more values than the cache has capacity
		for (int i = 0; i < TEST_STRINGS_COUNT; i++) {
			fiftyoneDegreesCacheNode *node = fiftyoneDegreesCacheGet(
				cache, 
				&i,
				exception);
			FIFTYONE_DEGREES_EXCEPTION_THROW
			if (i == key) {
				ASSERT_EQ(2, storedNode->activeCount) <<
					"There are two references to this node.";
			}
			fiftyoneDegreesCacheRelease(node);
		}

		// Check that the node has not been evicted
		ASSERT_EQ(1, storedNode->activeCount) <<
			"Node references have not been tracked correctly.";
		ASSERT_STREQ(TEST_STRINGS[key], (const char*)storedNode->data.ptr) <<
			"The node reference has not been reserved. It was either moved or "
			"evicted from the cache.";
	}
	
	static TEST_THREAD_RESULT multiThreadRandomRunThread(void* state) {
		((CacheTest*)state)->random();
		// Returning ends the thread, as FIFTYONE_DEGREES_THREAD_EXIT would.
		return TEST_THREAD_DONE;
	}
	
	/**
	* Check that multiple threads can fetch items from the cache safely.
	* NOTE: it is important that 'number of threads' <=
	* 'number of values' / 'number of threads'. This prevents null from being
	* returned by the cache.
	* @param concurrency number of threads to run the test with
	*/

	void multiThreadRandom(uint16_t concurrency) {
		if (fiftyoneDegreesThreadingGetIsThreadSafe() == false) {
			return;
		}
		ASSERT_NE(nullptr, cache);
		EXPECT_LE(concurrency, TEST_STRINGS_COUNT / concurrency) <<
			"Number of threads are too high for a successful test.";
		runThreads(
			concurrency,
			multiThreadRandomRunThread);
	}
};

#define TEST_CACHE_METHODS_BASIC(n,a,o,h,m) \
TEST_CACHE(n, a, o) \
TEST_F(CacheTest##n, Verify) { verify(a, o); } \
TEST_F(CacheTest##n, Random) { random(); } \
TEST_F(CacheTest##n, GetAndCheckAll) { getAndCheckAll(h,m); }

#define TEST_CACHE_METHODS(n,a,o,h,m) \
TEST_CACHE_METHODS_BASIC(n,a,o,h,m) \
TEST_F(CacheTest##n, RespectReference) { respectReference(); } \
TEST_F(CacheTest##n, Exhaust) { exhaust(); }

/**
 * All single threaded tests with concurrency one.
 */
TEST_CACHE_METHODS(OneAll, TEST_STRINGS_COUNT, 1, TEST_STRINGS_COUNT, TEST_STRINGS_COUNT)
TEST_CACHE_METHODS(OneHalf, TEST_STRINGS_COUNT / 2, 1, 0, TEST_STRINGS_COUNT * 2)
TEST_CACHE_METHODS(OneTwo, 2, 1, 0, TEST_STRINGS_COUNT * 2)
TEST_CACHE_METHODS_BASIC(OneOne, 1, 1, 0, TEST_STRINGS_COUNT * 2)

/**
 * Check that a cache too small for as many shards as the concurrency is still
 * created, with fewer shards that each hold a node for every concurrent
 * operation, and that it returns the right values.
 */
TEST_CACHE(HighConcurrency, TEST_STRINGS_COUNT, 100);
TEST_F(CacheTestHighConcurrency, FewerShards) {
	ASSERT_NE(nullptr, cache) <<
		"No concurrency should stop the cache being created.";
	EXPECT_LT(cache->shardCount, 100) <<
		"The cache is too small for a shard for each operation.";
	for (uint16_t i = 0; i < cache->shardCount; i++) {
		EXPECT_GE(cache->shards[i].capacity, 100u) <<
			"Each shard should hold a node for every operation.";
	}
	random();
}

/**
 * Check the shards for capacities and concurrencies either side of the point
 * where the cache becomes too small for a shard for each operation, and that
 * a cache smaller than the concurrency grows to it.
 */
TEST_F(CacheTest, ShardsFollowConcurrency) {
	struct ShardCase {
		uint32_t capacity;
		uint16_t concurrency;
		uint16_t shards;
	};
	const ShardCase cases[] = {
		{ 500, 10, 10 },
		{ 500, 32, 15 },
		{ 50, 10, 5 },
		{ 5, 10, 1 },
		{ 10, 100, 1 },
		{ 0, 0, 1 },
	};
	for (const ShardCase& c : cases) {
		createCache(c.capacity, c.concurrency);
		ASSERT_NE(nullptr, cache) <<
			c.capacity << " items with concurrency " << c.concurrency;
		const uint32_t operations = c.concurrency == 0 ? 1 : c.concurrency;
		EXPECT_EQ(c.shards, cache->shardCount) <<
			c.capacity << " items with concurrency " << c.concurrency;
		EXPECT_GE((uint32_t)cache->capacity, operations) <<
			c.capacity << " items with concurrency " << c.concurrency;
		for (uint16_t i = 0; i < cache->shardCount; i++) {
			EXPECT_GE(cache->shards[i].capacity, operations) <<
				c.capacity << " items with concurrency " << c.concurrency;
		}
		fiftyoneDegreesCacheFree(cache);
		cache = NULL;
	}
}
// Keys, and the size of the cache that holds them.
static const int negativeShardKeys = 30;

// Whether hashNegative gives keys negative hashes, rather than hashes whose
// low 32 bits are the most negative int.
static bool negativeShardHashes = false;

/**
 * Gives each key its own hash. The low 32 bits are either the most negative
 * int, which has no positive value, as for an offset of 2 GB, or the whole
 * hash is negative.
 */
static int64_t hashNegative(const void *key) {
	const int64_t k = *(const int*)key;
	return negativeShardHashes ? -k - 1 : (int64_t)0x80000000 + (k << 32);
}

TEST_F(CacheTest, NegativeHashes_ChooseAShard) {
	FIFTYONE_DEGREES_EXCEPTION_CREATE
	for (bool negative : { false, true }) {
		negativeShardHashes = negative;
		cache = fiftyoneDegreesCacheCreate(
			negativeShardKeys,
			3,
			load,
			hashNegative,
			TEST_STRINGS);
		ASSERT_NE(nullptr, cache);
		ASSERT_EQ((uint16_t)3, cache->shardCount);
		for (int i = 0; i < negativeShardKeys; i++) {
			fiftyoneDegreesCacheNode *node = fiftyoneDegreesCacheGet(
				cache,
				&i,
				exception);
			ASSERT_NE(nullptr, node) << "Key " << i;
			EXPECT_STREQ(TEST_STRINGS[i], (const char*)node->data.ptr) <<
				"Key " << i;
			fiftyoneDegreesCacheRelease(node);
		}
		fiftyoneDegreesCacheFree(cache);
		cache = NULL;
	}
}

TEST_F(CacheTestOneHalf, Evict) {
	evict(TEST_STRINGS_COUNT / 2, TEST_STRINGS_COUNT / 2);
}
TEST_F(CacheTestOneTwo, FailedLoads) {
	SKIP_WITHOUT_EXCEPTIONS();
	failedLoads();
}

/**
 * Check that a load that gives no data, with no exception to say why, uses up
 * none of the cache and is tried again.
 */
TEST_F(CacheTest, LoadsWithNoData_AreNotKept) {
	const uint32_t capacity = 2;
	cache = fiftyoneDegreesCacheCreate(
		capacity,
		1,
		loadOrFail,
		fiftyoneDegreesCacheHash32,
		TEST_STRINGS);
	ASSERT_NE(nullptr, cache);
	for (int i = 0; i < TEST_STRINGS_COUNT; i++) {
		const int unknown = TEST_STRINGS_COUNT + i % 2;
		EXPECT_EQ(nullptr, fiftyoneDegreesCacheGet(cache, &unknown, NULL)) <<
			"Get " << i;
		fiftyoneDegreesCacheNode *node =
			fiftyoneDegreesCacheGet(cache, &i, NULL);
		ASSERT_NE(nullptr, node) << "Get " << i;
		checkValue(i, node);
		fiftyoneDegreesCacheRelease(node);
	}
	EXPECT_EQ(0UL, cache->hits);
}

/** Bytes the library last asked for. */
static size_t bytesAsked = 0;

static void* FIFTYONE_DEGREES_CALL_CONV recordMalloc(size_t size) {
	bytesAsked = size;
	return NULL;
}

/**
 * Check that a cache is only created if it can hold the capacity, and that no
 * memory is asked for otherwise.
 */
TEST_F(CacheTest, CapacityMoreThanACacheCanHold) {
	const uint32_t mostItems = INT32_MAX;
	const uint32_t tooMany[] = { mostItems + 1, UINT32_MAX - 1, UINT32_MAX };
	const uint16_t concurrencies[] = { 1, 3, UINT16_MAX };
	Allocator allocator(recordMalloc, fiftyoneDegreesFree);
	for (uint32_t capacity : tooMany) {
		for (uint16_t concurrency : concurrencies) {
			bytesAsked = 0;
			EXPECT_EQ(nullptr, fiftyoneDegreesCacheCreate(
				capacity,
				concurrency,
				loadOrFail,
				fiftyoneDegreesCacheHash32,
				TEST_STRINGS));
			EXPECT_EQ((size_t)0, bytesAsked) << capacity << " " << concurrency;
		}
	}

	// The most that fits is asked for in full.
	const uint32_t fits = (uint32_t)(std::min)(
		(size_t)mostItems,
		SIZE_MAX / sizeof(fiftyoneDegreesCacheNode) - 1000);
	EXPECT_EQ(nullptr, fiftyoneDegreesCacheCreate(
		fits,
		1,
		loadOrFail,
		fiftyoneDegreesCacheHash32,
		TEST_STRINGS));
	EXPECT_LT(fits * sizeof(fiftyoneDegreesCacheNode), bytesAsked);
}

/**
* Multi threaded tests with higher concurrency.
*/
TEST_CACHE_METHODS_BASIC(FourtyEight, TEST_STRINGS_COUNT, 48, TEST_STRINGS_COUNT, TEST_STRINGS_COUNT)
TEST_CACHE_METHODS_BASIC(HalfFourtyEight, TEST_STRINGS_COUNT / 2, 48, 0, TEST_STRINGS_COUNT * 2)
TEST_CACHE_METHODS_BASIC(TwentyFour, TEST_STRINGS_COUNT, 24, TEST_STRINGS_COUNT, TEST_STRINGS_COUNT)
TEST_CACHE_METHODS_BASIC(HalfTwentyFour, TEST_STRINGS_COUNT / 2, 24, 0, TEST_STRINGS_COUNT * 2)
TEST_CACHE_METHODS_BASIC(Twelve, TEST_STRINGS_COUNT, 12, TEST_STRINGS_COUNT, TEST_STRINGS_COUNT)
TEST_CACHE_METHODS_BASIC(HalfTwelve, TEST_STRINGS_COUNT / 2, 12, 0, TEST_STRINGS_COUNT * 2)
TEST_CACHE_METHODS_BASIC(Six, TEST_STRINGS_COUNT, 6, TEST_STRINGS_COUNT, TEST_STRINGS_COUNT)
TEST_CACHE_METHODS_BASIC(HalfSix, TEST_STRINGS_COUNT / 2, 6, 0, TEST_STRINGS_COUNT * 2)
TEST_CACHE_METHODS_BASIC(Four, TEST_STRINGS_COUNT, 4, TEST_STRINGS_COUNT, TEST_STRINGS_COUNT)
TEST_CACHE_METHODS_BASIC(HalfFour, TEST_STRINGS_COUNT / 2, 4, 0, TEST_STRINGS_COUNT * 2)
TEST_CACHE_METHODS_BASIC(Three, TEST_STRINGS_COUNT, 3, TEST_STRINGS_COUNT, TEST_STRINGS_COUNT)
TEST_CACHE_METHODS_BASIC(HalfThree, TEST_STRINGS_COUNT / 2, 3, 0, TEST_STRINGS_COUNT * 2)
TEST_CACHE_METHODS_BASIC(Two, TEST_STRINGS_COUNT, 2, TEST_STRINGS_COUNT, TEST_STRINGS_COUNT)
TEST_CACHE_METHODS_BASIC(HalfTwo, TEST_STRINGS_COUNT / 2, 2, 0, TEST_STRINGS_COUNT * 2)

TEST_F(CacheTestFourtyEight, ThreadSafety2) { multiThreadRandom(2); }
TEST_F(CacheTestFourtyEight, ThreadSafety4) { multiThreadRandom(4); }
TEST_F(CacheTestFourtyEight, ThreadSafety6) { multiThreadRandom(6); }
TEST_F(CacheTestFourtyEight, ThreadSafety12) { multiThreadRandom(12); }
TEST_F(CacheTestFourtyEight, ThreadSafety24) { multiThreadRandom(24); }
TEST_F(CacheTestFourtyEight, ThreadSafety48) { multiThreadRandom(48); }

/**
 * Check that every get is counted as either a hit or a miss when several
 * threads use the cache's shards at the same time.
 */
TEST_F(CacheTestFourtyEight, CountsEveryGetFromManyThreads) {
	if (fiftyoneDegreesThreadingGetIsThreadSafe() == false) {
		return;
	}
	const uint16_t threads = 6;
	multiThreadRandom(threads);
	EXPECT_EQ(
		(unsigned long)threads * TEST_STRINGS_COUNT,
		(unsigned long)(cache->hits + cache->misses)) <<
		"Each get should add one to the hits or the misses.";
}

TEST_F(CacheTestTwentyFour, ThreadSafety2) { multiThreadRandom(2); }
TEST_F(CacheTestTwentyFour, ThreadSafety4) { multiThreadRandom(4); }
TEST_F(CacheTestTwentyFour, ThreadSafety6) { multiThreadRandom(6); }
TEST_F(CacheTestTwentyFour, ThreadSafety12) { multiThreadRandom(12); }
TEST_F(CacheTestTwentyFour, ThreadSafety24) { multiThreadRandom(24); }

TEST_F(CacheTestTwelve, ThreadSafety2) { multiThreadRandom(2); }
TEST_F(CacheTestTwelve, ThreadSafety4) { multiThreadRandom(4); }
TEST_F(CacheTestTwelve, ThreadSafety6) { multiThreadRandom(6); }
TEST_F(CacheTestTwelve, ThreadSafety12) { multiThreadRandom(12); }

TEST_F(CacheTestSix, ThreadSafety2) { multiThreadRandom(2); }
TEST_F(CacheTestSix, ThreadSafety4) { multiThreadRandom(4); }
TEST_F(CacheTestSix, ThreadSafety6) { multiThreadRandom(6); }

TEST_F(CacheTestFour, ThreadSafety2) { multiThreadRandom(2); }
TEST_F(CacheTestFour, ThreadSafety3) { multiThreadRandom(3); }
TEST_F(CacheTestFour, ThreadSafety4) { multiThreadRandom(4); }

TEST_F(CacheTestThree, ThreadSafety2) { multiThreadRandom(2); }
TEST_F(CacheTestThree, ThreadSafety3) { multiThreadRandom(3); }

TEST_F(CacheTestTwo, ThreadSafety2) { multiThreadRandom(2); }

TEST_F(CacheTestHalfFourtyEight, ThreadSafety2) { multiThreadRandom(2); }
TEST_F(CacheTestHalfFourtyEight, ThreadSafety4) { multiThreadRandom(4); }
TEST_F(CacheTestHalfFourtyEight, ThreadSafety6) { multiThreadRandom(6); }
TEST_F(CacheTestHalfFourtyEight, ThreadSafety12) { multiThreadRandom(12); }
TEST_F(CacheTestHalfFourtyEight, ThreadSafety24) { multiThreadRandom(24); }
TEST_F(CacheTestHalfFourtyEight, ThreadSafety48) { multiThreadRandom(48); }

TEST_F(CacheTestHalfTwentyFour, ThreadSafety2) { multiThreadRandom(2); }
TEST_F(CacheTestHalfTwentyFour, ThreadSafety4) { multiThreadRandom(4); }
TEST_F(CacheTestHalfTwentyFour, ThreadSafety6) { multiThreadRandom(6); }
TEST_F(CacheTestHalfTwentyFour, ThreadSafety12) { multiThreadRandom(12); }
TEST_F(CacheTestHalfTwentyFour, ThreadSafety24) { multiThreadRandom(24); }

TEST_F(CacheTestHalfTwelve, ThreadSafety2) { multiThreadRandom(2); }
TEST_F(CacheTestHalfTwelve, ThreadSafety4) { multiThreadRandom(4); }
TEST_F(CacheTestHalfTwelve, ThreadSafety6) { multiThreadRandom(6); }
TEST_F(CacheTestHalfTwelve, ThreadSafety12) { multiThreadRandom(12); }

TEST_F(CacheTestHalfSix, ThreadSafety2) { multiThreadRandom(2); }
TEST_F(CacheTestHalfSix, ThreadSafety4) { multiThreadRandom(4); }
TEST_F(CacheTestHalfSix, ThreadSafety6) { multiThreadRandom(6); }

TEST_F(CacheTestHalfFour, ThreadSafety2) { multiThreadRandom(2); }
TEST_F(CacheTestHalfFour, ThreadSafety4) { multiThreadRandom(4); }

TEST_F(CacheTestHalfTwo, ThreadSafety2) { multiThreadRandom(2); }

/**
 * Gives every key a hash whose low 32 bits are the most negative int, which
 * has no positive int.
 */
static int64_t hashLowestInt(const void *key) {
	(void)key;
	return (int64_t)INT32_MIN;
}

/**
 * Check that a key whose hash has the most negative int in its low 32 bits
 * is served from one of the cache's shards, for a concurrency that is not a
 * power of two.
 */
TEST_F(CacheTest, LowestIntHash_ChoosesAShard) {
	FIFTYONE_DEGREES_EXCEPTION_CREATE
	for (uint16_t concurrency : { (uint16_t)3, (uint16_t)10 }) {
		cache = fiftyoneDegreesCacheCreate(
			(uint32_t)concurrency * concurrency,
			concurrency,
			load,
			hashLowestInt,
			TEST_STRINGS);
		ASSERT_NE(nullptr, cache) << "Concurrency " << concurrency;
		int key = 0;
		fiftyoneDegreesCacheNode *node =
			fiftyoneDegreesCacheGet(cache, &key, exception);
		ASSERT_NE(nullptr, node) << "Concurrency " << concurrency;
		EXPECT_GE(node->shard, cache->shards) <<
			"Concurrency " << concurrency;
		EXPECT_LE(node->shard, cache->shards + concurrency - 1) <<
			"Concurrency " << concurrency;
		fiftyoneDegreesCacheRelease(node);
		fiftyoneDegreesCacheFree(cache);
		cache = NULL;
	}
}
