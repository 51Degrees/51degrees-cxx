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
 * @file CollectionExtentTests.cpp
 * @brief Tests that a collection the file or the memory is too short to hold
 * is not created, however the collection is configured, nor is one whose count
 * doesn't match its length, and that a header is not read past the end of the
 * memory.
 */

#include "pch.h"
#include <cstring>
#include <vector>
#include "Base.hpp"
#include "FileHandle.hpp"
#include "../../src/common/collection.h"

/** The bytes the collection in each test declares, being four values. */
static const uint32_t declaredBytes = 16;

/** Each way a collection can be configured, in memory, on file, and cached. */
static const fiftyoneDegreesCollectionConfig configs[] = {
	{ true, 0, 0 },
	{ false, 0, 0 },
	{ false, 2, 1 },
};

class CollectionExtentTests : public Base {
protected:
	/**
	 * Gets the bytes of a collection, being the length it declares followed
	 * by only the number of bytes given.
	 */
	static std::vector<unsigned char> collectionBytes(const uint32_t present) {
		std::vector<unsigned char> bytes(sizeof(uint32_t) + present, 1);
		memcpy(bytes.data(), &declaredBytes, sizeof(uint32_t));
		return bytes;
	}

	/**
	 * True if a collection is created from a file holding the bytes, with
	 * the configuration given.
	 */
	static bool isCreatedFromFile(
		std::vector<unsigned char> bytes,
		const fiftyoneDegreesCollectionConfig &config) {
		FileHandle file(
			"collection-extent-test",
			bytes.data(),
			bytes.size(),
			1);
		if (file.isOpen() == false) {
			// The helper has already failed the test with the file name.
			return false;
		}
		fseek(file.getFile(), 0, SEEK_SET);
		fiftyoneDegreesCollection *collection =
			fiftyoneDegreesCollectionCreateFromFile(
				file.getFile(),
				file.getFilePool(),
				&config,
				fiftyoneDegreesCollectionHeaderFromFile(
					file.getFile(),
					sizeof(uint32_t),
					false),
				fiftyoneDegreesCollectionReadFileFixed);
		if (collection == nullptr) {
			return false;
		}
		collection->freeCollection(collection);
		return true;
	}
};

/**
 * Test that a collection the file holds all of is created in each
 * configuration.
 */
TEST_F(CollectionExtentTests, FromFile_Whole_IsCreated) {
	for (const fiftyoneDegreesCollectionConfig &config : configs) {
		EXPECT_TRUE(isCreatedFromFile(collectionBytes(declaredBytes), config))
			<< "Loaded " << config.loaded << ", capacity " << config.capacity;
	}
}

/**
 * Test that a collection the file is too short to hold is not created in
 * any configuration, half way and one byte short of its end.
 */
TEST_F(CollectionExtentTests, FromFile_Short_IsNotCreated) {
	for (const fiftyoneDegreesCollectionConfig &config : configs) {
		for (const uint32_t present : { declaredBytes / 2, declaredBytes - 1 }) {
			EXPECT_FALSE(isCreatedFromFile(collectionBytes(present), config))
				<< "Loaded " << config.loaded << ", capacity " <<
				config.capacity << ", " << present << " bytes present";
		}
	}
}

/**
 * Test that a collection the memory is too short to hold is not created.
 */
TEST_F(CollectionExtentTests, FromMemory_Short_IsNotCreated) {
	std::vector<unsigned char> bytes = collectionBytes(declaredBytes - 1);
	fiftyoneDegreesMemoryReader reader;
	reader.startByte = reader.current = bytes.data();
	reader.length = (fiftyoneDegreesFileOffset)bytes.size();
	reader.lastByte = reader.startByte + reader.length;
	fiftyoneDegreesCollection *collection =
		fiftyoneDegreesCollectionCreateFromMemory(
			&reader,
			fiftyoneDegreesCollectionHeaderFromMemory(
				&reader,
				sizeof(uint32_t),
				false));
	EXPECT_EQ(nullptr, collection);
	if (collection != nullptr) {
		collection->freeCollection(collection);
	}
}

/**
 * Test that a header the memory has too few bytes left for is read as no
 * collection, without reading the bytes beyond the end or moving past it.
 */
TEST_F(CollectionExtentTests, HeaderFromMemory_PastTheEnd_IsEmpty) {
	// The bytes after the end are set, so a read past it would show.
	unsigned char bytes[2 * sizeof(uint32_t)];
	memset(bytes, 0xFF, sizeof(bytes));
	fiftyoneDegreesMemoryReader reader;
	reader.startByte = reader.current = bytes;
	reader.length = (fiftyoneDegreesFileOffset)(sizeof(uint32_t) - 1);
	reader.lastByte = reader.startByte + reader.length;
	const fiftyoneDegreesCollectionHeader header =
		fiftyoneDegreesCollectionHeaderFromMemory(
			&reader,
			sizeof(uint32_t),
			false);
	EXPECT_EQ((uint32_t)0, header.length);
	EXPECT_EQ((uint32_t)0, header.count);
	EXPECT_EQ((fiftyoneDegreesFileOffsetUnsigned)0, header.startPosition);
	EXPECT_EQ(reader.startByte, reader.current);
}

/** The status of a header and the collection it can create. */
struct HeaderCase {
	uint32_t length;
	uint32_t count;
	bool created;
};

/**
 * Lengths and counts for sixteen bytes. A count of zero is a collection whose
 * items each have their own size.
 */
static const HeaderCase headerCases[] = {
	{ 16, 4, true },
	{ 16, 1, true },
	{ 16, 16, true },
	{ 12, 3, true },
	{ 16, 0, true },
	{ 0, 0, true },
	{ 16, 5, false },
	{ 16, 3, false },
	{ 16, 17, false },
	{ 16, 1048576, false },
	{ 16, UINT32_MAX, false },
	{ 0, 1, false },
	{ 17, 0, false },
	{ UINT32_MAX, 0, false },
	{ UINT32_MAX, 1, false },
};

/**
 * Test that a collection is created only when its length is a whole number of
 * the items its count says it has, from memory.
 */
TEST_F(CollectionExtentTests, FromMemory_CountMustMatchTheLength) {
	std::vector<unsigned char> bytes(declaredBytes, 1);
	for (const HeaderCase &c : headerCases) {
		fiftyoneDegreesMemoryReader reader;
		reader.startByte = reader.current = bytes.data();
		reader.length = (fiftyoneDegreesFileOffset)bytes.size();
		reader.lastByte = reader.startByte + reader.length;
		fiftyoneDegreesCollectionHeader header;
		header.startPosition = 0;
		header.length = c.length;
		header.count = c.count;
		fiftyoneDegreesCollection *collection =
			fiftyoneDegreesCollectionCreateFromMemory(&reader, header);
		EXPECT_EQ(c.created, collection != nullptr) <<
			"Length " << c.length << " count " << c.count;
		if (collection != nullptr) {
			EXPECT_EQ(c.length, collection->size);
			EXPECT_EQ(c.count, collection->count);
			EXPECT_EQ(reader.startByte + c.length, reader.current);
			collection->freeCollection(collection);
		}
	}
}

/**
 * Test that a collection is created only when its length is a whole number of
 * the items its count says it has, from a file in each configuration.
 */
TEST_F(CollectionExtentTests, FromFile_CountMustMatchTheLength) {
	std::vector<unsigned char> bytes(declaredBytes, 1);
	FileHandle file("collection-count-test", bytes.data(), bytes.size(), 1);
	ASSERT_TRUE(file.isOpen());
	for (const fiftyoneDegreesCollectionConfig &config : configs) {
		for (const HeaderCase &c : headerCases) {
			if (c.length == 0 && c.created) {
				// Whether no bytes can be allocated depends on the platform.
				continue;
			}
			fiftyoneDegreesCollectionHeader header;
			header.startPosition = 0;
			header.length = c.length;
			header.count = c.count;
			fiftyoneDegreesCollection *collection =
				fiftyoneDegreesCollectionCreateFromFile(
					file.getFile(),
					file.getFilePool(),
					&config,
					header,
					fiftyoneDegreesCollectionReadFileFixed);
			EXPECT_EQ(c.created, collection != nullptr) <<
				"Loaded " << config.loaded << ", capacity " <<
				config.capacity << ", length " << c.length << ", count " <<
				c.count;
			if (collection != nullptr) {
				collection->freeCollection(collection);
			}
		}
	}
}

/**
 * Test that a header with more items than its length can store has the
 * longest length, rather than a short one, from a file and from memory.
 */
TEST_F(CollectionExtentTests, Header_LengthOfTheItemsIsNotCutShort) {
	const struct {
		uint32_t count;
		uint32_t length;
	} cases[] = {
		{ 4, 16 },
		{ 0x3FFFFFFF, 0xFFFFFFFC },
		{ 0x40000000, UINT32_MAX },
		{ 0x40000001, UINT32_MAX },
		{ UINT32_MAX, UINT32_MAX },
	};
	for (const auto &c : cases) {
		unsigned char bytes[2 * sizeof(uint32_t)] = { 0 };
		memcpy(bytes, &c.count, sizeof(c.count));
		fiftyoneDegreesMemoryReader reader;
		reader.startByte = reader.current = bytes;
		reader.length = (fiftyoneDegreesFileOffset)sizeof(bytes);
		reader.lastByte = reader.startByte + reader.length;
		fiftyoneDegreesCollectionHeader header =
			fiftyoneDegreesCollectionHeaderFromMemory(
				&reader,
				sizeof(uint32_t),
				true);
		EXPECT_EQ(c.count, header.count);
		EXPECT_EQ(c.length, header.length);
		FileHandle file("collection-header-test", bytes, sizeof(bytes), 1);
		ASSERT_TRUE(file.isOpen());
		fseek(file.getFile(), 0, SEEK_SET);
		header = fiftyoneDegreesCollectionHeaderFromFile(
			file.getFile(),
			sizeof(uint32_t),
			true);
		EXPECT_EQ(c.count, header.count);
		EXPECT_EQ(c.length, header.length);
	}
}
