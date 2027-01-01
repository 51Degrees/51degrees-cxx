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
#include "../../examples/ipi/C/IpIntelligence/PerfIpi.c"

class ExampleTestPerformanceLegacy : public ExampleIpIntelligenceTest {
public:
    std::string run(fiftyoneDegreesConfigIpi config) {
        // Capture stdout for the test.
        testing::internal::CaptureStdout();

        fiftyoneDegreesPerfIpiRun(
            dataFilePath.c_str(),
            evidenceFilePath.c_str(),
            config);

        // Returned for the tests to check.
        return testing::internal::GetCapturedStdout();
    }
};

TEST_F(ExampleTestPerformanceLegacy, InMemory) {
    SKIP_WITHOUT_DATA_FILE();
    run(fiftyoneDegreesIpiInMemoryConfig); 
}
TEST_F(ExampleTestPerformanceLegacy, LowMemory) {
    if (fiftyoneDegreesCollectionGetIsMemoryOnly() == false) {
        SKIP_WITHOUT_DATA_FILE();
        run(fiftyoneDegreesIpiLowMemoryConfig);
    }
}

// The example uses the free ASN data file by default, and reads AsnName,
// which that file has in place of RegisteredName.
TEST_F(ExampleTestPerformanceLegacy, AsnDataFile) {
    useAsnDataFile();
    if (dataFilePath.empty()) {
        GTEST_SKIP() << "The free ASN data file is not present.";
    }
    std::string output = run(fiftyoneDegreesIpiInMemoryConfig);
    EXPECT_NE(output.find("Average matching per second"),
        std::string::npos) << output;
}