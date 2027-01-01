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

#include <cstdint>
#include "EngineIpIntelligenceTests.hpp"

class EngineIpiTestsMemory : public EngineIpIntelligenceTests {
public:
	EngineIpiTestsMemory(
		ConfigIpi *config,
		RequiredPropertiesConfig *properties,
		const char *dataDirectory,
		const char * const *ipiFileNames,
		int ipiFileNamesLength,
		const char *evidenceFileName)
		// The engine copies the buffer the test keeps, so every test here
		// holds two copies of the data.
		: EngineIpIntelligenceTests(
			config,
			properties,
			dataDirectory,
			_IpiTwoCopiesFileNames,
			_IpiTwoCopiesFileNamesLength,
			evidenceFileName) {
		(void)ipiFileNames;
		(void)ipiFileNamesLength;
	};
	void SetUp() override {
		EngineIpIntelligenceTests::SetUp();
		if (isStopped()) {
			return;
		}
		if (fileReadToByteArray()) {
			engine = new EngineIpi(
				data.current,
				data.length, 
				config, 
				requiredProperties);
		}
		ASSERT_NE(engine, nullptr);
	};
	void TearDown() override {
		EngineIpIntelligenceTests::TearDown();
	}
	/**
	 * Builds the engine again from _IpiReloadFromMemoryFileName, freeing the
	 * data it was built from first. Skips the test when that file is not
	 * present.
	 */
	void useReloadFromMemoryFile() {
		delete engine;
		engine = nullptr;
		fiftyoneDegreesFree(data.current);
		data.current = nullptr;
		data.length = 0;
		fiftyoneDegreesStatusCode status = fiftyoneDegreesFileGetPath(
			directory,
			_IpiReloadFromMemoryFileName,
			fullName,
			sizeof(fullName));
		if (status != FIFTYONE_DEGREES_STATUS_SUCCESS) {
			SKIP_NO_DATA_FILE() << "The file '" << _IpiReloadFromMemoryFileName <<
				"' was not found in '" << directory << "'. Run "
				"data/get-data-files.sh or .ps1 to download it.";
		}
		fileName = _IpiReloadFromMemoryFileName;
		ASSERT_TRUE(fileReadToByteArray()) << "'" << fullName <<
			"' could not be read into memory";
		engine = new EngineIpi(
			data.current,
			data.length,
			config,
			requiredProperties);
	}
	void reload() {
#if SIZE_MAX == UINT32_MAX
		// The reload holds four copies of the data file. For the Lite file
		// that is about 1.9 GB, which a 32 bit process may not have. The
		// tests in ExampleReloadFromMemoryTests.cpp and
		// ExampleCPPReloadFromMemoryTests.cpp reload from memory in these
		// builds too.
		GTEST_SKIP() << "Four copies of '" << _IpiReloadFromMemoryFileName <<
			"' do not fit in the memory a 32 bit process has.";
#else
		// On Windows, SetUp has already read the Enterprise file, which is
		// what this test costs there. It is freed before the Lite file loads.
		useReloadFromMemoryFile();
		if (isStopped()) {
			return;
		}
		reloadMemory();
#endif
	}
	void reloadFailure() {
		// The invalid buffer is small, so this test needs no second copy of
		// the data file.
		reloadMemoryFailure();
	}
	void metaDataReload() {}
	void size() {
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		EXPECT_GT(fiftyoneDegreesIpiSizeManagerFromMemory(
			&config->getConfig(),
			requiredProperties->getConfig(),
			data.startByte, 
			data.length,
			exception), (size_t)0) << "Size method should always return more than 0 "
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
 * A test of an engine built from memory whose data file is never present.
 */
class EngineIpiTestsMemoryNoFile : public EngineIpiTestsMemory {
public:
	EngineIpiTestsMemoryNoFile() : EngineIpiTestsMemory(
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
TEST_F(EngineIpiTestsMemoryNoFile, IsSkipped) {
	FAIL() << "The test ran with no data file.";
}

#endif

ENGINE_MEMORY_TESTS(Ipi)