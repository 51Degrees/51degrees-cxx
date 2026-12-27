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

#include "pch.h"
#include <string>
#include <vector>
#include "Allocator.hpp"
#include "Base.hpp"
#include "../../src/common/ConfigBase.hpp"
#include "../../src/common/Exceptions.hpp"

using namespace FiftyoneDegrees::Common;

/** Test class for the temp directories of the C++ configuration. */
class ConfigBaseTest : public Base {
protected:
	fiftyoneDegreesConfigBase config = {
		FIFTYONE_DEGREES_CONFIG_DEFAULT_WITH_INDEX
	};

	/** Checks both the C++ and the C configuration have the directories. */
	void expectDirectories(
		const ConfigBase &wrapper,
		const std::vector<std::string> &expected) {
		EXPECT_EQ(expected, wrapper.getTempDirectories());
		ASSERT_EQ((int)expected.size(), config.tempDirCount);
		for (size_t i = 0; i < expected.size(); i++) {
			EXPECT_EQ(expected[i], config.tempDirs[i]);
		}
	}
};

/**
 * Check that directories can be set more than once, and that setting none
 * leaves none. The base class checks for memory which was not freed.
 */
TEST_F(ConfigBaseTest, TempDirectories_SetAgain) {
	{
		ConfigBase wrapper(&config);
		for (const std::vector<std::string> &directories :
			std::vector<std::vector<std::string>>{
				{ "one" }, { "two", "three" }, {}, { "four" } }) {
			wrapper.setTempDirectories(directories);
			expectDirectories(wrapper, directories);
		}
	}
	EXPECT_EQ(0, config.tempDirCount);
	EXPECT_EQ(nullptr, config.tempDirs);
}

/**
 * Check that the configuration does not free an array of directories which
 * the C configuration already had when others are set.
 */
TEST_F(ConfigBaseTest, TempDirectories_ReplaceThoseOfTheCaller) {
	const char *directories[] = { "caller" };
	config.tempDirs = directories;
	config.tempDirCount = 1;
	ConfigBase wrapper(&config);
	wrapper.setTempDirectories({ "one" });
	expectDirectories(wrapper, { "one" });
	EXPECT_STREQ("caller", directories[0]);
}

/**
 * Check that there is an exception, and no directories, when there is no
 * memory for them.
 */
TEST_F(ConfigBaseTest, TempDirectories_NoMemory) {
	ConfigBase wrapper(&config);
	wrapper.setTempDirectories({ "one" });
	{
		LimitedAllocator allocator(0);
		try {
			wrapper.setTempDirectories({ "two", "three" });
			ADD_FAILURE() << "Set with no memory";
		}
		catch (const StatusCodeException &e) {
			EXPECT_EQ(
				FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
				e.getCode());
		}
	}
	expectDirectories(wrapper, {});
}
