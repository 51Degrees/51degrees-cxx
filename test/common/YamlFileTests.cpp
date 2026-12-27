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
#include <sstream>
#include "../../src/common/yamlfile.h"
#include "../../src/common/fiftyone.h"
#include <vector>

using namespace std;

// Append to a file to indicate that it should be
// cleaned at the end of the test
#define TEMP_FILE_EXT "_tmp"

struct TestValuePair {
	string key;
	string value;
};

typedef vector<TestValuePair> TestDocument;
typedef vector<TestDocument> TestState;

/*
 * Create a file name used for testing. The file
 * name will be pointed to the current path, with
 * this process's id and the '_tmp' suffix added, so
 * tests running at the same time use different files.
 * @param fileName plain file name to be created
 * @return the string object of the newly constructed
 * file name.
 */
static string getFileWithPath(string fileName) {
	stringstream ss = stringstream("");
	ss << "./" << testProcessName(fileName.c_str()) << TEMP_FILE_EXT;
	return ss.str();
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
static void createTestFile(string fileNamePath, vector<string> testRecords, bool withEOFNewLine)
{
	// Create a new file, in text mode as before
	ofstream file(fileNamePath);

	if (file.is_open()) {
		for (size_t i = 0; i < testRecords.size(); i++) {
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

/*
 * Callback function to count the number of records
 * being read from the file
 * @param testRecord the current record
 * @param state the test state that hold the current
 * progress of the iteration
 */
static void testCallBack(KeyValuePair *pairs, uint16_t size, void* state) {
	TestState *tState = (TestState*)state;
	TestDocument newDocument;
	for (int i = 0; i < size; i++) {
		newDocument.push_back({ pairs[i].key, pairs[i].value });
	}
	tState->push_back(newDocument);
}

struct TestOptions {
	bool eofNewLine = true;
	int limit = -1;
	bool addDotsLine = true;
	bool addEmptyDoc = false;
};

static void testYamlFileIterator(const TestOptions testOptions, const TestState &expected) {
	string filePath = getFileWithPath("testfile");
	vector<string> testRecords =
	{
		"---",
		"header.TestKey1: 'TestRecord1'",
		"header.TestKey2: TestRecord2",
		"---",
		"---",
		"header.TestKey3: TestRecord3",
		"header.TestKey4: TestRecord4",
		"header.TestKey5: TestRecord5",
		"---",
		"header.TestKey6: TestRecord6",
	};
	if (testOptions.addEmptyDoc) {
		testRecords.push_back("---");
	}
	if (testOptions.addDotsLine) {
		testRecords.push_back("...");
	}
	char buffer[500] = "";
	TestState state;

	createTestFile(filePath, testRecords, testOptions.eofNewLine);

	char key[4][100];
	char value[4][100];
	KeyValuePair pairs[4] = {
		{key[0], 100, value[0], 100},
		{key[1], 100, value[1], 100},
		{key[2], 100, value[2], 100},
		{key[3], 100, value[3], 100}
	};

	// Iterate through file and count the number of records
	fiftyoneDegreesYamlFileIterateWithLimit(
		filePath.c_str(),
		buffer,
		500,
		pairs,
		4,
		testOptions.limit,
		&state,
		testCallBack);

	// Remove the test file
	deleteTestFile(filePath);

	ASSERT_EQ(expected.size(), state.size()) << expected.size() << " records should have been read.";
	for (uint32_t i = 0; i < state.size(); i++) {
		ASSERT_EQ(expected[i].size(), state[i].size());
		for (uint32_t j = 0; j < state[i].size(); j++) {
			ASSERT_EQ(0, strcmp(expected[i][j].key.c_str(), state[i][j].key.c_str())) <<
				"Key is not as expected. Expected " << expected[i][j].key <<
				" but get " << state[i][j].key;
			ASSERT_EQ(0, strcmp(expected[i][j].value.c_str(), state[i][j].value.c_str())) <<
				"Key is not as expected. Expected " << expected[i][j].value <<
				" but get " << state[i][j].value;
		}
	}
}

TEST(YamlFileIteratorTests, NoLimitWithoutEOFNewLine) {
	TestState expected = {
		{
			{"header.TestKey1", "TestRecord1"},
			{"header.TestKey2", "TestRecord2"}
		},
		{
			{"header.TestKey3", "TestRecord3"},
			{"header.TestKey4", "TestRecord4"},
			{"header.TestKey5", "TestRecord5"}
		},
		{
			{"header.TestKey6", "TestRecord6"},
		},
	};
	testYamlFileIterator({ false }, expected);
}

TEST(YamlFileIteratorTests, NoLimitWithEOFNewLine) {
	TestState expected = {
		{
			{"header.TestKey1", "TestRecord1"},
			{"header.TestKey2", "TestRecord2"},
		},
		{
			{"header.TestKey3", "TestRecord3"},
			{"header.TestKey4", "TestRecord4"},
			{"header.TestKey5", "TestRecord5"},
		},
		{
			{"header.TestKey6", "TestRecord6"},
		},
	};
	testYamlFileIterator({ true }, expected);
}

TEST(YamlFileIteratorTests, Limit) {
	TestState expected = {
		{
			{"header.TestKey1", "TestRecord1"},
			{"header.TestKey2", "TestRecord2"},
		},
		{
			{"header.TestKey3", "TestRecord3"},
			{"header.TestKey4", "TestRecord4"},
			{"header.TestKey5", "TestRecord5"},
		},
	};
	testYamlFileIterator({ false, 2 }, expected);
}

TEST(YamlFileIteratorTests, NoLimitWithoutEOFNewLineWithoutDotsLine) {
	TestState expected = {
		{
			{"header.TestKey1", "TestRecord1"},
			{"header.TestKey2", "TestRecord2"}
		},
		{
			{"header.TestKey3", "TestRecord3"},
			{"header.TestKey4", "TestRecord4"},
			{"header.TestKey5", "TestRecord5"}
		},
		{
			{"header.TestKey6", "TestRecord6"},
		},
	};
	testYamlFileIterator({ false, -1, false }, expected);
}

TEST(YamlFileIteratorTests, NoLimitWithEOFNewLineWithoutDotsLine) {
	TestState expected = {
		{
			{"header.TestKey1", "TestRecord1"},
			{"header.TestKey2", "TestRecord2"}
		},
		{
			{"header.TestKey3", "TestRecord3"},
			{"header.TestKey4", "TestRecord4"},
			{"header.TestKey5", "TestRecord5"}
		},
		{
			{"header.TestKey6", "TestRecord6"},
		},
	};
	testYamlFileIterator({ true, -1, false }, expected);
}

TEST(YamlFileIteratorTests, NoLimitLastDocEmptyNoDotsLineNoEOFNewLine) {
	TestState expected = {
		{
			{"header.TestKey1", "TestRecord1"},
			{"header.TestKey2", "TestRecord2"}
		},
		{
			{"header.TestKey3", "TestRecord3"},
			{"header.TestKey4", "TestRecord4"},
			{"header.TestKey5", "TestRecord5"}
		},
		{
			{"header.TestKey6", "TestRecord6"},
		},
	};
	testYamlFileIterator({ false, -1, false, true }, expected);
}

TEST(YamlFileIteratorTests, NoLimitLastDocEmptyNoDotsLine) {
	TestState expected = {
		{
			{"header.TestKey1", "TestRecord1"},
			{"header.TestKey2", "TestRecord2"}
		},
		{
			{"header.TestKey3", "TestRecord3"},
			{"header.TestKey4", "TestRecord4"},
			{"header.TestKey5", "TestRecord5"}
		},
		{
			{"header.TestKey6", "TestRecord6"},
		},
	};
	testYamlFileIterator({ true, -1, false, true }, expected);
}

TEST(YamlFileIteratorTests, NoLimitLastDocEmptyNoEOFNewLine) {
	TestState expected = {
		{
			{"header.TestKey1", "TestRecord1"},
			{"header.TestKey2", "TestRecord2"}
		},
		{
			{"header.TestKey3", "TestRecord3"},
			{"header.TestKey4", "TestRecord4"},
			{"header.TestKey5", "TestRecord5"}
		},
		{
			{"header.TestKey6", "TestRecord6"},
		},
	};
	testYamlFileIterator({ false, -1, true, true }, expected);
}

/*
 * Write the exact bytes given to a temp file (binary mode, so newlines are not
 * translated and the caller controls CRLF precisely).
 */
static void writeRawFile(const string& path, const string& content) {
	// An empty content still creates an empty file. The status is not
	// checked, as before.
	fiftyoneDegreesFileWrite(path.c_str(), content.data(), content.size());
}

/*
 * Iterate over the given raw file content using a caller supplied read buffer
 * size. A small buffer forces records to span file blocks, exercising the
 * block boundary handling. The pairs are allocated to exactly the count
 * given.
 */
static TestState iterateRaw(
	const string& content,
	size_t bufferSize,
	uint16_t pairCount = 8) {
	string filePath = getFileWithPath("quotefile");
	writeRawFile(filePath, content);

	vector<char> buffer(bufferSize, 0);
	vector<char> key((size_t)pairCount * 256);
	vector<char> value((size_t)pairCount * 256);
	vector<KeyValuePair> pairs(pairCount);
	for (uint16_t i = 0; i < pairCount; i++) {
		pairs[i] = { &key[(size_t)i * 256], 256, &value[(size_t)i * 256], 256 };
	}
	TestState state;
	fiftyoneDegreesYamlFileIterateWithLimit(
		filePath.c_str(),
		buffer.data(),
		bufferSize,
		pairs.data(),
		pairCount,
		-1,
		&state,
		testCallBack);
	deleteTestFile(filePath);
	return state;
}

/*
 * Read back the single value from a single "header.X: ..." record.
 */
static string valueOf(const string& record) {
	TestState s = iterateRaw(record, 500);
	if (s.size() == 1 && s[0].size() == 1) {
		return s[0][0].value;
	}
	return string("<unexpected docs=") + std::to_string(s.size()) + ">";
}

TEST(YamlFileQuoteTests, DoubleQuoteWrappedSingleQuoteStripped) {
	ASSERT_EQ(string("'hello world"), valueOf("header.ua: \"'hello world\""));
}

TEST(YamlFileQuoteTests, DoubleQuoteWrappedLeadingWhitespace) {
	ASSERT_EQ(string(" 'hello world"), valueOf("header.ua: \" 'hello world\""));
}

// Check client Hint values are NOT stripped of doublr quotes.
TEST(YamlFileQuoteTests, ClientHintDoubleQuotesPreserved) {
	string ch = "\"Not.A/Brand\";v=\"8\", \"Chromium\";v=\"126\"";
	ASSERT_EQ(ch, valueOf("header.sec-ch-ua: " + ch));
}

TEST(YamlFileQuoteTests, ClientHintSingleQuoteWrappedUnwrapped) {
	ASSERT_EQ(string("\"Chromium\";v=\"8\""),
		valueOf("header.sec-ch-ua: '\"Chromium\";v=\"8\"'"));
}

TEST(YamlFileQuoteTests, SingleQuoteMidStringUntouched) {
	ASSERT_EQ(string("hello' world"), valueOf("header.ua: hello' world"));
}
TEST(YamlFileQuoteTests, SingleQuoteTrailingUntouched) {
	ASSERT_EQ(string("hello world'"), valueOf("header.ua: hello world'"));
}

TEST(YamlFileQuoteTests, SingleQuoteWrappingStillStripped) {
	ASSERT_EQ(string("hello world"), valueOf("header.ua: 'hello world'"));
}

// Check that a double-quote wrapped value as the last pair of a document,
// read with a tiny buffer (so the value spans several file blocks) is still 
// unwrapped.
TEST(YamlFileQuoteTests, DoubleQuoteWrappedAcrossBlocks) {
	TestState s = iterateRaw("header.ua: \"'spanning value\"", 4);
	ASSERT_EQ((size_t)1, s.size());
	ASSERT_EQ((size_t)1, s[0].size());
	ASSERT_EQ(string("'spanning value"), s[0][0].value);
}

// An empty file is not a document and must yield no pairs.
TEST(YamlFileDocumentTests, EmptyFileYieldsNoDocuments) {
	ASSERT_EQ((size_t)0, iterateRaw("", 500).size());
}

// A file of only blank lines must not emit a phantom empty pair.
TEST(YamlFileDocumentTests, BlankLinesYieldNoDocuments) {
	ASSERT_EQ((size_t)0, iterateRaw("\n\n\n", 500).size());
	ASSERT_EQ((size_t)0, iterateRaw("\r\n\r\n", 500).size());
}

// A single pair with no trailing newline is returned in full.
TEST(YamlFileDocumentTests, SinglePairNoTrailingNewLine) {
	TestState s = iterateRaw("header.a: 1", 500);
	ASSERT_EQ((size_t)1, s.size());
	ASSERT_EQ((size_t)1, s[0].size());
	ASSERT_EQ(string("1"), s[0][0].value);
}

// The last document is returned even with no terminating separator or newline.
TEST(YamlFileDocumentTests, LastDocumentReturnedAtEof) {
	TestState s = iterateRaw("header.a: 1\nheader.b: 2\n---\nheader.c: 3", 500);
	ASSERT_EQ((size_t)2, s.size());
	ASSERT_EQ((size_t)2, s[0].size());
	ASSERT_EQ((size_t)1, s[1].size());
	ASSERT_EQ(string("3"), s[1][0].value);
}

// A document with more pairs than the array holds gives the pairs that fit,
// and the next document is read from its start.
TEST(YamlFileDocumentTests, MorePairsThanTheArrayHolds) {
	TestState s = iterateRaw(
		"header.a: 1\nheader.b: 2\nheader.c: 3\nheader.d: 4\n---\n"
		"header.e: 5",
		500,
		2);
	ASSERT_EQ((size_t)2, s.size());
	ASSERT_EQ((size_t)2, s[0].size());
	ASSERT_EQ(string("1"), s[0][0].value);
	ASSERT_EQ(string("2"), s[0][1].value);
	ASSERT_EQ((size_t)1, s[1].size());
	ASSERT_EQ(string("5"), s[1][0].value);
}

// With no pairs to fill, nothing is read into them and no document is given.
TEST(YamlFileDocumentTests, NoPairsInTheArray) {
	ASSERT_EQ((size_t)0, iterateRaw("header.a: 1\n---\nheader.b: 2", 500, 0).size());
}

// CRLF line endings, read with a tiny buffer, produce the same documents.
TEST(YamlFileDocumentTests, CrlfWithSmallBuffer) {
	string content = "header.a: 1\r\nheader.b: 2\r\n---\r\nheader.c: 3";
	for (size_t bs = 2; bs <= (size_t)8; bs++) {
		TestState s = iterateRaw(content, bs);
		ASSERT_EQ((size_t)2, s.size()) << "buffer size " << bs;
		ASSERT_EQ((size_t)2, s[0].size()) << "buffer size " << bs;
		ASSERT_EQ((size_t)1, s[1].size()) << "buffer size " << bs;
	}
}

/**
 * Test that a value that is only an opening quote is empty, and that the
 * character before the value in memory is left as it is.
 */
TEST(YamlFileTests, ValueThatIsOnlyAQuoteIsEmpty) {
	const string filePath = getFileWithPath("quotefile");
	createTestFile(filePath, { "---", "key: '", "---" }, true);
	char key[16] = { 0 };
	char value[17];
	memset(value, '\'', sizeof(value));
	KeyValuePair pairs[] = { { key, sizeof(key), value + 1, sizeof(value) - 1 } };
	char buffer[64];
	TestState state;
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesYamlFileIterate(
			filePath.c_str(),
			buffer,
			sizeof(buffer),
			pairs,
			1,
			&state,
			testCallBack));
	ASSERT_EQ((size_t)1, state.size());
	ASSERT_EQ((size_t)1, state[0].size());
	EXPECT_EQ("key", state[0][0].key);
	EXPECT_EQ("", state[0][0].value);
	EXPECT_EQ('\'', value[0]);
	deleteTestFile(filePath);
}
