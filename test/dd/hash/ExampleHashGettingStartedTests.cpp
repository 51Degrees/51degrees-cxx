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

#include "ExampleHashTests.hpp"
#include "../../../examples/dd/C/Hash/ExampleBase.c"
#include "../../../examples/dd/C/Hash/GettingStarted.c"


class ExampleHashTestGettingStarted : public ExampleHashTest {
public:
	void run(fiftyoneDegreesConfigHash config) {
		// Capture stdout for the test.
		testing::internal::CaptureStdout();

		fiftyoneDegreesHashGettingStarted(dataFilePath.c_str(), &config, stdout);

		// Only the free Lite data file lacks the properties the example
		// marks as needing the Enterprise data file.
		std::string output = testing::internal::GetCapturedStdout();
		bool lite = isLiteDataFile();
		EXPECT_EQ(lite, output.find(
			FIFTYONE_DEGREES_EXAMPLE_NEEDS_ENTERPRISE) != std::string::npos) <<
			output;
		EXPECT_EQ(lite, output.find(
			"utm_term=lite-data-file") != std::string::npos) << output;
	}
};

EXAMPLE_HASH_TESTS(ExampleHashTestGettingStarted)

// A fresh clone has the free Lite data file, which the example runs on.
TEST_F(ExampleHashTestGettingStarted, LiteDataFile) {
	useLiteDataFile();
	if (dataFilePath.empty()) {
		GTEST_SKIP() << "The Lite data file is not present.";
	}
	run(fiftyoneDegreesHashInMemoryConfig);
}

// Runs the data file report with a file published the number of days ago.
static std::string reportDataFileAged(int days, const char *example) {
	const time_t published = time(NULL) - (time_t)days * 24 * 60 * 60;
	struct tm local;
#ifdef _MSC_VER
	localtime_s(&local, &published);
#else
	localtime_r(&published, &local);
#endif
	const fiftyoneDegreesDate date = {
		(int16_t)(local.tm_year + 1900),
		(::byte)(local.tm_mon + 1),
		(::byte)local.tm_mday };
	testing::internal::CaptureStdout();
	fiftyoneDegreesExampleReportDataFile(
		stdout, "Lite", date, "data.file", example);
	return testing::internal::GetCapturedStdout();
}

// A data file is reported as old once it is more than 28 days old. The link to
// the contact page names the example, and is left out when there is no name.
TEST(ExampleHashDataFileReport, AgeWarning) {
	const std::string recent = reportDataFileAged(27, "example.c");
	EXPECT_NE(std::string::npos, recent.find(
		"Using a Lite data file created ")) << recent;
	EXPECT_NE(std::string::npos, recent.find(
		" from location data.file\n")) << recent;
	EXPECT_EQ(std::string::npos, recent.find("days old")) << recent;
	const std::string old = reportDataFileAged(30, "example.c");
	EXPECT_NE(std::string::npos, old.find("more than 28 days old")) << old;
	EXPECT_NE(std::string::npos, old.find(
		"utm_content=example.c&utm_term=data-file-age-warning")) << old;
	const std::string unnamed = reportDataFileAged(30, NULL);
	EXPECT_NE(std::string::npos, unnamed.find(
		"more than 28 days old")) << unnamed;
	EXPECT_EQ(std::string::npos, unnamed.find("https://")) << unnamed;
}
