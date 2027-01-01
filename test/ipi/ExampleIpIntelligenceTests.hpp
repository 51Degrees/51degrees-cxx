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

#ifndef FIFTYONE_DEGREES_EXAMPLE_IP_INTELLIGENCE_TESTS_HPP
#define FIFTYONE_DEGREES_EXAMPLE_IP_INTELLIGENCE_TESTS_HPP

#include <cstdlib>
#include <string>
#include "../../src/common/file.h"
#include "../common/ExampleTests.hpp"
#include "../common/EnvironmentVariable.hpp"
#include "../../src/ipi/ipi.h"
#include "Constants.hpp"

// Defined in a build with AddressSanitizer. Clang says so in another way.
#if defined(__SANITIZE_ADDRESS__)
#define TEST_HAS_ASAN
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define TEST_HAS_ASAN
#endif
#endif

// Helper to skip temp file tests on CI
inline bool shouldSkipTempFileTestOnCI(fiftyoneDegreesConfigIpi config) {
    return isRunningOnCI() && config.b.useTempFile;
}

/**
 * Skips an example test when its data file is not present, leaving the
 * function the macro is used in.
 */
#define SKIP_WITHOUT_DATA_FILE()                                        \
    do {                                                                \
        if (dataFilePath.empty()) {                                     \
            GTEST_SKIP() << "No Enterprise or Lite data file was found " \
                "in '" << _dataFolderName << "'. Run "                  \
                "data/get-data-files.sh or .ps1 to download the Lite "  \
                "file.";                                                \
        }                                                               \
    } while (0)

class ExampleIpIntelligenceTest : public ExampleTests {
public:
    ExampleIpIntelligenceTest();

    ExampleIpIntelligenceTest(
        const char * const *dataFileNames,
        int dataFileNamesLength,
        const char *evidenceFileName);

protected:
    string dataFilePath;
    string evidenceFilePath;
    const char *requiredProperties;

    /**
     * Path to the free ASN data file, which the performance and reload
     * examples use by default, or empty when it is not present.
     */
    string getAsnDataFilePath() {
        return GetFilePath(_dataFolderName, "51Degrees-IPIV4AsnIpiV41.ipi");
    }

    /**
     * Points the test at the free ASN data file, leaving the path empty when
     * it is not present. The path is copied into the room the constructor
     * reserved, so the change allocates no memory that outlives the test
     * body. Moving a new string in would hand the fixture memory allocated
     * after the memory checkpoint that is only freed with the fixture, after
     * the leak check, which counts it as a leak.
     */
    void useAsnDataFile() {
        const string path = getAsnDataFilePath();
        dataFilePath = path;
    }

    /**
     * Points the test at the Lite data file in a build with AddressSanitizer,
     * leaving the path as it is in any other build and when that file is not
     * present. For a test that reads every profile from the file one by one,
     * which is slow with the Enterprise file in that build. The path is
     * copied for the reason useAsnDataFile gives.
     */
    void useLiteDataFileWithAsan() {
#ifdef TEST_HAS_ASAN
        const string path = GetFilePath(
            _dataFolderName,
            "51Degrees-LiteV41.ipi");
        if (path.empty() == false) {
            dataFilePath = path;
        }
#endif
    }

    /**
     * Points the test at the first of _IpiTwoCopiesFileNames that is present,
     * which off Windows is the Lite file, leaving the path empty when none
     * is. For a test that holds two copies of the whole file in memory. The
     * path is copied for the reason useAsnDataFile gives.
     */
    void useTwoCopiesDataFile() {
        string path;
        for (int i = 0;
            i < _IpiTwoCopiesFileNamesLength && path.empty();
            i++) {
            path = GetFilePath(_dataFolderName, _IpiTwoCopiesFileNames[i]);
        }
        dataFilePath = path;
    }

    /**
     * Expects the hash code a reload example gets from the results for an
     * address to be that of the text of the values, for each of the properties
     * named that is in the data file. Skips the test when none of them is.
     */
    void expectHashOfValueText(
        unsigned long (*getHashCode)(fiftyoneDegreesResultsIpi*),
        unsigned long (*generateHash)(unsigned char*)) {
        static const char* const names[] = {
            "RegisteredName", "RegisteredCountry", "AsnName", "AsnNumber",
            "IpRangeStart", "IpRangeEnd" };
        static const char* const addresses[] =
            { "1.1.1.1", "8.8.8.8", "185.28.167.77", "223.255.255.254" };
        // Bytes for the text. The examples have room for a longer one, so a
        // text that fits here is hashed in full.
        static const size_t textSize = 1024;
        bool found = false;
        for (const char* const name : names) {
            FIFTYONE_DEGREES_EXCEPTION_CREATE;
            fiftyoneDegreesResourceManager manager;
            fiftyoneDegreesConfigIpi config =
                fiftyoneDegreesIpiLowMemoryConfig;
            fiftyoneDegreesPropertiesRequired properties =
                fiftyoneDegreesPropertiesDefault;
            properties.string = name;
            const fiftyoneDegreesStatusCode status =
                fiftyoneDegreesIpiInitManagerFromFile(
                    &manager,
                    &config,
                    &properties,
                    dataFilePath.c_str(),
                    exception);
            if (status == FIFTYONE_DEGREES_STATUS_REQ_PROP_NOT_PRESENT) {
                continue;
            }
            ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, status) << name;
            found = true;
            fiftyoneDegreesResultsIpi* const results =
                fiftyoneDegreesResultsIpiCreate(&manager);
            for (const char* const address : addresses) {
                fiftyoneDegreesResultsIpiFromIpAddressString(
                    results,
                    address,
                    strlen(address),
                    exception);
                char text[textSize] = "";
                const size_t length =
                    fiftyoneDegreesResultsIpiGetValuesStringByRequiredPropertyIndex(
                        results,
                        0,
                        text,
                        sizeof(text),
                        ",",
                        exception);
                EXPECT_LT(length, sizeof(text)) << name << " for " << address;
                EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY) << address;
                EXPECT_STRNE("", text) << name << " for " << address;
                EXPECT_EQ(
                    generateHash((unsigned char*)text),
                    getHashCode(results)) <<
                    name << " " << text << " for " << address;
            }
            fiftyoneDegreesResultsIpiFree(results);
            fiftyoneDegreesResourceManagerFree(&manager);
        }
        if (found == false) {
            GTEST_SKIP() << "'" << dataFilePath <<
                "' has none of the properties.";
        }
    }
};


#define EXAMPLE_TESTS(c)                                        \
    TEST_F(c, Default) {                                             \
        if (shouldSkipTempFileTestOnCI(fiftyoneDegreesIpiDefaultConfig)) { \
            GTEST_SKIP() << "Skipping temp file test on CI"; }       \
        if (fiftyoneDegreesCollectionGetIsMemoryOnly() == false) {     \
            run(fiftyoneDegreesIpiDefaultConfig);                      \
        }                                                              \
    }                                                                \
    TEST_F(c, BalancedTemp) {                                        \
        if (shouldSkipTempFileTestOnCI(fiftyoneDegreesIpiBalancedTempConfig)) { \
            GTEST_SKIP() << "Skipping temp file test on CI"; }       \
        if (fiftyoneDegreesCollectionGetIsMemoryOnly() == false) {     \
            run(fiftyoneDegreesIpiBalancedTempConfig);                 \
        }                                                              \
    }                                                                \
    TEST_F(c, Balanced) {                                            \
        if (shouldSkipTempFileTestOnCI(fiftyoneDegreesIpiBalancedConfig)) { \
            GTEST_SKIP() << "Skipping temp file test on CI"; }       \
        if (fiftyoneDegreesCollectionGetIsMemoryOnly() == false) {     \
            run(fiftyoneDegreesIpiBalancedConfig);                     \
        }                                                              \
    }                                                                \
    TEST_F(c, LowMemory) {                                           \
        if (shouldSkipTempFileTestOnCI(fiftyoneDegreesIpiLowMemoryConfig)) { \
            GTEST_SKIP() << "Skipping temp file test on CI"; }       \
        if (fiftyoneDegreesCollectionGetIsMemoryOnly() == false) {     \
            run(fiftyoneDegreesIpiLowMemoryConfig);                    \
        }                                                              \
    }                                                                \
    TEST_F(c, HighPerformance) {                                     \
        if (shouldSkipTempFileTestOnCI(fiftyoneDegreesIpiHighPerformanceConfig)) { \
            GTEST_SKIP() << "Skipping temp file test on CI"; }       \
        run(fiftyoneDegreesIpiHighPerformanceConfig);                \
    }                                                                \
    TEST_F(c, InMemory) {                                            \
        if (shouldSkipTempFileTestOnCI(fiftyoneDegreesIpiInMemoryConfig)) { \
            GTEST_SKIP() << "Skipping temp file test on CI"; }       \
        run(fiftyoneDegreesIpiInMemoryConfig); }

#endif