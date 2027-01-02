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
 * @file IpiLoadFailureTests.cpp
 * @brief Makes each allocation of a load and of a reload fail in turn, with an
 * exception and with none. The status must show the failure, a reload must
 * keep the data set in use, and nothing may be left allocated.
 */

#include "../common/Base.hpp"
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include "Constants.hpp"
#include "../../src/ipi/ipi.h"

/** The free ASN data file, which the data repository's script downloads. */
static const char asnFileName[] = "51Degrees-IPIV4AsnIpiV41.ipi";

/** The allocations made so far by countingMalloc. */
static int mallocCalls = 0;

/** The allocation that fails, counting from one, or zero for none. */
static int mallocFailsOn = 0;

static void* FIFTYONE_DEGREES_CALL_CONV countingMalloc(size_t size) {
	return ++mallocCalls == mallocFailsOn ?
		nullptr : fiftyoneDegreesMemoryTrackingMalloc(size);
}

class IpiLoadFailureTests : public Base {
protected:
	std::vector<unsigned char> data;
	std::string path;

	void SetUp() override {
		Base::SetUp();
		const std::string found = GetFilePath(_dataFolderName, asnFileName);
		if (found.empty()) {
			GTEST_SKIP() << "The file '" << asnFileName << "' was not found. "
				"Run data/get-data-files.sh or .ps1 to download it.";
		}
		FILE *file = nullptr;
		fiftyoneDegreesFileOpen(found.c_str(), &file);
		ASSERT_NE(nullptr, file) << "Could not open '" << found << "'.";
		fseek(file, 0, SEEK_END);
		data.resize((size_t)ftell(file));
		rewind(file);
		const size_t bytes = fread(data.data(), 1, data.size(), file);
		fclose(file);
		ASSERT_EQ(data.size(), bytes) << "Could not read '" << found << "'.";
		path = std::string("ipi-load-failure-") +
			::testing::UnitTest::GetInstance()->current_test_info()->name() +
			".ipi";
		ASSERT_EQ(
			FIFTYONE_DEGREES_STATUS_SUCCESS,
			fiftyoneDegreesFileWrite(path.c_str(), data.data(), data.size()));
	}

	void TearDown() override {
		remove(path.c_str());
		// Released here as the memory check in the base class would otherwise
		// count them as leaks.
		std::vector<unsigned char>().swap(data);
		std::string().swap(path);
		Base::TearDown();
	}

	static void startCounting(int failsOn) {
		mallocCalls = 0;
		mallocFailsOn = failsOn;
		fiftyoneDegreesMalloc = countingMalloc;
	}

	static void stopCounting() {
		fiftyoneDegreesMalloc = fiftyoneDegreesMemoryTrackingMalloc;
	}

	/**
	 * Loads from memory, or from the file, with the allocation failing. A
	 * manager that loaded is freed, and the bytes left allocated are returned
	 * through the pointer.
	 */
	fiftyoneDegreesStatusCode load(
		const bool fromMemory,
		fiftyoneDegreesConfigIpi config,
		const int failsOn,
		fiftyoneDegreesException *exception,
		size_t *left) {
		fiftyoneDegreesResourceManager manager;
		fiftyoneDegreesPropertiesRequired properties =
			fiftyoneDegreesPropertiesDefault;
		fiftyoneDegreesSetUpMemoryTracking();
		startCounting(failsOn);
		const fiftyoneDegreesStatusCode status = fromMemory ?
			fiftyoneDegreesIpiInitManagerFromMemory(
				&manager,
				&config,
				&properties,
				data.data(),
				(fiftyoneDegreesFileOffset)data.size(),
				exception) :
			fiftyoneDegreesIpiInitManagerFromFile(
				&manager,
				&config,
				&properties,
				path.c_str(),
				exception);
		stopCounting();
		if (status == FIFTYONE_DEGREES_STATUS_SUCCESS) {
			fiftyoneDegreesResourceManagerFree(&manager);
		}
		*left = fiftyoneDegreesUnsetMemoryTracking();
		return status;
	}

	/**
	 * Expects every allocation of a load failing in turn to give insufficient
	 * memory as the status, with an exception and with none, and to leave
	 * nothing.
	 */
	void expectEveryLoadFailureReported(
		const bool fromMemory,
		const fiftyoneDegreesConfigIpi &config) {
		size_t left;
		ASSERT_EQ(
			FIFTYONE_DEGREES_STATUS_SUCCESS,
			load(fromMemory, config, 0, nullptr, &left));
		const int calls = mallocCalls;
		ASSERT_EQ((size_t)0, left);
		for (int n = 1; n <= calls; n++) {
			FIFTYONE_DEGREES_EXCEPTION_CREATE;
			EXPECT_EQ(
				FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
				load(fromMemory, config, n, exception, &left)) <<
				"Allocation " << n << " of " << calls;
			EXPECT_EQ(
				FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
				exceptionStatus(exception)) <<
				"Allocation " << n << " of " << calls;
			EXPECT_EQ((size_t)0, left) << "Allocation " << n << " of " << calls;
			EXPECT_EQ(
				FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
				load(fromMemory, config, n, nullptr, &left)) <<
				"Allocation " << n << " of " << calls << " with no exception";
			EXPECT_EQ((size_t)0, left) <<
				"Allocation " << n << " of " << calls << " with no exception";
		}
	}

	/**
	 * Expects every allocation of a reload of the original file failing in
	 * turn to give insufficient memory as the status, with an exception and
	 * with none, to keep the data set in use, and to leave nothing more
	 * allocated.
	 */
	void expectEveryReloadFailureKeepsActive(fiftyoneDegreesConfigIpi config) {
		fiftyoneDegreesResourceManager manager;
		fiftyoneDegreesPropertiesRequired properties =
			fiftyoneDegreesPropertiesDefault;
		fiftyoneDegreesSetUpMemoryTracking();
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		ASSERT_EQ(
			FIFTYONE_DEGREES_STATUS_SUCCESS,
			fiftyoneDegreesIpiInitManagerFromFile(
				&manager,
				&config,
				&properties,
				path.c_str(),
				exception));
		startCounting(0);
		const fiftyoneDegreesStatusCode counted =
			fiftyoneDegreesIpiReloadManagerFromOriginalFile(
				&manager,
				exception);
		stopCounting();
		const int calls = mallocCalls;
		EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, counted);
		for (int n = 1; n <= calls; n++) {
			for (const bool withException : { true, false }) {
				FIFTYONE_DEGREES_EXCEPTION_CLEAR;
				const void *active = (const void*)manager.active;
				const size_t allocated =
					fiftyoneDegreesMemoryTrackingGetAllocated();
				startCounting(n);
				const fiftyoneDegreesStatusCode status =
					fiftyoneDegreesIpiReloadManagerFromOriginalFile(
						&manager,
						withException ? exception : nullptr);
				stopCounting();
				EXPECT_EQ(FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY, status) <<
					"Allocation " << n << " of " << calls <<
					(withException ? "" : " with no exception");
				if (withException) {
					EXPECT_EQ(status, exceptionStatus(exception)) <<
						"Allocation " << n << " of " << calls;
				}
				EXPECT_EQ(active, (const void*)manager.active) <<
					"Allocation " << n << " of " << calls <<
					(withException ? "" : " with no exception");
				EXPECT_EQ(
					allocated,
					fiftyoneDegreesMemoryTrackingGetAllocated()) <<
					"Allocation " << n << " of " << calls <<
					(withException ? "" : " with no exception");
			}
		}
		fiftyoneDegreesResourceManagerFree(&manager);
		EXPECT_EQ((size_t)0, fiftyoneDegreesUnsetMemoryTracking());
	}
};

/**
 * Test a load from memory, which creates the headers, the component list and
 * the components available.
 */
TEST_F(IpiLoadFailureTests, FromMemory_EveryAllocationFails_IsReported) {
	SKIP_WITHOUT_EXCEPTIONS();
	expectEveryLoadFailureReported(true, fiftyoneDegreesIpiInMemoryConfig);
}

/**
 * Test a load from a file in a profile that caches what it reads.
 */
TEST_F(IpiLoadFailureTests, FromFile_Balanced_EveryAllocationFails_IsReported) {
	SKIP_WITHOUT_EXCEPTIONS();
	expectEveryLoadFailureReported(false, fiftyoneDegreesIpiBalancedConfig);
}

/**
 * Test a load from a file in a profile that reads each item from the file
 * when it is needed, so a failed allocation can leave a name unread.
 */
TEST_F(
	IpiLoadFailureTests,
	FromFile_LowMemory_EveryAllocationFails_IsReported) {
	SKIP_WITHOUT_EXCEPTIONS();
	expectEveryLoadFailureReported(false, fiftyoneDegreesIpiLowMemoryConfig);
}

/**
 * Test a reload from a file in a profile that caches what it reads.
 */
TEST_F(
	IpiLoadFailureTests,
	Reload_Balanced_EveryAllocationFails_KeepsActive) {
	SKIP_WITHOUT_EXCEPTIONS();
	expectEveryReloadFailureKeepsActive(fiftyoneDegreesIpiBalancedConfig);
}

/**
 * Test that a cache capacity no cache can have is reported as a fault in the
 * configuration, for a collection of the data set and for those of each graph.
 */
TEST_F(IpiLoadFailureTests, FromFile_CapacityTooLarge_IsInvalidConfig) {
	SKIP_IN_MEMORY_ONLY_BUILD();
	SKIP_WITHOUT_EXCEPTIONS();
	fiftyoneDegreesConfigIpi strings = fiftyoneDegreesIpiLowMemoryConfig;
	strings.strings.capacity = UINT32_MAX;
	strings.strings.concurrency = 1;
	fiftyoneDegreesConfigIpi graph = fiftyoneDegreesIpiLowMemoryConfig;
	graph.graph.capacity = UINT32_MAX;
	graph.graph.concurrency = 1;
	// The cache rounds the capacity up to fill each of its two shards.
	fiftyoneDegreesConfigIpi rounded = fiftyoneDegreesIpiLowMemoryConfig;
	rounded.strings.capacity = INT32_MAX;
	rounded.strings.concurrency = 2;
	for (const auto &config : { strings, graph, rounded }) {
		size_t left;
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		EXPECT_EQ(
			FIFTYONE_DEGREES_STATUS_INVALID_COLLECTION_CONFIG,
			load(false, config, 0, exception, &left));
		EXPECT_EQ(
			FIFTYONE_DEGREES_STATUS_INVALID_COLLECTION_CONFIG,
			exceptionStatus(exception));
		EXPECT_EQ((size_t)0, left);
		EXPECT_EQ(
			FIFTYONE_DEGREES_STATUS_INVALID_COLLECTION_CONFIG,
			load(false, config, 0, nullptr, &left));
		EXPECT_EQ((size_t)0, left);
	}
}

/**
 * Test that a header whose count does not fit its length is reported as
 * corrupt data from memory and from a file, and not as a lack of memory.
 */
TEST_F(IpiLoadFailureTests, CountNotInLength_IsCorruptData) {
#define HEADER(n) { #n, offsetof(fiftyoneDegreesDataSetIpiHeader, n) }
	const struct { const char *name; size_t offset; } headers[] = {
		HEADER(maps),
		HEADER(properties),
		HEADER(values),
		HEADER(graphs),
		HEADER(profileGroups),
		HEADER(propertyTypes),
		HEADER(profileOffsets) };
#undef HEADER
	for (const auto &item : headers) {
		// The header is printed rather than added with SCOPED_TRACE, whose
		// memory the base class's memory check counts.
		printf("Checking %s\n", item.name);
		fiftyoneDegreesCollectionHeader original;
		memcpy(&original, data.data() + item.offset, sizeof(original));
		fiftyoneDegreesCollectionHeader damaged = original;
		damaged.count = damaged.length + 1;
		memcpy(data.data() + item.offset, &damaged, sizeof(damaged));
		ASSERT_EQ(
			FIFTYONE_DEGREES_STATUS_SUCCESS,
			fiftyoneDegreesFileWrite(path.c_str(), data.data(), data.size()));
		size_t left;
		EXPECT_EQ(
			FIFTYONE_DEGREES_STATUS_CORRUPT_DATA,
			load(true, fiftyoneDegreesIpiInMemoryConfig, 0, nullptr, &left));
		EXPECT_EQ((size_t)0, left);
		{
			FIFTYONE_DEGREES_EXCEPTION_CREATE;
			EXPECT_EQ(
				FIFTYONE_DEGREES_STATUS_CORRUPT_DATA,
				load(
					true,
					fiftyoneDegreesIpiInMemoryConfig,
					0,
					exception,
					&left));
			EXPECT_EQ(
				FIFTYONE_DEGREES_STATUS_CORRUPT_DATA,
				exceptionStatusOr(
					exception,
					FIFTYONE_DEGREES_STATUS_CORRUPT_DATA));
		}
		for (const auto &config : {
			fiftyoneDegreesIpiInMemoryConfig,
			fiftyoneDegreesIpiBalancedConfig,
			fiftyoneDegreesIpiLowMemoryConfig }) {
			FIFTYONE_DEGREES_EXCEPTION_CREATE;
			EXPECT_EQ(
				FIFTYONE_DEGREES_STATUS_CORRUPT_DATA,
				load(false, config, 0, exception, &left));
			EXPECT_EQ(
				FIFTYONE_DEGREES_STATUS_CORRUPT_DATA,
				exceptionStatusOr(
					exception,
					FIFTYONE_DEGREES_STATUS_CORRUPT_DATA));
			EXPECT_EQ((size_t)0, left);
		}
		memcpy(data.data() + item.offset, &original, sizeof(original));
	}
}

/**
 * Test that the exception holds the status of an open of a file that is not
 * there, and that an exception the caller has set keeps its own status.
 */
TEST_F(IpiLoadFailureTests, FromFile_Missing_SetsException) {
	ASSERT_EQ(0, remove(path.c_str()));
	size_t left;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_FILE_NOT_FOUND,
		load(false, fiftyoneDegreesIpiBalancedConfig, 0, exception, &left));
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_FILE_NOT_FOUND,
		exceptionStatusOr(
			exception,
			FIFTYONE_DEGREES_STATUS_FILE_NOT_FOUND));
	EXPECT_EQ((size_t)0, left);
#ifndef FIFTYONE_DEGREES_EXCEPTIONS_DISABLED
	FIFTYONE_DEGREES_EXCEPTION_SET(FIFTYONE_DEGREES_STATUS_COLLECTION_FAILURE);
	EXPECT_NE(
		FIFTYONE_DEGREES_STATUS_SUCCESS,
		load(false, fiftyoneDegreesIpiBalancedConfig, 0, exception, &left));
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_COLLECTION_FAILURE,
		exceptionStatus(exception));
#endif
}

#if SIZE_MAX == UINT32_MAX
/**
 * Test that a file larger than a 32 bit process can ask memory for is reported
 * in the status and in the exception. The file is made longer by writing one
 * byte past 4 GiB.
 */
TEST_F(IpiLoadFailureTests, FromFile_TooLargeForMemory_IsReported) {
	{
		std::fstream file(
			path,
			std::ios::binary | std::ios::in | std::ios::out);
		file.seekp((std::streamoff)1 << 32);
		file.put('\0');
		ASSERT_TRUE(file.good());
	}
	size_t left;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_FILE_TOO_LARGE,
		load(false, fiftyoneDegreesIpiInMemoryConfig, 0, exception, &left));
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_FILE_TOO_LARGE,
		exceptionStatusOr(
			exception,
			FIFTYONE_DEGREES_STATUS_FILE_TOO_LARGE));
	EXPECT_EQ((size_t)0, left);
}
#endif
