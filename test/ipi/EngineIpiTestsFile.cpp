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

#include "EngineIpIntelligenceTests.hpp"

class EngineIpiTestsFile : public EngineIpIntelligenceTests {
public:
	EngineIpiTestsFile(
		ConfigIpi *config,
		RequiredPropertiesConfig *properties,
		const char *dataDirectory,
		const char * const *ipiFileNames,
		int ipiFileNamesLength,
		const char *evidenceFileName)
		: EngineIpIntelligenceTests(
			config, 
			properties, 
			dataDirectory,
			ipiFileNames, 
			ipiFileNamesLength,
			evidenceFileName) {
	};
	void SetUp() override {
		EngineIpIntelligenceTests::SetUp();
		if (isStopped()) {
			return;
		}
		engine = new EngineIpi(fullName, config, requiredProperties);
	};
	void TearDown() override {
		EngineIpIntelligenceTests::TearDown();
	};
	/**
	 * A refresh holds the data set it loaded and the new one at once. With
	 * the HighPerformance or InMemory config, which hold the whole file in
	 * memory, the engine is built again from one of _IpiTwoCopiesFileNames,
	 * which off Windows is the Lite file. Skips the test when that file is
	 * needed and not present.
	 */
	void useTwoCopiesFile() {
#ifndef _WIN32
		const auto &ipiConfig = config->getConfig();
		if (!ipiConfig.b.allInMemory && !ipiConfig.profiles.loaded) {
			return;
		}
		fiftyoneDegreesStatusCode status = FIFTYONE_DEGREES_STATUS_NOT_SET;
		for (int i = 0;
			i < _IpiTwoCopiesFileNamesLength &&
			status != FIFTYONE_DEGREES_STATUS_SUCCESS;
			i++) {
			status = fiftyoneDegreesFileGetPath(
				directory,
				_IpiTwoCopiesFileNames[i],
				fullName,
				sizeof(fullName));
			if (status == FIFTYONE_DEGREES_STATUS_SUCCESS) {
				fileName = _IpiTwoCopiesFileNames[i];
			}
		}
		if (status != FIFTYONE_DEGREES_STATUS_SUCCESS) {
			SKIP_NO_DATA_FILE() << "No Lite data file was found in '" <<
				directory << "'. Run data/get-data-files.sh or .ps1 to "
				"download it.";
		}
		delete engine;
		engine = new EngineIpi(fullName, config, requiredProperties);
#endif
	}
	void reload() { 
		useTwoCopiesFile();
		if (isStopped()) {
			return;
		}
		reloadFile();
	}
	void reloadFailure() {
		reloadFileFailure();
		// An engine built from a file can still be reloaded from a buffer,
		// and the copy the engine takes of that buffer is its own to free.
		// The invalid buffer is small, so this costs nothing next to a
		// reload from a real data file.
		reloadMemoryFailure();
	}
	void metaDataReload() {
		SKIP_IN_MEMORY_RELOAD_TESTS_ON_CI();
		verifyMetaDataReload(engine);
	};
	void size() {
		// The count loads the data again, so the engine is freed first and
		// the test holds one copy of the data.
		delete engine;
		engine = nullptr;
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		EXPECT_GT(fiftyoneDegreesIpiSizeManagerFromFile(
			&config->getConfig(),
			requiredProperties->getConfig(), 
			fullName,
			exception),
			(size_t)0) << "Size method should always return more than 0 "
			"bytes";
		if (FIFTYONE_DEGREES_EXCEPTION_FAILED) {
			FAIL() << "Getting the manager size failed with: " <<
				fiftyoneDegreesExceptionGetMessage(exception);
		}
	}
};

// The googletest of the Visual Studio projects has no skip.
#ifdef GTEST_SKIP_

/**
 * A test of an engine built from a file that is never present.
 */
class EngineIpiTestsFileNoFile : public EngineIpiTestsFile {
public:
	EngineIpiTestsFileNoFile() : EngineIpiTestsFile(
		new ConfigIpi(),
		new RequiredPropertiesConfig(),
		_dataFolderName,
		_IpiFileNames,
		_IpiFileNamesLength,
		_evidenceFileName) {
		static const char* const missing[] = { "not-present.ipi" };
		fileNames = missing;
		fileNamesLength = 1;
	}
};

/** Test that set up skips the test, so its body does not run. */
TEST_F(EngineIpiTestsFileNoFile, IsSkipped) {
	FAIL() << "The test ran with no data file.";
}

#endif

ENGINE_FILE_TESTS(Ipi)