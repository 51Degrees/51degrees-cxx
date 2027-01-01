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

#include "ExampleIpIntelligenceTests.hpp"
#include "../../examples/ipi/C/IpIntelligence/ReloadFromFile.c"

class ExampleTestReloadFromFile : public ExampleIpIntelligenceTest {
public:
    void run(fiftyoneDegreesConfigIpi config) {
        // A reload holds the old data set and the new one at once, and these
        // configs hold the whole file in memory.
        if (config.b.allInMemory || config.profiles.loaded) {
            useTwoCopiesDataFile();
            if (dataFilePath.empty()) {
                GTEST_SKIP() << "The Lite data file is not present.";
            }
        }
        SKIP_WITHOUT_DATA_FILE();
        runExample(config);
    }

    void runExample(fiftyoneDegreesConfigIpi config) {
        // Capture stdout for the test.
        testing::internal::CaptureStdout();

        fiftyoneDegreesIpiReloadFromFileRun(
            dataFilePath.c_str(),
            evidenceFilePath.c_str(),
            requiredProperties, config);

        // Check the results.
        string output = testing::internal::GetCapturedStdout();
        EXPECT_NE(output.find("Failed to reload '0' times"), std::string::npos)
            << "The data set should never fail to reload";
        EXPECT_EQ(output.find("Reloaded '0' times"), std::string::npos)
            << "The data set should reload at least once";
    }
};

EXAMPLE_TESTS(ExampleTestReloadFromFile)

// The example uses the free ASN data file by default, and asks for AsnName,
// which that file has in place of RegisteredName.
TEST_F(ExampleTestReloadFromFile, AsnDataFile) {
    useAsnDataFile();
    if (dataFilePath.empty()) {
        GTEST_SKIP() << "The free ASN data file is not present.";
    }
    requiredProperties = "RegisteredName,AsnName";
    runExample(fiftyoneDegreesIpiInMemoryConfig);
}

// The hash code of a property is that of the text of its values.
TEST_F(ExampleTestReloadFromFile, HashCodeOfValues) {
    if (dataFilePath.empty()) {
        GTEST_SKIP() << "No data file is present.";
    }
    expectHashOfValueText(getHashCode, generateHash);
}
