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

/**
 * @file CollectionItemTests.cpp
 * @brief Tests what a collection gives for an item, and that an item is held
 * only by the caller that is given it.
 */

#include "pch.h"
#include <climits>
#include <cstddef>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "Base.hpp"
#include "FileHandle.hpp"
#include "../../src/common/collection.h"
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
	(void)exception;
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
		EXPECT_EQ(
			FIFTYONE_DEGREES_STATUS_CORRUPT_DATA,
			exceptionStatusOr(exception, FIFTYONE_DEGREES_STATUS_CORRUPT_DATA));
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

/** Where the items of a collection are read from. */
enum ItemSource {
	ITEM_SOURCE_MEMORY,
	ITEM_SOURCE_FILE_LOADED,
	ITEM_SOURCE_FILE,
	ITEM_SOURCE_CACHE,
	ITEM_SOURCE_HELD, // All of the collection held
	ITEM_SOURCE_HELD_FIRST_BYTES, // Only the start of the collection held
};

static const ItemSource itemSources[] = {
	ITEM_SOURCE_MEMORY,
	ITEM_SOURCE_FILE_LOADED,
#ifndef FIFTYONE_DEGREES_MEMORY_ONLY
	ITEM_SOURCE_FILE,
	ITEM_SOURCE_CACHE,
	ITEM_SOURCE_HELD,
	ITEM_SOURCE_HELD_FIRST_BYTES,
#endif
};

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY
/** Bytes held by the source that holds only the start. */
static const uint32_t heldFirstBytes = 4;
#endif

/** Most bytes at the start of an item that say how large it is. */
static const size_t itemHeadBytes = 64;

static void* readVariableItem(
	const fiftyoneDegreesCollectionFile *file,
	const fiftyoneDegreesCollectionKey *key,
	fiftyoneDegreesData *data,
	fiftyoneDegreesException *exception) {
	byte head[itemHeadBytes];
	return fiftyoneDegreesCollectionReadFileVariable(
		file,
		data,
		key,
		head,
		exception);
}

/**
 * A collection over the bytes. The bytes are followed in the file by others
 * that aren't in the collection, and in memory by none.
 */
class ItemCollection {
public:
	fiftyoneDegreesCollection *collection = nullptr;

	ItemCollection(
		const std::vector<byte> &bytes,
		const uint32_t count,
		const ItemSource source)
		: memory(new byte[bytes.size()]) {
		memcpy(memory.get(), bytes.data(), bytes.size());
		fiftyoneDegreesCollectionHeader header;
		header.startPosition = 0;
		header.length = (uint32_t)bytes.size();
		header.count = count;
		if (source == ITEM_SOURCE_MEMORY) {
			fiftyoneDegreesMemoryReader reader;
			reader.startByte = reader.current = memory.get();
			reader.length = (fiftyoneDegreesFileOffset)bytes.size();
			reader.lastByte = reader.startByte + reader.length;
			collection = fiftyoneDegreesCollectionCreateFromMemory(
				&reader,
				header);
			return;
		}
		std::vector<byte> after = bytes;
		after.resize(bytes.size() + 256, 1);
		file.reset(new FileHandle(
			"collection-item-test",
			after.data(),
			after.size(),
			1));
		if (file->isOpen() == false) {
			return;
		}
		fiftyoneDegreesCollectionConfig config = {
			source == ITEM_SOURCE_FILE_LOADED,
			source == ITEM_SOURCE_CACHE ? 2u : 0u,
			(uint16_t)(source == ITEM_SOURCE_CACHE ? 1 : 0) };
		collection = fiftyoneDegreesCollectionCreateFromFile(
			file->getFile(),
			file->getFilePool(),
			&config,
			header,
			count == 0 ?
				readVariableItem : fiftyoneDegreesCollectionReadFileFixed);
#ifndef FIFTYONE_DEGREES_MEMORY_ONLY
		if (collection != nullptr && (
			source == ITEM_SOURCE_HELD ||
			source == ITEM_SOURCE_HELD_FIRST_BYTES)) {
			const uint32_t unitBytes =
				count == 0 ? 1 : (uint32_t)bytes.size() / count;
			fiftyoneDegreesCollectionHeldRange range = {
				0,
				source == ITEM_SOURCE_HELD ?
					(uint32_t)bytes.size() / unitBytes :
					heldFirstBytes / unitBytes,
				nullptr };
			if (range.end == 0) {
				return;
			}
			EXPECT_EQ(
				FIFTYONE_DEGREES_STATUS_SUCCESS,
				fiftyoneDegreesCollectionHeldCreate(
					&collection,
					file->getFile(),
					0,
					unitBytes,
					&range,
					1));
		}
#endif
	}

	~ItemCollection() {
		if (collection != nullptr) {
			collection->freeCollection(collection);
		}
	}

	/**
	 * Expects the status for the item, and that it holds bytes from the
	 * collection when it is given and nothing when it isn't.
	 */
	void expect(
		const uint32_t indexOrOffset,
		const fiftyoneDegreesCollectionKeyType *keyType,
		const fiftyoneDegreesStatusCode status,
		const uint32_t itemBytes,
		const std::string &message) {
		ASSERT_NE(nullptr, collection) << message;
		const uint32_t start = collection->elementSize > 0 ?
			indexOrOffset * collection->elementSize : indexOrOffset;
		fiftyoneDegreesCollectionItem item;
		fiftyoneDegreesDataReset(&item.data);
		item.handle = NULL;
		item.collection = NULL;
		const fiftyoneDegreesCollectionKey key = {
			{ indexOrOffset },
			keyType };
		for (int i = 0; i < 2; i++) {
			FIFTYONE_DEGREES_EXCEPTION_CREATE;
			const void *ptr =
				collection->get(collection, &key, &item, exception);
			EXPECT_EQ(status, exceptionStatusOr(exception, status)) << message;
			if (status == FIFTYONE_DEGREES_STATUS_NOT_SET) {
				ASSERT_NE(nullptr, ptr) << message;
				EXPECT_EQ(0, memcmp(memory.get() + start, ptr, itemBytes)) <<
					message;
				FIFTYONE_DEGREES_COLLECTION_RELEASE(collection, &item);
			}
			else {
				EXPECT_EQ(nullptr, ptr) << message;
				EXPECT_EQ(nullptr, item.data.ptr) << message;
				EXPECT_EQ(nullptr, item.handle) << message;
			}
		}
		// The same with no exception for the failure to be set in.
		if (status != FIFTYONE_DEGREES_STATUS_NOT_SET) {
			EXPECT_EQ(nullptr, collection->get(
				collection,
				&key,
				&item,
				NULL)) << message;
		}
	}

private:
	std::unique_ptr<byte[]> memory;
	std::unique_ptr<FileHandle> file;
};

/** Gets the bytes of integers, in the order of the platform. */
static std::vector<byte> bytesOf(const std::vector<uint32_t> &integers) {
	std::vector<byte> bytes(integers.size() * sizeof(uint32_t));
	memcpy(bytes.data(), integers.data(), bytes.size());
	return bytes;
}

/**
 * Test that a string is given only when it ends with a null inside the
 * collection.
 */
TEST(CollectionItemTests, String_MustEndInTheCollection) {
	const fiftyoneDegreesStatusCode given = FIFTYONE_DEGREES_STATUS_NOT_SET;
	const fiftyoneDegreesStatusCode refused =
		FIFTYONE_DEGREES_STATUS_CORRUPT_DATA;
	const std::vector<byte> bytes = {
		4, 0, 'a', 'b', 'c', 0, // 0: "abc"
		1, 0, 0, // 6: ""
		2, 0, 'd', 'e', // 9: no null at the end of its size
		0, 0, // 13: no size at all
		3, 0, 'f', 0, // 15: one byte more than there is
	};
	const struct {
		uint32_t offset;
		fiftyoneDegreesStatusCode status;
		uint32_t itemBytes;
	} cases[] = {
		{ 0, given, 6 },
		{ 6, given, 3 },
		{ 9, refused, 0 },
		{ 13, refused, 0 },
		{ 15, refused, 0 },
		{ 17, refused, 0 }, // a size far larger than the collection
		{ 18, refused, 0 }, // only half of a size
		{ 19, FIFTYONE_DEGREES_STATUS_COLLECTION_OFFSET_OUT_OF_RANGE, 0 },
		{ UINT32_MAX, FIFTYONE_DEGREES_STATUS_COLLECTION_OFFSET_OUT_OF_RANGE,
			0 },
	};
	for (const ItemSource source : itemSources) {
		ItemCollection items(bytes, 0, source);
		for (const auto &c : cases) {
			items.expect(
				c.offset,
				CollectionKeyType_String,
				c.status,
				c.itemBytes,
				"Source " + std::to_string(source) + " offset " +
					std::to_string(c.offset));
		}
	}
}

/**
 * Test that the bytes of a stored value are given only when all of them are
 * in the collection, and that they need no null.
 */
TEST(CollectionItemTests, ByteArray_MustEndInTheCollection) {
	const std::vector<byte> bytes = {
		0, 0, // 0: no bytes
		4, 0, 1, 2, 3, 4, // 2: four bytes
		2, 0, 5, // 8: one byte more than there is
	};
	for (const ItemSource source : itemSources) {
		ItemCollection items(bytes, 0, source);
		const std::string message = "Source " + std::to_string(source);
		items.expect(0, CollectionKeyType_WKB,
			FIFTYONE_DEGREES_STATUS_NOT_SET, 2, message);
		items.expect(2, CollectionKeyType_IPAddress,
			FIFTYONE_DEGREES_STATUS_NOT_SET, 6, message);
		items.expect(8, CollectionKeyType_WKB_R,
			FIFTYONE_DEGREES_STATUS_CORRUPT_DATA, 0, message);
	}
}

/**
 * Test that each type read from the same offset has all of its own bytes,
 * whichever of them was read first.
 */
TEST(CollectionItemTests, SameOffset_EachTypeHasItsOwnBytes) {
	const std::vector<byte> bytes = {
		14, 0, 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l',
		'm', 0 };
	const struct {
		const fiftyoneDegreesCollectionKeyType *keyType;
		uint32_t itemBytes;
	} types[] = {
		{ CollectionKeyType_Byte, 1 },
		{ CollectionKeyType_Azimuth, 2 },
		{ CollectionKeyType_Integer, 4 },
		{ CollectionKeyType_String, 16 },
		{ CollectionKeyType_WKB, 16 },
	};
	for (const ItemSource source : itemSources) {
		for (const auto &first : types) {
			for (const auto &second : types) {
				ItemCollection items(bytes, 0, source);
				const std::string message = "Source " +
					std::to_string(source) + " types " +
					std::to_string(first.keyType->valueType) + " and " +
					std::to_string(second.keyType->valueType);
				for (const auto &type : { first, second, first }) {
					items.expect(0, type.keyType,
						FIFTYONE_DEGREES_STATUS_NOT_SET,
						type.itemBytes, message);
				}
			}
		}
	}
}

/**
 * Test that a profile is given only when all of its values are in the
 * collection, including when its count is too large for its size in bytes to
 * be stored.
 */
TEST(CollectionItemTests, Profile_MustEndInTheCollection) {
	const uint32_t profileBytes = (uint32_t)sizeof(fiftyoneDegreesProfile);
	for (const uint32_t count : {
		0u, 2u, 3u, 0x3FFFFFFDu, 0x40000000u, UINT32_MAX }) {
		// A reduced data file has a smaller type for the count.
		const fiftyoneDegreesProfileValuesCountType stored =
			(fiftyoneDegreesProfileValuesCountType)count;
		if (stored != count) {
			continue;
		}
		std::vector<byte> bytes(profileBytes + 2 * sizeof(uint32_t), 0);
		memcpy(
			bytes.data() + offsetof(fiftyoneDegreesProfile, valueCount),
			&stored,
			sizeof(stored));
		for (const ItemSource source : itemSources) {
			ItemCollection items(bytes, 0, source);
			items.expect(
				0,
				CollectionKeyType_Profile,
				count <= 2 ?
					FIFTYONE_DEGREES_STATUS_NOT_SET :
					FIFTYONE_DEGREES_STATUS_CORRUPT_DATA,
				count <= 2 ?
					profileBytes + count * (uint32_t)sizeof(uint32_t) : 0,
				"Source " + std::to_string(source) + " count " +
					std::to_string(count));
		}
	}
}

/**
 * Test that an item of a type larger than the items of the collection isn't
 * given, as when the count in a data file is larger than it should be.
 */
TEST(CollectionItemTests, Fixed_TypeMustFitTheItems) {
	const std::vector<byte> bytes = bytesOf({ 1, 2, 3, 4 });
	const struct {
		uint32_t count;
		const fiftyoneDegreesCollectionKeyType *keyType;
		fiftyoneDegreesStatusCode status;
	} cases[] = {
		{ 4, CollectionKeyType_Integer, FIFTYONE_DEGREES_STATUS_NOT_SET },
		{ 2, CollectionKeyType_Integer, FIFTYONE_DEGREES_STATUS_NOT_SET },
		{ 4, CollectionKeyType_Byte, FIFTYONE_DEGREES_STATUS_NOT_SET },
		{ 8, CollectionKeyType_Integer, FIFTYONE_DEGREES_STATUS_CORRUPT_DATA },
		{ 4, CollectionKeyType_Property, FIFTYONE_DEGREES_STATUS_CORRUPT_DATA },
	};
	for (const ItemSource source : itemSources) {
		if (source == ITEM_SOURCE_HELD_FIRST_BYTES) {
			continue;
		}
		for (const auto &c : cases) {
			ItemCollection items(bytes, c.count, source);
			for (const uint32_t index : { 0u, 1u, c.count - 1 }) {
				items.expect(
					index,
					c.keyType,
					c.status,
					c.keyType->initialBytesCount,
					"Source " + std::to_string(source) + " count " +
						std::to_string(c.count) + " index " +
						std::to_string(index));
			}
		}
	}
}

/**
 * Test that a collection of single bytes is read in runs that end inside it.
 */
TEST(CollectionItemTests, Fixed_RunOfBytesMustEndInTheCollection) {
	const std::vector<byte> bytes = bytesOf({ 1, 2, 3, 4 });
	const uint32_t count = (uint32_t)bytes.size();
	for (const ItemSource source : itemSources) {
		ItemCollection items(bytes, count, source);
		const std::string message = "Source " + std::to_string(source);
		for (const uint32_t index : { 0u, 1u, 2u, count - 4 }) {
			items.expect(index, CollectionKeyType_Integer,
				FIFTYONE_DEGREES_STATUS_NOT_SET, 4, message);
		}
		for (const uint32_t index : { count - 3, count - 1 }) {
			items.expect(index, CollectionKeyType_Integer,
				FIFTYONE_DEGREES_STATUS_CORRUPT_DATA, 0, message);
		}
		items.expect(count - 1, CollectionKeyType_Byte,
			FIFTYONE_DEGREES_STATUS_NOT_SET, 1, message);
	}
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
