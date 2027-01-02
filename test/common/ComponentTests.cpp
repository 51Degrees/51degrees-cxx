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
 * @file ComponentTests.cpp
 * @brief Tests the list of components a data set builds from its collection
 * when the list cannot be allocated, and when the collection holds fewer
 * components than the list is asked for and there is no exception. Also tests
 * the headers a component's keys name, including names differing only in
 * case and a key that names no header.
 */

#include "pch.h"
#include <array>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <vector>
#include "Base.hpp"
#include "HeadersContainer.hpp"
#include "TestUtils_SizeManager.hpp"
extern "C" {
#include "../../src/common/fiftyone.h"
#include "../../src/common/collectionKeyTypes.h"
#include "../../src/common/component.h"
#include "../../src/common/evidence.h"
#include "../../src/common/list.h"
}
#include "VariableSizeCollection.hpp"

/** The bytes of a component with no key values, as a data file holds them. */
typedef std::array<unsigned char,
	sizeof(fiftyoneDegreesComponent) -
	sizeof(fiftyoneDegreesComponentKeyValuePair)> ComponentBytes;

/** The components in the collection each test builds. */
static const uint32_t componentCount = 2;

/** How long a call is given on the small collection the tests build. */
static const int ComponentLimitSeconds = 30;

/** The allocations made so far by countingMalloc. */
static int mallocCalls = 0;

/** The allocation that fails, counting from one, or zero for none. */
static int mallocFailsOn = 0;

static void* FIFTYONE_DEGREES_CALL_CONV countingMalloc(size_t size) {
	return ++mallocCalls == mallocFailsOn ?
		nullptr : fiftyoneDegreesMemoryTrackingMalloc(size);
}

class ComponentTests : public Base {
protected:
	/** Gets components numbered from zero, with no key values. */
	static std::vector<ComponentBytes> components() {
		std::vector<ComponentBytes> values(componentCount);
		for (uint32_t i = 0; i < componentCount; i++) {
			values[i].fill(0);
			values[i][0] = (unsigned char)i;
		}
		return values;
	}
};

/**
 * Test that a list that cannot be allocated is reported in the exception, as
 * the method returns nothing.
 */
TEST_F(ComponentTests, InitList_NoMemoryForList_SetsException) {
	fiftyoneDegreesSetUpMemoryTracking();
	{
		VariableSizeCollection<ComponentBytes> collection(components());
		fiftyoneDegreesList list;
		fiftyoneDegreesListReset(&list);
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		mallocCalls = 0;
		mallocFailsOn = 1;
		fiftyoneDegreesMalloc = countingMalloc;
		fiftyoneDegreesComponentInitList(
			collection.getState()->collection,
			&list,
			componentCount,
			exception);
		fiftyoneDegreesMalloc = fiftyoneDegreesMemoryTrackingMalloc;
		EXPECT_EQ(
			FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
			exceptionStatusOr(
				exception,
				FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY));
		EXPECT_EQ((uint32_t)0, list.count);
		fiftyoneDegreesListFree(&list);
	}
	EXPECT_EQ((size_t)0, fiftyoneDegreesUnsetMemoryTracking());
}

/**
 * Test that a collection read out of range with no exception returns null,
 * rather than reading through the null exception to record the failure.
 */
TEST_F(ComponentTests, Get_OutOfRange_NoException_ReturnsNull) {
	VariableSizeCollection<ComponentBytes> collection(components());
	fiftyoneDegreesCollection *components =
		collection.getState()->collection;
	fiftyoneDegreesCollectionItem item;
	fiftyoneDegreesDataReset(&item.data);
	const fiftyoneDegreesCollectionKey key = {
		{ components->size },
		CollectionKeyType_Component,
	};
	EXPECT_EQ(nullptr, components->get(components, &key, &item, nullptr));
}

/**
 * Test that a list asked for more components than the collection holds stops
 * at the end of the collection when there is no exception, and that the list
 * is then short, which is how the caller sees it. With no exception nothing
 * else ends the loop.
 */
TEST_F(ComponentTests, InitList_FewerComponents_NoException_Returns) {
	VariableSizeCollection<ComponentBytes> collection(components());
	fiftyoneDegreesList list;
	fiftyoneDegreesListReset(&list);
	{
		TimeLimit limit(ComponentLimitSeconds);
		fiftyoneDegreesComponentInitList(
			collection.getState()->collection,
			&list,
			componentCount + 1,
			nullptr);
	}
	EXPECT_EQ(componentCount, list.count);
	fiftyoneDegreesListFree(&list);
}

/**
 * Test that the last key value pair of a component is returned, and that the
 * index equal to the count, one past the last pair, returns null and sets the
 * exception.
 */
TEST_F(ComponentTests, GetKeyValuePair_IndexEqualToCount_ReturnsNull) {
	fiftyoneDegreesComponent component = { 0, 0, 0, 1, { 7, 9 } };
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	const fiftyoneDegreesComponentKeyValuePair *pair =
		fiftyoneDegreesComponentGetKeyValuePair(&component, 0, exception);
	ASSERT_NE(nullptr, pair);
	// The component is packed, so the pair can be at any byte, and is
	// copied out before its fields are read.
	fiftyoneDegreesComponentKeyValuePair copy;
	memcpy(&copy, pair, sizeof(copy));
	EXPECT_EQ((uint32_t)7, copy.key);
	EXPECT_EQ((uint32_t)9, copy.value);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_NOT_SET, exceptionStatus(exception));
	pair = fiftyoneDegreesComponentGetKeyValuePair(
		&component,
		component.keyValuesCount,
		exception);
	EXPECT_EQ(nullptr, pair);
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_COLLECTION_INDEX_OUT_OF_RANGE,
		exceptionStatusOr(
			exception,
			FIFTYONE_DEGREES_STATUS_COLLECTION_INDEX_OUT_OF_RANGE));
}

/** Header names, the first and last differing only in case. */
static const char *caseVariantNames[] = {
	"x-Device-User-Agent",
	"User-Agent",
	"X-Device-User-Agent",
};

/** The number of names in caseVariantNames. */
static const int caseVariantNamesCount =
	sizeof(caseVariantNames) / sizeof(const char*);

/**
 * Gets the bytes of a component with a key for each header id, as a data file
 * holds them. The value of each key is its index.
 */
static std::vector<unsigned char> componentWithKeys(
	const std::vector<uint32_t> &keys) {
	const size_t head = offsetof(fiftyoneDegreesComponent, firstKeyValuePair);
	std::vector<unsigned char> bytes(
		head + keys.size() * sizeof(fiftyoneDegreesComponentKeyValuePair),
		0);
	const uint16_t count = (uint16_t)keys.size();
	memcpy(
		bytes.data() + offsetof(fiftyoneDegreesComponent, keyValuesCount),
		&count,
		sizeof(count));
	for (size_t i = 0; i < keys.size(); i++) {
		const fiftyoneDegreesComponentKeyValuePair pair = {
			keys[i],
			(uint32_t)i };
		memcpy(bytes.data() + head + i * sizeof(pair), &pair, sizeof(pair));
	}
	return bytes;
}

/** Records the header of each pair the iteration calls back with. */
static bool recordHeader(
	void *state,
	fiftyoneDegreesEvidenceKeyValuePair *pair) {
	((std::vector<fiftyoneDegreesHeader*>*)state)->push_back(pair->header);
	return true;
}

/**
 * Test that a component whose keys hold the same header name in two cases
 * gets the one header for that name for both keys, and no null entry.
 */
TEST_F(ComponentTests, GetHeaders_CaseVariantKeys_FindOneHeader) {
	HeadersContainer container;
	container.CreateHeaders(caseVariantNames, caseVariantNamesCount, false);
	ASSERT_NE(nullptr, container.headers);
	ASSERT_EQ(2u, container.headers->count);
	fiftyoneDegreesHeader *variants = &container.headers->items[0];
	fiftyoneDegreesHeader *userAgent = &container.headers->items[1];
	const uint32_t *ids = container.strings->getState()->offsets;
	std::vector<unsigned char> bytes =
		componentWithKeys({ ids[0], ids[2], ids[1] });
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	fiftyoneDegreesHeaderPtrs *headers = fiftyoneDegreesComponentGetHeaders(
		(fiftyoneDegreesComponent*)bytes.data(),
		container.headers,
		exception);
	ASSERT_NE(nullptr, headers);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_NOT_SET, exceptionStatus(exception));
	ASSERT_EQ(3u, headers->count);
	EXPECT_EQ(variants, headers->items[0]);
	EXPECT_EQ(variants, headers->items[1]);
	EXPECT_EQ(userAgent, headers->items[2]);
	fiftyoneDegreesFree(headers);
	container.Dealloc();
}

/**
 * Test that evidence is found for every header of a component whose keys hold
 * the same header name in two cases. The pairs have their header set, as
 * detection sets it before it reads the component's headers.
 */
TEST_F(ComponentTests, GetHeaders_CaseVariantKeys_EvidenceFound) {
	HeadersContainer container;
	container.CreateHeaders(caseVariantNames, caseVariantNamesCount, false);
	ASSERT_NE(nullptr, container.headers);
	ASSERT_EQ(2u, container.headers->count);
	fiftyoneDegreesHeader *variants = &container.headers->items[0];
	fiftyoneDegreesHeader *userAgent = &container.headers->items[1];
	const uint32_t *ids = container.strings->getState()->offsets;
	std::vector<unsigned char> bytes =
		componentWithKeys({ ids[0], ids[2], ids[1] });
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	fiftyoneDegreesHeaderPtrs *headers = fiftyoneDegreesComponentGetHeaders(
		(fiftyoneDegreesComponent*)bytes.data(),
		container.headers,
		exception);
	ASSERT_NE(nullptr, headers);
	fiftyoneDegreesEvidenceKeyValuePairArray *evidence =
		fiftyoneDegreesEvidenceCreate(2);
	ASSERT_NE(nullptr, evidence);
	fiftyoneDegreesEvidenceAddString(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		"user-agent",
		"Mozilla/5.0")->header = userAgent;
	fiftyoneDegreesEvidenceAddString(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		"X-DEVICE-USER-AGENT",
		"Device")->header = variants;
	std::vector<fiftyoneDegreesHeader*> found;
	char buffer[64];
	fiftyoneDegreesEvidenceIterateForHeaders(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		headers,
		buffer,
		sizeof(buffer),
		&found,
		recordHeader);
	EXPECT_EQ(
		(std::vector<fiftyoneDegreesHeader*>{ variants, variants, userAgent }),
		found);
	fiftyoneDegreesEvidenceFree(evidence);
	fiftyoneDegreesFree(headers);
	container.Dealloc();
}

/**
 * Test that a component with a key that is the unique id of no header gives
 * no array, with corrupt data in the exception, rather than an array with a
 * null entry, and that nothing is left allocated.
 */
TEST_F(ComponentTests, GetHeaders_KeyNamesNoHeader_ReturnsNull) {
	fiftyoneDegreesSetUpMemoryTracking();
	{
		HeadersContainer container;
		container.CreateHeaders(
			caseVariantNames,
			caseVariantNamesCount,
			false);
		ASSERT_NE(nullptr, container.headers);
		const uint32_t *ids = container.strings->getState()->offsets;
		std::vector<unsigned char> bytes =
			componentWithKeys({ ids[1], UINT32_MAX });
		for (const bool withException : { true, false }) {
			FIFTYONE_DEGREES_EXCEPTION_CREATE;
			fiftyoneDegreesHeaderPtrs *headers =
				fiftyoneDegreesComponentGetHeaders(
					(fiftyoneDegreesComponent*)bytes.data(),
					container.headers,
					withException ? exception : nullptr);
			EXPECT_EQ(nullptr, headers);
			if (withException) {
				EXPECT_EQ(
					FIFTYONE_DEGREES_STATUS_CORRUPT_DATA,
					exceptionStatusOr(
						exception,
						FIFTYONE_DEGREES_STATUS_CORRUPT_DATA));
			}
			if (headers != nullptr) {
				fiftyoneDegreesFree(headers);
			}
		}
		container.Dealloc();
	}
	EXPECT_EQ((size_t)0, fiftyoneDegreesUnsetMemoryTracking());
}
