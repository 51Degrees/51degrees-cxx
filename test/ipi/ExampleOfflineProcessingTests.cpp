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
#include "../../examples/ipi/C/IpIntelligence/OfflineProcessing.c"

class ExampleTestOfflineProcessing : public ExampleIpIntelligenceTest {
private:
    string getOutputFilePath() {
        // The folders can have dots in their names, so only one in the
        // file's own name starts its extension.
        const size_t name = evidenceFilePath.find_last_of("/\\") + 1;
        const size_t extension = evidenceFilePath.find_last_of('.');
        const string stem = evidenceFilePath.substr(0,
            extension == string::npos || extension < name ?
                string::npos : extension);
        return testProcessName(stem.c_str()) + ".processed.csv";
    }

public:
    void run(fiftyoneDegreesConfigIpi config) {
        SKIP_WITHOUT_DATA_FILE();

        // Capture stdout for the test.
        testing::internal::CaptureStdout();

        fiftyoneDegreesOfflineProcessingRun(
            dataFilePath.c_str(), evidenceFilePath.c_str(),
            getOutputFilePath().c_str(), "IpRangeStart,IpRangeEnd,AverageLocation", config);
        fiftyoneDegreesFileDelete(getOutputFilePath().c_str());

        // Don't print the stdout
        std::string output = testing::internal::GetCapturedStdout();
    }
};

EXAMPLE_TESTS(ExampleTestOfflineProcessing)

// The output goes beside the evidence file, whatever dots the folders have in
// their names.
TEST(ExampleOfflineProcessing, DefaultOutputPath) {
    char path[FIFTYONE_DEGREES_FILE_MAX_PATH];
    const auto outputFor = [&path](const char *evidence) {
        EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
            getDefaultOutputPath(evidence, path, sizeof(path)));
        return string(path);
    };
    EXPECT_EQ("/home/a.b/data/evidence.processed.csv",
        outputFor("/home/a.b/data/evidence.yml"));
    EXPECT_EQ("/home/a.b/evidence.processed.csv",
        outputFor("/home/a.b/evidence"));
    EXPECT_EQ("C:\\a.b\\evidence.1.processed.csv",
        outputFor("C:\\a.b\\evidence.1.yml"));
    EXPECT_EQ("evidence.processed.csv", outputFor("evidence.yml"));
    EXPECT_EQ(FIFTYONE_DEGREES_STATUS_FILE_PATH_TOO_LONG,
        getDefaultOutputPath("evidence.yml", path, 10));
    // The terminator needs a byte as well.
    const size_t length = strlen("evidence.processed.csv");
    EXPECT_EQ(FIFTYONE_DEGREES_STATUS_FILE_PATH_TOO_LONG,
        getDefaultOutputPath("evidence.yml", path, length));
    EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
        getDefaultOutputPath("evidence.yml", path, length + 1));
    EXPECT_STREQ("evidence.processed.csv", path);
}

// A column with commas, quotes, and more than one value is one CSV column.
TEST(ExampleOfflineProcessing, WriteColumn) {
    testing::internal::CaptureStdout();
    writeColumn(stdout, "\"A, B\":0.75|\"C\":0.25");
    writeColumn(stdout, "");
    EXPECT_EQ("\"\"\"A, B\"\":0.75|\"\"C\"\":0.25\"\"\"",
        testing::internal::GetCapturedStdout());
}
