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
#include "StringCollection.hpp"
#include "HeadersContainer.hpp"
#include <cstring>
#include <map>

extern "C" {
#include "../../src/common/headers.h"
#include "../../src/common/fiftyone.h"
}

/**
 * Header test class used to test the functionality of header.c using a string
 * collection built from the StringCollection class.
 */
class HeadersTests : public Base {
protected:
    HeadersContainer container;
    Headers *headers = nullptr;
	/**
	 * Calls the base setup method to enable memory leak checking and memory
	 * allocation checking.
	 */
	void SetUp() {
		Base::SetUp();
	}

	/**
	 * Frees the headers structure and string collection if either were
	 * created. Then calls the base teardown method to check for memory leaks
	 * and compare expected and actual memory allocations.
	 */
	void TearDown() {
        container.Dealloc();
        headers = nullptr;
		Base::TearDown();
	}

	/**
	 * Create an headers structure with the specified capacity and a string
	 * collection constructed by the StringCollection class from the list of
	 * header names provided, using the create method in headers.c. The
	 * expected memory allocation is calculated, and the actual memory
	 * allocation is tracked. The structure is freed automatically after each
	 * test, at which point the expected and actual memory allocation is
	 * checked for equality.
	 */
	void CreateHeaders(
		const char** headersList,
		int headersCount,
		bool expectUpperPrefixedHeaders) {
        container.CreateHeaders(headersList, headersCount, expectUpperPrefixedHeaders);
        headers = container.headers;
	}
};

// ----------------------------------------------------------------------
// Check that header collection creation works properly when passed a
// collection containing a single header
// ----------------------------------------------------------------------
const char* testHeaders_Single[] = {
	"Red"
};

TEST_F(HeadersTests, Single) {
	CreateHeaders(
		testHeaders_Single,
		sizeof(testHeaders_Single) / sizeof(const char*),
		false);
	ASSERT_EQ(1u, headers->count);
	for (uint32_t i = 0; i < headers->count; i++) {
		EXPECT_EQ(true, headers->items[i].isDataSet);
	}

	const char* str = headers->items[0].name;
	EXPECT_STREQ("Red", str);
}

// ----------------------------------------------------------------------
// Check that header collection creation works properly when passed a
// collection containing multiple headers
// ----------------------------------------------------------------------
const char* testHeaders_Multiple[] = {
	"Red",
	"Green",
	"Blue",
	"Yellow",
};

TEST_F(HeadersTests, Multiple) {
	CreateHeaders(
		testHeaders_Multiple,
		sizeof(testHeaders_Multiple) / sizeof(const char*),
		false);

	ASSERT_EQ(4u, headers->count);
	for (uint32_t i = 0; i < headers->count; i++) {
		EXPECT_EQ(true, headers->items[i].isDataSet);
	}

	EXPECT_STREQ("Red", headers->items[0].name);
	EXPECT_STREQ("Green", headers->items[1].name);
	EXPECT_STREQ("Blue", headers->items[2].name);
	EXPECT_STREQ("Yellow", headers->items[3].name);
}

// ----------------------------------------------------------------------
// Check that header collection creation works properly when passed a
// collection containing a single duplicate
// ----------------------------------------------------------------------
const char* testHeaders_SingleDuplicate[] = {
	"Red",
	"Red",
};

TEST_F(HeadersTests, SingleDuplicate) {
	CreateHeaders(
		testHeaders_SingleDuplicate,
		sizeof(testHeaders_SingleDuplicate) / sizeof(const char*),
		false);

	ASSERT_EQ(1u, headers->count);
	for (uint32_t i = 0; i < headers->count; i++) {
		EXPECT_EQ(true, headers->items[i].isDataSet);
	}

	EXPECT_STREQ("Red", headers->items[0].name);
}


// ----------------------------------------------------------------------
// Check that header collection creation works properly when passed a
// collection containing multiple duplicates
// ----------------------------------------------------------------------
const char* testHeaders_MultipleDuplicate[] = {
	"Green",
	"Red",
	"Red",
	"Black",
	"Green"
};

TEST_F(HeadersTests, MultipleDuplicate) {
	CreateHeaders(
		testHeaders_MultipleDuplicate,
		sizeof(testHeaders_MultipleDuplicate) / sizeof(const char*),
		false);

	ASSERT_EQ(3u, headers->count);
	for (uint32_t i = 0; i < headers->count; i++) {
		EXPECT_EQ(true, headers->items[i].isDataSet);
	}

	EXPECT_STREQ("Green", headers->items[0].name);
	EXPECT_STREQ("Red", headers->items[1].name);
	EXPECT_STREQ("Black", headers->items[2].name);
}

// ----------------------------------------------------------------------
// Check that header collection creation works properly when one of
// the headers is an empty string
// ----------------------------------------------------------------------
const char* testHeaders_EmptyString[] = {
	"Green",
	"",
	"Black",
};

TEST_F(HeadersTests, EmptyString) {
	CreateHeaders(
		testHeaders_EmptyString,
		sizeof(testHeaders_EmptyString) / sizeof(const char*),
		false);

	ASSERT_EQ(2u, headers->count);
	for (uint32_t i = 0; i < headers->count; i++) {
		EXPECT_EQ(true, headers->items[i].isDataSet);
	}

	EXPECT_STREQ("Green", headers->items[0].name);
	EXPECT_STREQ("Black", headers->items[1].name);
}

// ----------------------------------------------------------------------
// Check that header collection creation works properly when one of
// the headers is NULL
// ----------------------------------------------------------------------
const char* testHeaders_NullString[] = {
	"Green",
	NULL,
	"Black",
};

TEST_F(HeadersTests, NullString) {
	CreateHeaders(
		testHeaders_NullString,
		sizeof(testHeaders_NullString) / sizeof(const char*),
		false);

	ASSERT_EQ(2u, headers->count);
	for (uint32_t i = 0; i < headers->count; i++) {
		EXPECT_EQ(true, headers->items[i].isDataSet);
	}

	EXPECT_STREQ("Green", headers->items[0].name);
	EXPECT_STREQ("Black", headers->items[1].name);
}

// ----------------------------------------------------------------------
// Check that header collection creation works properly when two of
// the headers are the same text but different case.
// ----------------------------------------------------------------------
const char* testHeaders_Case[] = {
	"Green",
	"green",
	"Black",
};

TEST_F(HeadersTests, CheckCase) {
	CreateHeaders(
		testHeaders_Case,
		sizeof(testHeaders_Case) / sizeof(const char*),
		false);
	ASSERT_EQ(2u, headers->count);
	for (uint32_t i = 0; i < headers->count; i++) {
		EXPECT_EQ(true, headers->items[i].isDataSet);
	}

	EXPECT_STREQ("Green", headers->items[0].name);
	EXPECT_STREQ("Black", headers->items[1].name);
}

// ----------------------------------------------------------------------
// Check that header collection creation works correctly when the
// 'expectUpperPrefixedHeaders' option is enabled.
// ----------------------------------------------------------------------
const char* testHeaders_HttpPrefix[] = {
	"Red",
	"Black",
};

TEST_F(HeadersTests, HttpPrefix) {
	CreateHeaders(
		testHeaders_HttpPrefix,
		sizeof(testHeaders_HttpPrefix) / sizeof(const char*),
		true);

	ASSERT_EQ(0,
		fiftyoneDegreesHeaderGetIndex(
			container.headers,
			"HTTP_Red",
			strlen("HTTP_Red")));
	ASSERT_EQ(1,
		fiftyoneDegreesHeaderGetIndex(
            container.headers,
			"HTTP_Black",
			strlen("HTTP_Black")));
}

TEST_F(HeadersTests, IsHttp) {
    CreateHeaders(
        testHeaders_HttpPrefix,
        sizeof(testHeaders_HttpPrefix) / sizeof(const char*),
        true);
    EXPECT_TRUE(fiftyoneDegreesHeadersIsHttp(container.headers, "HTTP_Red", strlen("HTTP_Red")));
    EXPECT_TRUE(fiftyoneDegreesHeadersIsHttp(container.headers, "Red", strlen("Red")));
}

TEST_F(HeadersTests, IsHttpNoPrefix) {
    CreateHeaders(
        testHeaders_HttpPrefix,
        sizeof(testHeaders_HttpPrefix) / sizeof(const char*),
        false);
    EXPECT_TRUE(fiftyoneDegreesHeadersIsHttp(container.headers, "Red", strlen("Red")));
    EXPECT_FALSE(fiftyoneDegreesHeadersIsHttp(container.headers, "Yellow", strlen("Yellow")));
}

TEST_F(HeadersTests, FromUniqueId) {
    CreateHeaders(
        testHeaders_HttpPrefix,
        sizeof(testHeaders_HttpPrefix) / sizeof(const char*),
        true);
    Header *header = &container.headers->items[0];
    HeaderID uniqueId = header->headerId;
    Header *actual = fiftyoneDegreesHeadersGetHeaderFromUniqueId(container.headers, uniqueId);
    EXPECT_EQ(actual, header);
    EXPECT_NE(actual, nullptr);
    
    Header *shouldBeNull = fiftyoneDegreesHeadersGetHeaderFromUniqueId(container.headers, 123456789);
    EXPECT_EQ(shouldBeNull,nullptr);
}


// ----------------------------------------------------------------------
// Check that header collection creation works correctly when a 
// collection with no headers is passed
// ----------------------------------------------------------------------
// There are no headers, so the list is never read.
const char** testHeaders_None = nullptr;

TEST_F(HeadersTests, None) {
	CreateHeaders(
		testHeaders_None,
		0,
		false);
	ASSERT_EQ(0u, headers->count);
}

// ----------------------------------------------------------------------
// Check that header collection creation construct pseudo headers
// correctly
// ----------------------------------------------------------------------
const char* testHeaders_PseudoHeaders[] = {
	"header1",
	"header2",
	"header3",
	"header1\x1Fheader2",
	"header2\x1Fheader3",
	"header1\x1Fheader2\x1Fheader3"
};

TEST_F(HeadersTests, PseudoHeadersPositive) {
	CreateHeaders(
		testHeaders_PseudoHeaders,
		sizeof(testHeaders_PseudoHeaders) / sizeof(const char*),
		false);
	EXPECT_EQ(6u, headers->count);

	for (uint32_t i = 0; i < headers->count; i++) {
		EXPECT_EQ(true, headers->items[i].isDataSet);
	}

	EXPECT_STREQ("header1", headers->items[0].name);
	EXPECT_EQ(0u, headers->items[0].segmentHeaders->count); // a simple header does not have segments
    EXPECT_EQ(2u, headers->items[0].pseudoHeaders->count); // mentioned in 2 pseudoheaders
    EXPECT_EQ(&headers->items[3], headers->items[0].pseudoHeaders->items[0]);
    EXPECT_EQ(&headers->items[5], headers->items[0].pseudoHeaders->items[1]);

	EXPECT_STREQ("header2", headers->items[1].name);
	EXPECT_EQ(0u, headers->items[1].segmentHeaders->count); // a simple header does not have segments
    EXPECT_EQ(3u, headers->items[1].pseudoHeaders->count); //mentioned in 3 pseudoheaders
    EXPECT_EQ(&headers->items[3], headers->items[1].pseudoHeaders->items[0]);
    EXPECT_EQ(&headers->items[4], headers->items[1].pseudoHeaders->items[1]);
    EXPECT_EQ(&headers->items[5], headers->items[1].pseudoHeaders->items[2]);

	EXPECT_STREQ("header3", headers->items[2].name);
	EXPECT_EQ(0u, headers->items[2].segmentHeaders->count); // a simple header does not have segments
    EXPECT_EQ(2u, headers->items[2].pseudoHeaders->count); // mentioned in 2 pseudoheaders
    EXPECT_EQ(&headers->items[4], headers->items[2].pseudoHeaders->items[0]);
    EXPECT_EQ(&headers->items[5], headers->items[2].pseudoHeaders->items[1]);

	EXPECT_STREQ("header1\x1Fheader2", headers->items[3].name);
	EXPECT_EQ(2u, headers->items[3].segmentHeaders->count);
	EXPECT_EQ(7u, headers->items[3].segmentHeaders->items[0]->nameLength);
	EXPECT_EQ(7u, headers->items[3].segmentHeaders->items[1]->nameLength);
	EXPECT_EQ(0, StringCompareLength(
		"header1", 
		headers->items[3].segmentHeaders->items[0]->name,
		7));
    EXPECT_EQ(&headers->items[0], headers->items[3].segmentHeaders->items[0]);
    
	EXPECT_EQ(0, StringCompareLength(
		"header2",
		headers->items[3].segmentHeaders->items[1]->name,
		7));
    EXPECT_EQ(&headers->items[1], headers->items[3].segmentHeaders->items[1]);

	EXPECT_STREQ("header2\x1Fheader3", headers->items[4].name);
	EXPECT_EQ(2u, headers->items[4].segmentHeaders->count);
	EXPECT_EQ(7u, headers->items[4].segmentHeaders->items[0]->nameLength);
	EXPECT_EQ(7u, headers->items[4].segmentHeaders->items[1]->nameLength);
	EXPECT_EQ(0, StringCompareLength(
		"header2",
		headers->items[4].segmentHeaders->items[0]->name,
		7));
    EXPECT_EQ(&headers->items[1], headers->items[4].segmentHeaders->items[0]);
    EXPECT_EQ(0, StringCompareLength(
		"header3",
		headers->items[4].segmentHeaders->items[1]->name,
		7));
    EXPECT_EQ(&headers->items[2], headers->items[4].segmentHeaders->items[1]);
    

	EXPECT_STREQ("header1\x1Fheader2\x1Fheader3", headers->items[5].name);
	EXPECT_EQ(3u, headers->items[5].segmentHeaders->count);
	EXPECT_EQ(7u, headers->items[5].segmentHeaders->items[0]->nameLength);
	EXPECT_EQ(7u, headers->items[5].segmentHeaders->items[1]->nameLength);
	EXPECT_EQ(7u, headers->items[5].segmentHeaders->items[2]->nameLength);
	
    EXPECT_EQ(0, StringCompareLength(
		"header1",
		headers->items[5].segmentHeaders->items[0]->name,
		7));
    EXPECT_EQ(&headers->items[0], headers->items[5].segmentHeaders->items[0]);
    
	EXPECT_EQ(0, StringCompareLength(
		"header2",
		headers->items[5].segmentHeaders->items[1]->name,
		7));
    EXPECT_EQ(&headers->items[1], headers->items[5].segmentHeaders->items[1]);
    
    EXPECT_EQ(0, StringCompareLength(
		"header3",
		headers->items[5].segmentHeaders->items[2]->name,
		7));
    EXPECT_EQ(&headers->items[2], headers->items[5].segmentHeaders->items[2]);
}

// ----------------------------------------------------------------------
// Check that header collection creation adds headers contained in a
// pseudo header if it is not already present.
// ----------------------------------------------------------------------

const char* testHeaders_PseudoHeadersMissing[] = {
	"header1\x1Fheader2"
};

TEST_F(HeadersTests, PseudoHeadersMissing) {
	CreateHeaders(
		testHeaders_PseudoHeadersMissing,
		sizeof(testHeaders_PseudoHeadersMissing) / sizeof(const char*),
		false);
	EXPECT_EQ(3u, headers->count);

	EXPECT_STREQ("header1\x1Fheader2", headers->items[0].name);
	EXPECT_EQ(true, headers->items[0].isDataSet);
	EXPECT_EQ(2u, headers->items[0].segmentHeaders->count);
	EXPECT_EQ(7u, headers->items[0].segmentHeaders->items[0]->nameLength);
    EXPECT_EQ(1u, headers->items[0].segmentHeaders->items[0]->pseudoHeaders->count);
    EXPECT_EQ(&headers->items[0], headers->items[0].segmentHeaders->items[0]->pseudoHeaders->items[0]);
    
	EXPECT_EQ(7u, headers->items[0].segmentHeaders->items[1]->nameLength);
    EXPECT_EQ(1u, headers->items[0].segmentHeaders->items[1]->pseudoHeaders->count);
    EXPECT_EQ(&headers->items[0], headers->items[0].segmentHeaders->items[1]->pseudoHeaders->items[0]);
    
	EXPECT_EQ(0, StringCompareLength(
		"header1",
		headers->items[0].segmentHeaders->items[0]->name,
		7));
	EXPECT_EQ(0, StringCompareLength(
		"header2",
		headers->items[0].segmentHeaders->items[1]->name,
		7));

	EXPECT_STREQ("header1", headers->items[1].name);
	EXPECT_EQ(false, headers->items[1].isDataSet);
	EXPECT_EQ(1u, headers->items[1].pseudoHeaders->count);
	EXPECT_EQ(headers->items[0].segmentHeaders->items[0], &headers->items[1]);
	

	EXPECT_STREQ("header2", headers->items[2].name);
	EXPECT_EQ(false, headers->items[2].isDataSet);
	EXPECT_EQ(1u, headers->items[2].pseudoHeaders->count);
	EXPECT_EQ(headers->items[0].segmentHeaders->items[1], &headers->items[2]);
}

// ----------------------------------------------------------------------
// Check that header collection creation construct pseudo headers
// correctly when pseudo header contains special cases.
// These special cases are very unlikely to happen but are valid. Thus
// added to test the robustness of the code.
// ----------------------------------------------------------------------

const char* testHeaders_PseudoHeadersSpecialCases[] = {
	"header1",
	"header2",
	"\x1Fheader1",
	"header1\x1F",
	"\x1F\x1F\x1F",
	"header1\x1F\x1Fheader2"
};

TEST_F(HeadersTests, PseudoHeadersSpecialCases) {
	CreateHeaders(
		testHeaders_PseudoHeadersSpecialCases,
		sizeof(testHeaders_PseudoHeaders) / sizeof(const char*),
		false);
	EXPECT_EQ(5u, headers->count);

	for (uint32_t i = 0; i < headers->count; i++) {
		EXPECT_EQ(true, headers->items[i].isDataSet);
	}

	EXPECT_STREQ("header1", headers->items[0].name);
	EXPECT_EQ(0u, headers->items[0].segmentHeaders->count); // simple header
    EXPECT_EQ(3u, headers->items[0].pseudoHeaders->count); // mentioned in 3 pseudoheaders

	EXPECT_STREQ("header2", headers->items[1].name);
	EXPECT_EQ(0u, headers->items[1].segmentHeaders->count); // simple header

	EXPECT_STREQ("\x1Fheader1", headers->items[2].name);
	EXPECT_EQ(1u, headers->items[2].segmentHeaders->count);
	EXPECT_EQ(7u, headers->items[2].segmentHeaders->items[0]->nameLength);
	EXPECT_EQ(0, StringCompareLength(
		"header1",
		headers->items[2].segmentHeaders->items[0]->name,
		7));

    //child parent links:
    EXPECT_EQ(&headers->items[0], headers->items[2].segmentHeaders->items[0]);
    EXPECT_EQ(headers->items[0].pseudoHeaders->items[0], &headers->items[2]);

	EXPECT_STREQ("header1\x1F", headers->items[3].name);
	EXPECT_EQ(1u, headers->items[3].segmentHeaders->count);
	EXPECT_EQ(7u, headers->items[3].segmentHeaders->items[0]->nameLength);
	EXPECT_EQ(0, StringCompareLength(
		"header1",
		headers->items[3].segmentHeaders->items[0]->name,
		7));
    //child parent links:
    EXPECT_EQ(&headers->items[0], headers->items[3].segmentHeaders->items[0]);
    EXPECT_EQ(headers->items[0].pseudoHeaders->items[1], &headers->items[3]);
    

	EXPECT_STREQ("header1\x1F\x1Fheader2", headers->items[4].name);
	EXPECT_EQ(2u, headers->items[4].segmentHeaders->count);
	EXPECT_EQ(7u, headers->items[4].segmentHeaders->items[0]->nameLength);
	EXPECT_EQ(7u, headers->items[4].segmentHeaders->items[1]->nameLength);
	EXPECT_EQ(0, StringCompareLength(
		"header1",
		headers->items[4].segmentHeaders->items[0]->name,
		7));
	EXPECT_EQ(0, StringCompareLength(
		"header2",
		headers->items[4].segmentHeaders->items[1]->name,
		7));
    //child parent links:
    EXPECT_EQ(&headers->items[0], headers->items[4].segmentHeaders->items[0]);
    EXPECT_EQ(headers->items[0].pseudoHeaders->items[2], &headers->items[4]);
}

// ----------------------------------------------------------------------
// Check that each allocation failing in turn while headers with pseudo headers
// are created is reported, and that nothing is left allocated, including when
// the headers are trimmed to the memory they need
// ----------------------------------------------------------------------

/** The allocations made so far by countingMalloc. */
static int mallocCalls = 0;

/** The allocation that fails, counting from one, or zero for none. */
static int mallocFailsOn = 0;

static void* FIFTYONE_DEGREES_CALL_CONV countingMalloc(size_t size) {
	return ++mallocCalls == mallocFailsOn ?
		nullptr : fiftyoneDegreesMemoryTrackingMalloc(size);
}

/**
 * Creates headers from the strings with the allocation failing, freeing any
 * that were created.
 */
static Headers* createWithFailure(
	StringCollection &strings,
	int failsOn,
	fiftyoneDegreesException *exception) {
	mallocCalls = 0;
	mallocFailsOn = failsOn;
	fiftyoneDegreesMalloc = countingMalloc;
	Headers *created = fiftyoneDegreesHeadersCreate(
		false,
		strings.getState(),
		getHeaderUniqueId,
		exception);
	fiftyoneDegreesMalloc = fiftyoneDegreesMemoryTrackingMalloc;
	return created;
}

TEST_F(HeadersTests, PseudoHeaders_EachAllocationFails_FreesAll) {
	fiftyoneDegreesSetUpMemoryTracking();
	{
		StringCollection strings(
			testHeaders_PseudoHeaders,
			sizeof(testHeaders_PseudoHeaders) / sizeof(const char*));
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		Headers *created = createWithFailure(strings, 0, exception);
		const int calls = mallocCalls;
		ASSERT_NE(nullptr, created);
		fiftyoneDegreesHeadersFree(created);
		for (int n = 1; n <= calls; n++) {
			FIFTYONE_DEGREES_EXCEPTION_CLEAR;
			const size_t allocated =
				fiftyoneDegreesMemoryTrackingGetAllocated();
			created = createWithFailure(strings, n, exception);
			EXPECT_EQ(nullptr, created) <<
				"Allocation " << n << " of " << calls;
			EXPECT_EQ(
				FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
				exceptionStatusOr(
					exception,
					FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY)) <<
				"Allocation " << n << " of " << calls;
			if (created != nullptr) {
				fiftyoneDegreesHeadersFree(created);
			}
			EXPECT_EQ(allocated, fiftyoneDegreesMemoryTrackingGetAllocated()) <<
				"Allocation " << n << " of " << calls;
		}
	}
	EXPECT_EQ((size_t)0, fiftyoneDegreesUnsetMemoryTracking());
}

// ----------------------------------------------------------------------
// Check that a header name that cannot be read, on any read, is reported and
// leaves nothing allocated
// ----------------------------------------------------------------------

/** The reads of a name made so far by getHeaderFailing. */
static int getCalls = 0;

/** The read that gives no name, counting from one, or zero for none. */
static int getFailsOn = 0;

/**
 * Gets a header as getHeaderUniqueId does, but with no name on the chosen
 * read, as a data set gives when the name cannot be read.
 */
static long getHeaderFailing(
	void *state,
	uint32_t index,
	fiftyoneDegreesCollectionItem *item) {
	const long id = getHeaderUniqueId(state, index, item);
	if (id >= 0 && ++getCalls == getFailsOn) {
		fiftyoneDegreesDataReset(&item->data);
		item->collection = nullptr;
		item->handle = nullptr;
	}
	return id;
}

TEST_F(HeadersTests, PseudoHeaders_EachNameNotRead_IsReported) {
	fiftyoneDegreesSetUpMemoryTracking();
	{
		StringCollection strings(
			testHeaders_PseudoHeaders,
			sizeof(testHeaders_PseudoHeaders) / sizeof(const char*));
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		getCalls = 0;
		getFailsOn = 0;
		Headers *created = fiftyoneDegreesHeadersCreate(
			false,
			strings.getState(),
			getHeaderFailing,
			exception);
		const int calls = getCalls;
		ASSERT_NE(nullptr, created);
		fiftyoneDegreesHeadersFree(created);
		for (int n = 1; n <= calls; n++) {
			for (const bool withException : { true, false }) {
				FIFTYONE_DEGREES_EXCEPTION_CLEAR;
				getCalls = 0;
				getFailsOn = n;
				created = fiftyoneDegreesHeadersCreate(
					false,
					strings.getState(),
					getHeaderFailing,
					withException ? exception : nullptr);
				EXPECT_EQ(nullptr, created) << "Read " << n << " of " << calls;
				if (withException) {
					EXPECT_EQ(
						FIFTYONE_DEGREES_STATUS_COLLECTION_FAILURE,
						exceptionStatusOr(
							exception,
							FIFTYONE_DEGREES_STATUS_COLLECTION_FAILURE)) <<
						"Read " << n << " of " << calls;
				}
				if (created != nullptr) {
					fiftyoneDegreesHeadersFree(created);
				}
			}
		}
	}
	EXPECT_EQ((size_t)0, fiftyoneDegreesUnsetMemoryTracking());
}

// ----------------------------------------------------------------------
// Check that names differing only in case give one header, which the unique
// id of every one of the names finds, as HTTP field names are
// case-insensitive (RFC 9110 section 5.1)
// ----------------------------------------------------------------------
const char* testHeaders_CaseVariants[] = {
	"x-Device-User-Agent",
	"User-Agent",
	"X-Device-User-Agent",
	"X-DEVICE-USER-AGENT",
};

TEST_F(HeadersTests, CaseVariants_EveryIdFindsOneHeader) {
	CreateHeaders(
		testHeaders_CaseVariants,
		sizeof(testHeaders_CaseVariants) / sizeof(const char*),
		false);
	ASSERT_EQ(2u, headers->count);
	Header *variants = &headers->items[0];
	Header *userAgent = &headers->items[1];
	EXPECT_STREQ("x-Device-User-Agent", variants->name);
	EXPECT_STREQ("User-Agent", userAgent->name);
	EXPECT_EQ(2u, variants->otherHeaderIdsCount);
	EXPECT_EQ(0u, userAgent->otherHeaderIdsCount);
	const uint32_t *ids = container.strings->getState()->offsets;
	for (uint32_t i : { 0u, 2u, 3u }) {
		EXPECT_EQ(
			variants,
			fiftyoneDegreesHeadersGetHeaderFromUniqueId(headers, ids[i])) <<
			testHeaders_CaseVariants[i];
		EXPECT_TRUE(fiftyoneDegreesHeaderHasUniqueId(variants, ids[i])) <<
			testHeaders_CaseVariants[i];
		EXPECT_FALSE(fiftyoneDegreesHeaderHasUniqueId(userAgent, ids[i])) <<
			testHeaders_CaseVariants[i];
	}
	EXPECT_EQ(
		userAgent,
		fiftyoneDegreesHeadersGetHeaderFromUniqueId(headers, ids[1]));
	EXPECT_FALSE(fiftyoneDegreesHeaderHasUniqueId(variants, ids[1]));
}

// ----------------------------------------------------------------------
// Check that a header added for a segment of a pseudo header, which is not
// from the data set, has no unique id
// ----------------------------------------------------------------------
TEST_F(HeadersTests, PseudoHeadersMissing_SegmentHasNoUniqueId) {
	CreateHeaders(
		testHeaders_PseudoHeadersMissing,
		sizeof(testHeaders_PseudoHeadersMissing) / sizeof(const char*),
		false);
	ASSERT_EQ(3u, headers->count);
	for (uint32_t i = 1; i < headers->count; i++) {
		ASSERT_FALSE(headers->items[i].isDataSet);
		EXPECT_FALSE(fiftyoneDegreesHeaderHasUniqueId(
			&headers->items[i],
			headers->items[i].headerId)) << headers->items[i].name;
	}
	EXPECT_EQ(
		&headers->items[0],
		fiftyoneDegreesHeadersGetHeaderFromUniqueId(
			headers,
			container.strings->getState()->offsets[0]));
}

// ----------------------------------------------------------------------
// Check that each allocation failing in turn while headers with names
// differing only in case are created is reported, and that nothing is left
// allocated
// ----------------------------------------------------------------------
TEST_F(HeadersTests, CaseVariants_EachAllocationFails_FreesAll) {
	fiftyoneDegreesSetUpMemoryTracking();
	{
		StringCollection strings(
			testHeaders_CaseVariants,
			sizeof(testHeaders_CaseVariants) / sizeof(const char*));
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		Headers *created = createWithFailure(strings, 0, exception);
		const int calls = mallocCalls;
		ASSERT_NE(nullptr, created);
		fiftyoneDegreesHeadersFree(created);
		for (int n = 1; n <= calls; n++) {
			FIFTYONE_DEGREES_EXCEPTION_CLEAR;
			const size_t allocated =
				fiftyoneDegreesMemoryTrackingGetAllocated();
			created = createWithFailure(strings, n, exception);
			EXPECT_EQ(nullptr, created) <<
				"Allocation " << n << " of " << calls;
			EXPECT_EQ(
				FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
				exceptionStatusOr(
					exception,
					FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY)) <<
				"Allocation " << n << " of " << calls;
			if (created != nullptr) {
				fiftyoneDegreesHeadersFree(created);
			}
			EXPECT_EQ(allocated, fiftyoneDegreesMemoryTrackingGetAllocated()) <<
				"Allocation " << n << " of " << calls;
		}
	}
	EXPECT_EQ((size_t)0, fiftyoneDegreesUnsetMemoryTracking());
}

// ----------------------------------------------------------------------
// Check that a name with one segment and a separator before or after it,
// whose segment is not a name in the data set, gives a header for the name
// and one for the segment, held within the memory allocated for them
// ----------------------------------------------------------------------

/** Bytes after each allocation that must be unchanged when it is freed. */
static const size_t guardLength = 2 * sizeof(fiftyoneDegreesHeader);

/**
 * The value of every byte after an allocation. Zero, so that a header read
 * from those bytes holds no pointer to free.
 */
static const uint8_t guardByte = 0x00;

/** The size asked for by each allocation not yet freed. */
static std::map<void*, size_t> guardedSizes;

/** The allocations freed with a byte after them changed. */
static int guardsChanged = 0;

/**
 * Allocates more memory than asked for and sets the bytes after the size
 * asked for, so that the test can check they are unchanged when the memory
 * is freed.
 */
static void* FIFTYONE_DEGREES_CALL_CONV guardedMalloc(size_t size) {
	uint8_t *allocated = (uint8_t*)fiftyoneDegreesMemoryTrackingMalloc(
		size + guardLength);
	if (allocated != nullptr) {
		memset(allocated + size, guardByte, guardLength);
		guardedSizes[allocated] = size;
	}
	return allocated;
}

/**
 * Counts the allocation if any byte after the size asked for has changed,
 * then frees it.
 */
static void FIFTYONE_DEGREES_CALL_CONV guardedFree(void *pointer) {
	const auto found = guardedSizes.find(pointer);
	if (found != guardedSizes.end()) {
		const uint8_t *guard = (const uint8_t*)pointer + found->second;
		for (size_t i = 0; i < guardLength; i++) {
			if (guard[i] != guardByte) {
				guardsChanged++;
				break;
			}
		}
		guardedSizes.erase(found);
	}
	fiftyoneDegreesMemoryTrackingFree(pointer);
}

TEST_F(HeadersTests, PseudoHeaderWithOneSegment_HeadersFitTheirMemory) {
	const char* names[] = {
		"\x1Fheader1",
		"header1\x1F",
		"\x1F\x1Fheader1\x1F",
	};
	for (const char *name : names) {
		fiftyoneDegreesSetUpMemoryTracking();
		{
			StringCollection strings(&name, 1);
			FIFTYONE_DEGREES_EXCEPTION_CREATE;
			guardsChanged = 0;
			fiftyoneDegreesMalloc = guardedMalloc;
			fiftyoneDegreesFree = guardedFree;
			Headers *created = fiftyoneDegreesHeadersCreate(
				false,
				strings.getState(),
				getHeaderUniqueId,
				exception);
			if (created != nullptr) {
				EXPECT_EQ(2u, created->count) << "Name " << name;
				if (created->count == 2) {
					Header *pseudo = &created->items[0];
					Header *segment = &created->items[1];
					EXPECT_STREQ(name, pseudo->name);
					EXPECT_TRUE(pseudo->isDataSet) << "Name " << name;
					EXPECT_STREQ("header1", segment->name);
					EXPECT_FALSE(segment->isDataSet) << "Name " << name;
					EXPECT_EQ(1u, pseudo->segmentHeaders->count);
					if (pseudo->segmentHeaders->count > 0) {
						EXPECT_EQ(segment, pseudo->segmentHeaders->items[0]);
					}
					EXPECT_EQ(1u, segment->pseudoHeaders->count);
					if (segment->pseudoHeaders->count > 0) {
						EXPECT_EQ(pseudo, segment->pseudoHeaders->items[0]);
					}
				}
				fiftyoneDegreesHeadersFree(created);
			}
			fiftyoneDegreesMalloc = fiftyoneDegreesMemoryTrackingMalloc;
			fiftyoneDegreesFree = fiftyoneDegreesMemoryTrackingFree;
			EXPECT_NE(nullptr, created) << "Name " << name;
			EXPECT_EQ(0, guardsChanged) <<
				"The bytes after an allocation changed for the name " <<
				name;
			EXPECT_TRUE(guardedSizes.empty()) << "Name " << name;
			guardedSizes.clear();
		}
		EXPECT_EQ((size_t)0, fiftyoneDegreesUnsetMemoryTracking());
	}
}
