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

/**
 * @file CollectionItemTests.cpp
 * @brief Tests what a collection gives for an item, and that an item is held
 * only by the caller that is given it.
 */

#include "pch.h"
#include <climits>
#include <cstring>
#include <string>
#include <vector>
#include "Base.hpp"
#include "FileHandle.hpp"
#include "../../src/common/fiftyone.h"
#include "../../src/common/collectionKeyTypes.h"

/** Values in ascending order, as a search needs. */
static const uint32_t searchValues[] = { 10, 20, 30, 40, 50 };
static const uint32_t searchValuesCount =
	sizeof(searchValues) / sizeof(searchValues[0]);

/**
 * A collection over the search values that counts the items given and
 * released.
 */
class CollectionItemCounter {
public:
	fiftyoneDegreesCollection collection;
	int held = 0;

	CollectionItemCounter() {
		memset(&collection, 0, sizeof(collection));
		collection.state = this;
		collection.get = get;
		collection.release = release;
		collection.count = searchValuesCount;
		collection.elementSize = sizeof(uint32_t);
		collection.size = sizeof(searchValues);
	}

private:
	static void* get(
		const fiftyoneDegreesCollection *collection,
		const fiftyoneDegreesCollectionKey *key,
		fiftyoneDegreesCollectionItem *item,
		fiftyoneDegreesException *exception) {
		(void)exception;
		CollectionItemCounter *counter =
			(CollectionItemCounter*)collection->state;
		counter->held++;
		item->collection = collection;
		item->handle = counter;
		item->data.ptr = (byte*)(searchValues + key->indexOrOffset.index);
		return item->data.ptr;
	}

	static void release(fiftyoneDegreesCollectionItem *item) {
		((CollectionItemCounter*)item->handle)->held--;
		item->handle = NULL;
	}
};

/** Compares, and sets the exception at the value the state points to. */
static int compareOrFail(
	void *state,
	fiftyoneDegreesCollectionItem *item,
	fiftyoneDegreesCollectionKey key,
	fiftyoneDegreesException *exception) {
	(void)key;
	const uint32_t value = *(const uint32_t*)item->data.ptr;
	const uint32_t failAt = *(const uint32_t*)state;
	if (value == failAt) {
		FIFTYONE_DEGREES_EXCEPTION_SET(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA);
	}
	return value < failAt ? -1 : 1;
}

/**
 * Test that a search whose comparer fails holds no item when it returns.
 */
TEST(CollectionItemTests, Search_ComparerFails_ItemIsReleased) {
	if (fiftyoneDegreesCollectionGetIsMemoryOnly()) {
		return;
	}
	for (uint32_t failAt : searchValues) {
		CollectionItemCounter counter;
		fiftyoneDegreesCollectionItem item;
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		fiftyoneDegreesCollectionBinarySearch(
			&counter.collection,
			&item,
			{ 0 },
			{ searchValuesCount - 1 },
			CollectionKeyType_Integer,
			&failAt,
			compareOrFail,
			exception);
		EXPECT_EQ(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA, exception->status);
		EXPECT_EQ(0, counter.held) << "Failed at " << failAt;
	}
}

/**
 * Test that a search with nothing between its keys gives an item that holds
 * nothing, so that the caller can release it.
 */
TEST(CollectionItemTests, Search_NothingBetweenTheKeys_ItemHoldsNothing) {
	CollectionItemCounter counter;
	int other = 0;
	fiftyoneDegreesCollectionItem item;
	item.handle = &other;
	item.collection = (const fiftyoneDegreesCollection*)&other;
	uint32_t failAt = UINT32_MAX;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	EXPECT_EQ(-1, fiftyoneDegreesCollectionBinarySearch(
		&counter.collection,
		&item,
		{ 2 },
		{ 1 },
		CollectionKeyType_Integer,
		&failAt,
		compareOrFail,
		exception));
	EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
	EXPECT_EQ(nullptr, item.data.ptr);
	EXPECT_EQ(nullptr, item.handle);
	EXPECT_EQ(nullptr, item.collection);
}

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY

/** Counts the records of a scan. */
static void countRecord(void *state, const byte *record) {
	(void)record;
	(*(uint32_t*)state)++;
}

/**
 * Test that a scan calls the method for each record of a size the buffer
 * holds, and refuses any other size.
 */
TEST(CollectionItemTests, Scan_RecordMustFitTheBuffer) {
	const uint32_t bufferBytes =
		FIFTYONE_DEGREES_COLLECTION_HELD_SCAN_BUFFER_BYTES;
	std::vector<byte> bytes(bufferBytes * 2 + 2);
	std::vector<byte> buffer(bufferBytes);
	FileHandle file("collection-scan-test", bytes.data(), bytes.size(), 1);
	ASSERT_TRUE(file.isOpen());
	const struct {
		uint32_t recordBytes;
		uint32_t count;
		fiftyoneDegreesStatusCode status;
	} cases[] = {
		{ 1, bufferBytes + 1, FIFTYONE_DEGREES_STATUS_SUCCESS },
		{ bufferBytes, 2, FIFTYONE_DEGREES_STATUS_SUCCESS },
		{ 0, 0, FIFTYONE_DEGREES_STATUS_SUCCESS },
		{ 0, 1, FIFTYONE_DEGREES_STATUS_CORRUPT_DATA },
		{ bufferBytes + 1, 1, FIFTYONE_DEGREES_STATUS_CORRUPT_DATA },
		{ UINT32_MAX, 1, FIFTYONE_DEGREES_STATUS_CORRUPT_DATA },
	};
	for (const auto &c : cases) {
		uint32_t records = 0;
		EXPECT_EQ(c.status, fiftyoneDegreesCollectionHeldScan(
			file.getFile(),
			buffer.data(),
			0,
			c.count,
			c.recordBytes,
			countRecord,
			&records)) << c.recordBytes << " bytes";
		EXPECT_EQ(
			c.status == FIFTYONE_DEGREES_STATUS_SUCCESS ? c.count : 0,
			records) << c.recordBytes << " bytes";
	}
}

#endif
