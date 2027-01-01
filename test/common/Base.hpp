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

#ifndef FIFTYONE_DEGREES_TESTS_BASE_INCLUDED
#define FIFTYONE_DEGREES_TESTS_BASE_INCLUDED

#include "pch.h"
#ifdef _MSC_FULL_VER
#define _CRTDBG_MAP_ALLOC
#include <cstdlib>
#include <crtdbg.h>
#endif
#include <stdio.h>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>
#ifdef _MSC_VER
#include <process.h>
#define TEST_PROCESS_ID _getpid
#else
#include <unistd.h>
#define TEST_PROCESS_ID getpid
#endif
#include "../../src/common/Exceptions.hpp"
#include "../../src/common/memory.h"
#include "../../src/common/file.h"
#include "../../src/common/collection.h"

/*
 * The return type of a test thread routine, and the value it returns, so that
 * a routine has the type FIFTYONE_DEGREES_THREAD_ROUTINE and is passed to
 * runThreads without a cast. On Windows that includes the calling convention
 * CreateThread uses.
 */
#ifdef _MSC_VER
#define TEST_THREAD_RESULT DWORD WINAPI
#define TEST_THREAD_DONE 0
#else
#define TEST_THREAD_RESULT void*
#define TEST_THREAD_DONE nullptr
#endif

// Stops a test that has no data file, leaving the function the macro is used
// in. The googletest of the Visual Studio projects has no skip that stops a
// test from its set up, so the test fails there.
#ifdef GTEST_SKIP_
#define SKIP_NO_DATA_FILE() GTEST_SKIP()
#else
#define SKIP_NO_DATA_FILE() GTEST_FAIL()
#endif

#if defined(_DEBUG) && defined(_MSC_FULL_VER)
#define _CRTDBG_MAP_ALLOC
/* Sampled memory states used to check for memory leaks. */
typedef struct memoryStates_t {
	_CrtMemState s1;
	_CrtMemState s2;
} memoryStates;
#endif

/**
 * When used with the tests and configurations other than DEBUG and RELEASE the
 * example might be compiled differently to the underlying library where
 * NO_THREADING and MEMORY_ONLY might have been used. This check is needed to
 * ensure that the macro will not fail if there is no release method in the
 * library that created the item being released.
 */
#define TEST_COLLECTION_RELEASE(c,i) \
if (c->release != NULL) {\
    FIFTYONE_DEGREES_COLLECTION_RELEASE(c, &i);\
}

/**
 * Skips a test that needs the data file to be read after it has loaded. A
 * memory only build always loads the whole of the file, so it has no other
 * kind of collection, no cache and no pool of file handles.
 */
#define SKIP_IN_MEMORY_ONLY_BUILD() \
if (fiftyoneDegreesCollectionGetIsMemoryOnly()) {\
    GTEST_SKIP() << "A memory only build loads the whole data file.";\
}

using std::stringstream;
using std::cout;

/**
 * Returns the status an exception holds. A build with exceptions disabled has
 * none to hold, so there the status is always the one of an exception that was
 * never set.
 * @param exception to get the status of
 * @return the status
 */
static inline fiftyoneDegreesStatusCode exceptionStatus(
	const fiftyoneDegreesException *exception) {
#ifdef FIFTYONE_DEGREES_EXCEPTIONS_DISABLED
	(void)exception;
	return FIFTYONE_DEGREES_STATUS_NOT_SET;
#else
	return exception->status;
#endif
}

/**
 * Returns the status an exception holds, for a test that has more to check
 * than the exception. A build with exceptions disabled has none to hold, so
 * there it returns the status expected and the test goes on.
 * @param exception to get the status of
 * @param expected status the test looks for
 * @return the status
 */
static inline fiftyoneDegreesStatusCode exceptionStatusOr(
	const fiftyoneDegreesException *exception,
	const fiftyoneDegreesStatusCode expected) {
#ifdef FIFTYONE_DEGREES_EXCEPTIONS_DISABLED
	(void)exception;
	return expected;
#else
	(void)expected;
	return exception->status;
#endif
}

/**
 * Skips a test that fails unless an exception is set, which never happens in a
 * build with exceptions disabled.
 */
#ifdef FIFTYONE_DEGREES_EXCEPTIONS_DISABLED
/**
 * Always true. It's in Base.cpp, so a test is compiled without knowing that,
 * and there's no warning that the rest of it is unreachable.
 */
bool exceptionsAreDisabled();
#define SKIP_WITHOUT_EXCEPTIONS() \
if (exceptionsAreDisabled()) {\
    GTEST_SKIP() << "Exceptions are disabled, so none is set.";\
}
#else
#define SKIP_WITHOUT_EXCEPTIONS()
#endif

/**
 * Returns the name with this process's id added. ctest runs each test in its
 * own process, several at once, so a file or folder a test makes under a
 * fixed name would be shared with the tests running at the same time.
 * @param name of the file or folder
 * @return the name followed by an underscore and the process id
 */
static inline std::string testProcessName(const char *name) {
	return std::string(name) + "_" + std::to_string(TEST_PROCESS_ID());
}

/**
 * Copies a data file for a test to change. A copy keeps the permissions of
 * the file it was made from, so the copy of a read-only data file is made
 * writable. A file already there is removed first, as a read-only one can't be
 * overwritten.
 * @param from the data file
 * @param to the copy, which replaces any file there
 */
static inline void copyDataFile(
	const std::string &from,
	const std::string &to) {
	std::filesystem::remove(to);
	std::filesystem::copy_file(from, to);
	// A file system without permissions can refuse the change to a copy that is
	// already writable. The test's own write reports a copy that isn't.
	std::error_code notChanged;
	std::filesystem::permissions(
		to,
		std::filesystem::perms::owner_write,
		std::filesystem::perm_options::add,
		notChanged);
}

/**
 * Adds a test to check the value returned by a get method is equal to the
 * expected value.
 * @param c the test class name being tested
 * @param i the instance of the class being tested
 * @param p the name of the property to be returned
 * @param a optionally any attributes to be passed to the get method
 */
#define TEST_PROPERTY_STRING_EQUAL(c,i,p,a,e) \
TEST_F (c, Property##p) { \
	string value = instance->get##p(a); \
	ASSERT_EQ(value, "e") << "Expected '" << expected << \
		"' but returned '" << value << "'"; \
}

 /**
 * Adds a test to check the value returned by a get method is equal to the
 * expected value.
 * @param c the test class name being tested
 * @param i the instance of the class being tested
 * @param p the name of the property to be returned
 * @param a optionally any attributes to be passed to the get method
 */
#define TEST_PROPERTY_EQUAL(c,p,a,e) \
TEST_F (c, Get##p) { \
	ASSERT_EQ(instance->get##p(a), e) << "Expected '" << e << \
		"' but returned '" << instance->get##p(a) << "'"; \
}

 /**
  * Generates a base test class header for the class provided.
  */
#define TEST_CLASS(c,i) \
class c##Test : public Base { \
public: \
	void SetUp() { Base::SetUp(); instance = new FiftyoneDegrees::Common::c(i); }; \
	void TearDown() { delete instance; Base::TearDown(); }; \
	FiftyoneDegrees::Common::c *instance; \
};

/**
 * Base test class used to carry out memory leak checks. All test classes
 * extending this will be subject to checks ensuring that all memory allocated
 * during the test is cleared up. This class also adds the ability to check
 * that the expected amount of memory is allocated by setting the expected
 * allocation.
 */
class Base : public ::testing::Test {
protected:
	Base();
	virtual void SetUp();
	virtual void TearDown();
	void SetUpMemoryCheck();
	size_t PerformMemoryCheck();
	string GetFilePath(string dataFolderName, string fileName);
	void AssertStatus(fiftyoneDegreesStatusCode status, const char *fileName);
	void runThreads(
		int concurrency,
		FIFTYONE_DEGREES_THREAD_ROUTINE runThread);
private:
	/**
	 * True once the test has taken its memory checkpoint. It is static, as
	 * one test runs at a time, because a member would pad test classes with
	 * aligned members, which a Windows build treats as an error.
	 */
	static bool checkpointTaken;
#if defined(_DEBUG) && defined(_MSC_FULL_VER)
	memoryStates _states;
#endif
};

#endif