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
#include "Base.hpp"
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>
#include <sstream>
#include "../../src/common/textfile.h"

using namespace std;

// Append to a file to indicate that it should be
// cleaned at the end of the test
#define TEMP_FILE_EXT "_tmp"

typedef struct test_state_t {
	uint32_t count;
} testState;

/*
 * Create a file name used for testing. The file
 * name will be pointed to the current path, with
 * this process's id and the '_tmp' suffix added, so
 * tests running at the same time use different files.
 * @param fileName plain file name to be created
 * @return the string object of the newly constructed
 * file name.
 */
static string* getFileWithPath(string fileName) {
	stringstream ss = stringstream("");
	ss << "./" << testProcessName(fileName.c_str()) << TEMP_FILE_EXT;
	return new string(ss.str());
}

/*
 * Create a file at the given path and given records
 * The file will end without a newline
 * @param fileNamePath path to the test file
 * @param testRecords the records will be written to
 * the file
 * @param size the number of records being written
 * @param withEOFNewLine whether a new line should
 * be appended to the end of the file
 */
static void createTestFile(string fileNamePath, string* testRecords, uint16_t size, bool withEOFNewLine)
{
	// Create a new file, in text mode as before
	ofstream file(fileNamePath);

	if (file.is_open()) {
		for (int i = 0; i < size; i++) {
			if (i != 0) {
				// Write a new line if not first
				// The end result will always be
				// a file without EOF newline
				file << "\n";
			}
			file << testRecords[i];
		}

		if (withEOFNewLine) {
			file << "\n";
		}
	}
}

/*
 * Close and delete a file
 * @param fileName path to the file to delete
 */
static void deleteTestFile(string fileName)
{
	remove(fileName.c_str());
}

// This is a mock definition of the callback function
// required for #fiftyoneDegreesTextFileIterate
// so not all parameters are used
/*
 * Callback function to count the number of records
 * being read from the file
 * @param testRecord the current record
 * @param state the test state that hold the current
 * progress of the iteration
 */
static void testCallBack(const char* /*testRecord*/, void* state) {
	((testState *)state)->count++;
}

TEST(TextFileIteratorTests, NoLimitWithoutEOFNewLine) {
	string* filePath = getFileWithPath(string("testfile"));
	string testRecords[1] = { string("TestRecord1") };
	char buffer[500] = "";
	testState state = { 0 };

	createTestFile(*filePath, testRecords, 1, false);

	// Iterate through file and count the number of records
	fiftyoneDegreesTextFileIterate(filePath->c_str(), buffer, 500, &state, testCallBack);

	// Remove the test file
	deleteTestFile(*filePath);
	delete filePath;

	ASSERT_EQ(1u, state.count) << "Only one record should have been read.";
}

TEST(TextFileIteratorTests, NoLimitWithEOFNewLine) {
	string* filePath = getFileWithPath(string("testfile"));
	string testRecords[1] = { string("TestRecord1") };
	char buffer[500] = "";
	testState state = { 0 };

	createTestFile(*filePath, testRecords, 1, true);

	// Iterate through file and count the number of records
	fiftyoneDegreesTextFileIterate(filePath->c_str(), buffer, 500, &state, testCallBack);

	// Remove the test file
	deleteTestFile(*filePath);
	delete filePath;

	ASSERT_EQ(1u, state.count) << "Only one record should have been read.";
}

TEST(TextFileIteratorTests, Limit) {
	string* filePath = getFileWithPath(string("testfile"));
	string testRecords[3] = { string("TestRecord1"), string("TestRecord2"), string("TestRecord3") };
	char buffer[500] = "";
	testState state = { 0 };

	createTestFile(*filePath, testRecords, 3, false);

	// Iterate through file and count the number of records
	fiftyoneDegreesTextFileIterateWithLimit(filePath->c_str(), buffer, 500, 2, &state, testCallBack);

	// Remove the test file
	deleteTestFile(*filePath);
	delete filePath;

	ASSERT_EQ(2u, state.count) << "Only 2 records should have been read.";
}

/** Adds the line to the lines in the state. */
static void addLine(const char *line, void *state) {
	((std::vector<std::string>*)state)->push_back(line);
}

/**
 * Test that an empty file has no lines, whatever is in memory before the
 * buffer, which is not read.
 */
TEST(TextFileTests, EmptyFileHasNoLines) {
	string *filePath = getFileWithPath("emptytextfile");
	createTestFile(*filePath, NULL, 0, false);
	for (const char before : { 'x', '\n' }) {
		char block[16];
		memset(block, before, sizeof(block));
		std::vector<std::string> lines;
		fiftyoneDegreesTextFileIterate(
			filePath->c_str(),
			block + 1,
			(int)sizeof(block) - 1,
			&lines,
			addLine);
		EXPECT_EQ((size_t)0, lines.size());
		EXPECT_EQ(before, block[0]);
	}
	deleteTestFile(*filePath);
	delete filePath;
}

/**
 * Test that every line is returned when the file ends where a block read into
 * the buffer does.
 */
TEST(TextFileTests, FileThatFillsTheBufferHasEveryLine) {
	string *filePath = getFileWithPath("fulltextfile");
	string records[] = { "abc", "def" };
	createTestFile(*filePath, records, 2, true);
	for (const int length : { 5, 8, 9, 16 }) {
		std::vector<char> buffer(length);
		std::vector<std::string> lines;
		fiftyoneDegreesTextFileIterate(
			filePath->c_str(),
			buffer.data(),
			length,
			&lines,
			addLine);
		EXPECT_EQ((std::vector<std::string>{ "abc", "def" }), lines) <<
			"Buffer of " << length;
	}
	deleteTestFile(*filePath);
	delete filePath;
}
