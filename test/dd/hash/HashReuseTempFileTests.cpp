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
 * @file HashReuseTempFileTests.cpp
 * @brief Loads and reloads a data set while its temporary file is deleted
 * during the load, by an earlier data set that used the same file, or by
 * another load that deletes the files nothing has open.
 */

#include "../../common/pch.h"
#include <filesystem>
#include <string>
#include "../Constants.hpp"
#include "../../common/Base.hpp"
#include "../../../src/dd/hash/hash.h"

namespace {

/** The results that keep the first data set in use. */
fiftyoneDegreesResultsHash* held = nullptr;

/** The allocation that frees the results held, counting from one. */
int freesHeldOn = 0;

/** True to delete the temporary files nothing has open instead. */
bool clearsUnused = false;

/** The data file, and the directory its temporary files are in. */
const char* clearSource = nullptr;
const char* clearDirectory = nullptr;

/** The allocations made so far. */
int mallocCalls = 0;

void freeHeld() {
	fiftyoneDegreesResultsHash* results = held;
	held = nullptr;
	if (results != nullptr) {
		fiftyoneDegreesResultsHashFree(results);
	}
}

/**
 * Frees the results held, and so the first data set, or deletes the unused
 * temporary files, at one allocation.
 */
void* FIFTYONE_DEGREES_CALL_CONV freeingMalloc(size_t size) {
	if (++mallocCalls == freesHeldOn) {
		if (clearsUnused) {
			fiftyoneDegreesFileDeleteUnusedTempFiles(
				clearSource,
				&clearDirectory,
				1,
				4096);
		}
		else {
			freeHeld();
		}
	}
	return fiftyoneDegreesMemoryTrackingMalloc(size);
}

} // namespace

class HashReuseTempFileTests : public Base {
protected:
	std::string source;
	std::string directory;

	void SetUp() override {
		Base::SetUp();
		source = GetFilePath(_dataFolderName, "51Degrees-LiteV4.1.hash");
		if (source.empty()) {
			GTEST_SKIP() << "The data file was not found.";
		}
		// Tests can run at the same time, so each has its own directory.
		directory = std::string("hash-reuse-temp-file-") +
			::testing::UnitTest::GetInstance()->current_test_info()->name();
		std::filesystem::remove_all(directory);
		std::filesystem::create_directory(directory);
	}

	void TearDown() override {
		if (directory.empty() == false) {
			std::error_code error;
			std::filesystem::remove_all(directory, error);
		}
		std::string().swap(source);
		std::string().swap(directory);
		Base::TearDown();
	}

	/** The number of files in the directory for temporary files. */
	int fileCount() {
		int count = 0;
		for (const auto& entry :
			std::filesystem::directory_iterator(directory)) {
			(void)entry;
			count++;
		}
		return count;
	}

	/**
	 * Loads and reloads the file, so that two data sets use one temporary
	 * file, then reloads it again, with the first data set freed at the
	 * allocation given. Returns how many allocations the last reload made.
	 */
	int reloadWhileFreed(int allocation) {
		const char* directories[] = { directory.c_str() };
		fiftyoneDegreesConfigHash config = fiftyoneDegreesHashBalancedTempConfig;
		config.b.b.reuseTempFile = true;
		config.b.b.tempDirs = directories;
		config.b.b.tempDirCount = 1;
		fiftyoneDegreesPropertiesRequired properties =
			fiftyoneDegreesPropertiesDefault;
		fiftyoneDegreesResourceManager manager;
		fiftyoneDegreesSetUpMemoryTracking();
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		const fiftyoneDegreesStatusCode loaded =
			fiftyoneDegreesHashInitManagerFromFile(
				&manager,
				&config,
				&properties,
				source.c_str(),
				exception);
		EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, loaded);
		if (loaded == FIFTYONE_DEGREES_STATUS_SUCCESS) {
			held = fiftyoneDegreesResultsHashCreate(&manager, 1, 0);
			EXPECT_EQ(
				FIFTYONE_DEGREES_STATUS_SUCCESS,
				fiftyoneDegreesHashReloadManagerFromOriginalFile(
					&manager,
					exception));
			EXPECT_EQ(1, fileCount()) << "The temporary file was not reused.";

			mallocCalls = 0;
			freesHeldOn = allocation;
			fiftyoneDegreesMalloc = freeingMalloc;
			EXPECT_EQ(
				FIFTYONE_DEGREES_STATUS_SUCCESS,
				fiftyoneDegreesHashReloadManagerFromOriginalFile(
					&manager,
					exception)) <<
				"The reload failed with the first data set freed at "
				"allocation " << allocation << ".";
			EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
			fiftyoneDegreesMalloc = fiftyoneDegreesMemoryTrackingMalloc;
			freeHeld();
			fiftyoneDegreesResourceManagerFree(&manager);
		}
		EXPECT_EQ(0U, fiftyoneDegreesMemoryTrackingGetAllocated()) <<
			"Memory was left allocated.";
		fiftyoneDegreesUnsetMemoryTracking();
		return mallocCalls;
	}

	/**
	 * Loads the file, which makes a temporary file, with the temporary files
	 * nothing has open deleted at the allocation given, or never if it is
	 * zero. Returns how many allocations the load made.
	 */
	int loadWhileCleared(int allocation) {
		const char* directories[] = { directory.c_str() };
		fiftyoneDegreesConfigHash config = fiftyoneDegreesHashBalancedTempConfig;
		config.b.b.reuseTempFile = false;
		config.b.b.tempDirs = directories;
		config.b.b.tempDirCount = 1;
		fiftyoneDegreesPropertiesRequired properties =
			fiftyoneDegreesPropertiesDefault;
		clearSource = source.c_str();
		clearDirectory = directory.c_str();
		fiftyoneDegreesResourceManager manager;
		fiftyoneDegreesSetUpMemoryTracking();
		mallocCalls = 0;
		freesHeldOn = allocation;
		clearsUnused = true;
		fiftyoneDegreesMalloc = freeingMalloc;
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		const fiftyoneDegreesStatusCode loaded =
			fiftyoneDegreesHashInitManagerFromFile(
				&manager,
				&config,
				&properties,
				source.c_str(),
				exception);
		fiftyoneDegreesMalloc = fiftyoneDegreesMemoryTrackingMalloc;
		clearsUnused = false;
		EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, loaded) <<
			"The load failed with the unused files deleted at allocation " <<
			allocation << ".";
		EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
		if (loaded == FIFTYONE_DEGREES_STATUS_SUCCESS) {
			fiftyoneDegreesResourceManagerFree(&manager);
		}
		EXPECT_EQ(0U, fiftyoneDegreesMemoryTrackingGetAllocated()) <<
			"Memory was left allocated.";
		fiftyoneDegreesUnsetMemoryTracking();
		return mallocCalls;
	}
};

/**
 * The first allocations of a reload are made before the temporary file is
 * chosen, and some after it before the file is opened by name, so the first
 * data set is freed at each of them in turn. A reload that loses the file
 * starts again, and so makes more allocations.
 */
TEST_F(HashReuseTempFileTests, FirstDataSetFreedDuringAReload) {
	const int once = reloadWhileFreed(0);
	int most = 0;
	for (int allocation = 1; allocation <= 24; allocation++) {
		const int made = reloadWhileFreed(allocation);
		ASSERT_GE(made, allocation) << "The results held were never freed.";
		most = made > most ? made : most;
	}
#ifndef _WIN32
	// Windows does not delete a file the other data set has open, so there
	// the reload never loses it.
	// A memory only build allocates nothing between choosing the file and
	// opening it, so there the tests have no allocation to delete it in.
	if (fiftyoneDegreesCollectionGetIsMemoryOnly() == false) {
		EXPECT_LT(once, most) << "No reload lost its temporary file.";
	}
#else
	(void)once;
#endif
}

/**
 * A load deletes the temporary files nothing has open. Here another load does
 * so at each of the first allocations in turn, as the file is first loaded.
 */
TEST_F(HashReuseTempFileTests, UnusedFilesDeletedDuringALoad) {
	const int once = loadWhileCleared(0);
	int most = 0;
	for (int allocation = 1; allocation <= 12; allocation++) {
		const int made = loadWhileCleared(allocation);
		most = made > most ? made : most;
	}
	// A memory only build allocates nothing between choosing the file and
	// opening it, so there the tests have no allocation to delete it in.
	if (fiftyoneDegreesCollectionGetIsMemoryOnly() == false) {
		EXPECT_LT(once, most) << "No load lost its temporary file.";
	}
}
