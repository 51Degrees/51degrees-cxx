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
 * @file DataSetReloadTests.cpp
 * @brief Reloads a data set while it is being reloaded, at chosen points, with
 * a data set whose init and free methods the test owns.
 */

#include "pch.h"
#include <vector>
#include "../../src/common/config.h"
#include "../../src/common/exceptions.h"
#include "../../src/common/file.h"
#include "../../src/common/headers.h"
#include "../../src/common/indices.h"
#include "../../src/common/memory.h"
#include "../../src/common/overrides.h"
#include "../../src/common/properties.h"
#include "../../src/common/resource.h"
extern "C" {
#include "../../src/common/dataset.h"
}

/** The data sets, in the order they are created. */
enum ReloadOrder { FIRST, SECOND, THIRD, FOURTH, ORDER_COUNT };

struct ReloadDataSet {
	fiftyoneDegreesDataSetBase b; // First, as the reload methods need
	int order;
};

/** State of the test that is running, as the methods are given none. */
static struct {
	fiftyoneDegreesResourceManager manager;
	bool fromFile;
	bool keepMemory; // Frees a data set's memory at the end of the test
	int created;
	int freed[ORDER_COUNT];
	fiftyoneDegreesStatusCode status[ORDER_COUNT];
	std::vector<ReloadDataSet*> kept;
} test;

static void reload(int order);

/** Has another data set come into use while the second is initialised. */
static fiftyoneDegreesStatusCode initDataSet(ReloadDataSet *dataSet) {
	fiftyoneDegreesDataSetReset(&dataSet->b);
	dataSet->order = test.created++;
	if (dataSet->order == SECOND) {
		reload(THIRD);
	}
	return FIFTYONE_DEGREES_STATUS_SUCCESS;
}

static fiftyoneDegreesStatusCode initFromMemory(
	void *dataSet,
	const void*,
	fiftyoneDegreesPropertiesRequired*,
	void*,
	fiftyoneDegreesFileOffset,
	fiftyoneDegreesException*) {
	return initDataSet((ReloadDataSet*)dataSet);
}

static fiftyoneDegreesStatusCode initFromFile(
	void *dataSet,
	const void*,
	fiftyoneDegreesPropertiesRequired*,
	const char*,
	fiftyoneDegreesException*) {
	return initDataSet((ReloadDataSet*)dataSet);
}

/**
 * The third data set is freed when the second replaces it, which is before
 * the reload of the second returns. Reloading then replaces the second, which
 * nothing uses, so it is freed at once.
 */
static void freeDataSet(void *pointer) {
	ReloadDataSet * const dataSet = (ReloadDataSet*)pointer;
	const int order = dataSet->order;
	test.freed[order]++;
	fiftyoneDegreesDataSetReset(&dataSet->b);
	if (test.keepMemory) {
		if (test.freed[order] == 1) {
			test.kept.push_back(dataSet);
		}
	}
	else {
		fiftyoneDegreesFree(dataSet);
	}
	if (order == THIRD) {
		reload(FOURTH);
	}
}

static void reload(const int order) {
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	test.status[order] = test.fromFile ?
		fiftyoneDegreesDataSetReloadManagerFromFile(
			&test.manager,
			"",
			sizeof(ReloadDataSet),
			initFromFile,
			freeDataSet,
			exception) :
		fiftyoneDegreesDataSetReloadManagerFromMemory(
			&test.manager,
			nullptr,
			0,
			sizeof(ReloadDataSet),
			initFromMemory,
			freeDataSet,
			exception);
}

/** From a file or from memory, and keeping the memory freed or not. */
class DataSetReloadTests :
	public ::testing::TestWithParam<std::tuple<bool, bool>> {};

/**
 * Test that a reload worked, and that each data set is freed once, when the
 * data set it brought into use is replaced and freed before it returns.
 */
TEST_P(DataSetReloadTests, ReplacedBeforeItReturns_IsFreedOnce) {
	test.fromFile = std::get<0>(GetParam());
	test.keepMemory = std::get<1>(GetParam());
	test.created = FIRST;
	test.kept.clear();
	for (int i = FIRST; i < ORDER_COUNT; i++) {
		test.freed[i] = 0;
		test.status[i] = FIFTYONE_DEGREES_STATUS_NOT_SET;
	}
	ReloadDataSet *first =
		(ReloadDataSet*)fiftyoneDegreesMalloc(sizeof(ReloadDataSet));
	ASSERT_NE(nullptr, first);
	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, initDataSet(first));
	fiftyoneDegreesResourceManagerInit(
		&test.manager,
		first,
		&first->b.handle,
		freeDataSet);
	ASSERT_NE(nullptr, first->b.handle);

	reload(SECOND);

	EXPECT_EQ(ORDER_COUNT, test.created);
	for (int i = SECOND; i < ORDER_COUNT; i++) {
		EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, test.status[i]) << i;
	}
	for (int i = FIRST; i < FOURTH; i++) {
		EXPECT_EQ(1, test.freed[i]) << i;
	}
	EXPECT_EQ(0, test.freed[FOURTH]) << "The last one is still in use.";
	fiftyoneDegreesDataSetBase * const inUse =
		fiftyoneDegreesDataSetGet(&test.manager);
	EXPECT_EQ(FOURTH, ((ReloadDataSet*)inUse)->order);
	fiftyoneDegreesDataSetRelease(inUse);
	fiftyoneDegreesResourceManagerFree(&test.manager);
	EXPECT_EQ(1, test.freed[FOURTH]);
	for (ReloadDataSet *dataSet : test.kept) {
		fiftyoneDegreesFree(dataSet);
	}
}

INSTANTIATE_TEST_SUITE_P(
	Sources,
	DataSetReloadTests,
	::testing::Combine(::testing::Bool(), ::testing::Bool()));
