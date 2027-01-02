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
 
#include "pch.h"
#include "Allocator.hpp"
#include "Base.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdio.h>
#include <string>
#include <sys/stat.h>

#ifdef _MSC_VER
#include <share.h>
#endif

#include "../../src/common/exceptions.h"
#include "../../src/common/file.h"
#include "../../src/common/snprintf.h"


#ifndef _MSC_VER
#define _rmdir rmdir
#endif

static const std::string tempPath1Name = testProcessName("tmp1");
static const std::string tempPath2Name = testProcessName("tmp2");
static const std::string fileNameValue = testProcessName("tempfile");
static const char *tempPath1 = tempPath1Name.c_str();
static const char *tempPath2 = tempPath2Name.c_str();
static const char *fileName = fileNameValue.c_str();
static const std::string differentPrefixNameValue =
	testProcessName("a-different-prefix") + ".dat";
static const char *differentPrefixName = differentPrefixNameValue.c_str();
static const char someData[] = "some data";

/**
 * File test class used to test the functionality of file.c.
 */
class File : public Base {
public:
	File() : Base() {}

protected:
	fiftyoneDegreesFilePool pool;

	/**
	 * Calls the base setup method to enable memory leak checking and memory
	 * allocation checking.
	 */
	void SetUp() {
		Base::SetUp();
		createFile(fileName);
	}

	/**
	 * Releases the file pool structure if one was created. Then calls the base
	 * teardown method to check for memory leaks and compare expected and
	 * actual memory allocations.
	 */
	void TearDown() {
		removeFile(fileName);
		Base::TearDown();
	}

	/**
	 * Initialises a file pool structure with the specified concurrency using
	 * the init method in file.c. The expected memory allocation is calculated,
	 * and the actual memory allocation is tracked. The structure is freed
	 * automatically after each test, at which point the expected and actual
	 * memory allocation is checked for equality.
	 * @param concurrency the concurrency of the file pool
	 */
	void InitPool(int16_t concurrency) {
		fiftyoneDegreesStatusCode status;
		FIFTYONE_DEGREES_EXCEPTION_CREATE
		status = fiftyoneDegreesFilePoolInit(
			&pool,
			fileName, 
			concurrency, 
			exception);
		EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
		EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, status) <<
			"The file pool was not successfully initialised.";
	}

	/**
	 * Write a file to the file path provided using some sample data. The path
	 * to the file must exist. This method checks that the 51Degrees file
	 * operation was successful.
	 * @param file path to the file to create (including the file name)
	 */
	static void createFile(const char *file) {
		EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
			fiftyoneDegreesFileWrite(file, someData, strlen(someData))) <<
			"Data was not written to the file.";
	}

	/**
	 * Check if a file exists.
	 * @param file path to check
	 */
	static bool fileExists(const char* file) {
		FILE* f = NULL;
		if (fiftyoneDegreesFileOpen(file, &f) ==
			FIFTYONE_DEGREES_STATUS_SUCCESS) {
			fclose(f);
			return true;
		}
		else {
			return false;
		}
	}

	/**
	 * Create a directory at the path provided. The path to the directory must
	 * exist. This method checks that the 51Degrees file operation was
	 * successful.
	 * @param dir directory path to create
	 */
	static void createDir(const char *dir) {
		fiftyoneDegreesStatusCode status =
			fiftyoneDegreesFileCreateDirectory(dir);

		EXPECT_TRUE(
			status == FIFTYONE_DEGREES_STATUS_SUCCESS ||
			status == FIFTYONE_DEGREES_STATUS_FILE_EXISTS_ERROR) <<
			"The directory could not be created";
	}

	/**
	 * Delete the file at the file path provided. The file must exist. This
	 * method checks that the 51Degrees file operation was successful.
	 * @param file path to the file to remove (including the file name)
	 */
	static void removeFile(const char *file) {
		EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
			fiftyoneDegreesFileDelete(file)) <<
			"The file was not deleted.";
	}

	/**
	 * Delete the directory at the path provided. The directory must exist.
	 * This method checks that the file operation was successful.
	 * @param dir directory path to delete
	 */
	static void removeDir(const char *dir) {
		EXPECT_EQ(0, _rmdir(dir)) <<
			"The temporary directory was not removed.";
	}

	static bool isNumber(char ch) {
		return ch >= '0' && ch <= '9';
	}

	static bool isAlphabet(char ch) {
		return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
	}

	static void checkTempFileName(const char* mainFileName, char* dest) {
		char* tmp = dest;
		char* charPos = strchr(tmp, '-');
		EXPECT_EQ(0, strncmp(mainFileName, tmp, charPos - dest)) <<
			"First segment of the temporary name is not the main file name. " <<
			"Temp name is " << dest;

		tmp = charPos + 1;
		charPos = strchr(tmp, '-');
		EXPECT_NE(tmp, charPos);
		for (char* i = tmp; i < charPos; i++) {
			EXPECT_EQ(true, isNumber(*i)) <<
				"Expected a number but get '" << *i << "'";
		}

		tmp = charPos + 1;
		charPos = strchr(tmp, '\0');
		EXPECT_NE(tmp, charPos);
		EXPECT_EQ(TEMP_UNIQUE_STRING_LENGTH, charPos - tmp);
		for (char* i = tmp; i < charPos; i++) {
			EXPECT_EQ(true, isAlphabet(*i)) <<
				"Expected an alphabet but get '" << *i << "'";
		}
	}

	static void createTempFileName(const char* mainFileName, char* dest, size_t length) {
		EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
			fiftyoneDegreesFileAddTempFileName(mainFileName, dest, 0, length)) <<
			"Failed to create and add a temporary file name to a buffer.";
		checkTempFileName(mainFileName, dest);
	}
};

/**
 * Check that a file pool can be initialised and released without error.
 */
TEST_F(File, PoolInit) {
	int16_t concurrency = 4;
	InitPool(concurrency);
	fiftyoneDegreesFilePoolRelease(&pool);
}

/**
 * Check that a file pool for a file that does not exist returns the status of
 * the open, with an exception and without one, and can then be released.
 */
TEST_F(File, PoolInit_MissingFile) {
	const std::string missing = testProcessName("missing-pool-file");
	FIFTYONE_DEGREES_EXCEPTION_CREATE
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_FILE_NOT_FOUND,
		fiftyoneDegreesFilePoolInit(&pool, missing.c_str(), 2, exception));
	fiftyoneDegreesFilePoolRelease(&pool);
	// With no exception the returned status is the only report, as it is when
	// exceptions are disabled.
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_FILE_NOT_FOUND,
		fiftyoneDegreesFilePoolInit(&pool, missing.c_str(), 2, NULL));
	fiftyoneDegreesFilePoolRelease(&pool);
}

TEST_F(File, TempCreateFileNameWithoutExtension) {
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	createTempFileName(fileName, tempFileName, FIFTYONE_DEGREES_FILE_MAX_PATH);
}

TEST_F(File, TempCreateFileNameWithExtension) {
	const char* fileNameWithExtension = "tempfile.ext";
	const char* extension = strrchr(fileNameWithExtension, '.');
	int lenWithoutExtension = (int)(extension - fileNameWithExtension);
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	createTempFileName(fileNameWithExtension, tempFileName, FIFTYONE_DEGREES_FILE_MAX_PATH);
	EXPECT_EQ(0, strncmp(fileNameWithExtension, tempFileName, lenWithoutExtension));
	EXPECT_EQ(0, strncmp("-", tempFileName + lenWithoutExtension, 1));
}

/**
 * Check that a dot in a directory name is not taken as the start of the
 * extension.
 */
TEST_F(File, TempCreateFileNameWithDotInDirectory) {
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileAddTempFileName(
			"dir.ext/tempfile",
			tempFileName,
			0,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"Failed to create and add a temporary file name to a buffer.";
	checkTempFileName("tempfile", tempFileName);
}

TEST_F(File, TempCreateFilenameSmallBuffer) {
	char tempFileName[1];

	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
		fiftyoneDegreesFileAddTempFileName(fileName, tempFileName, 0, 1)) <<
		"Failed to create and add a temporary file name to a buffer.";
	EXPECT_EQ('\0', tempFileName[0]);
}

/**
 * Check a null destination is too small for the name, whatever length is
 * given with it.
 */
TEST_F(File, TempCreateFileNameNullDestination) {
	for (size_t length : { (size_t)0, (size_t)FIFTYONE_DEGREES_FILE_MAX_PATH }) {
		EXPECT_EQ(FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
			fiftyoneDegreesFileAddTempFileName(fileName, NULL, 0, length)) <<
			"Length " << length;
	}
}

/**
 * Check a name that needs all of the length, leaving no room for its null, is
 * too long rather than cut short, and that one more byte is enough.
 */
TEST_F(File, TempCreateFileNameFillingTheLength) {
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	createTempFileName(fileName, tempFileName, FIFTYONE_DEGREES_FILE_MAX_PATH);
	const size_t needed = strlen(tempFileName);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
		fiftyoneDegreesFileAddTempFileName(fileName, tempFileName, 0, needed));
	EXPECT_EQ('\0', tempFileName[0]);
	createTempFileName(fileName, tempFileName, needed + 1);
	EXPECT_EQ(needed, strlen(tempFileName));
}

TEST_F(File, TempCreateFileNameNoDup) {
	char tempFileNames[2][FIFTYONE_DEGREES_FILE_MAX_PATH];
	for (int i = 0; i < 2; i++) {
		createTempFileName(fileName, tempFileNames[i], FIFTYONE_DEGREES_FILE_MAX_PATH);
	}

	EXPECT_NE(0, strcmp(tempFileNames[0], tempFileNames[1]));
}

TEST_F(File, TempCreateEmptyPath) {
	const char* paths[] = { "" };
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(fileName, paths, 1, tempFileName, FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";
	EXPECT_NE('\0', tempFileName[0]) <<
		"The temporary file's path was not returned.";
	EXPECT_TRUE(fileExists(tempFileName)) <<
		"The temporary file was not created.";
	removeFile(tempFileName);
}

/**
 * Check that a temp file can be successfully created in the same directory as
 * the master file.
 */
TEST_F(File, TempFileCreateEmptyPath) {
	const char *paths[] = { "" };
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			paths,
			1,
			tempFileName,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";
	EXPECT_NE('\0', tempFileName[0]) <<
		"The temporary file's path was not returned.";
	EXPECT_TRUE(fileExists(tempFileName)) <<
		"The temporary file was not created.";
	removeFile(tempFileName);
}

/**
 * Check that a temp file can be successfully created in the same directory as
 * the master file when no directories are passed to the method.
 */
TEST_F(File, TempCreateDefaultPath) {
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(fileName, NULL, 0, tempFileName, FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";
	EXPECT_NE('\0', tempFileName[0]) <<
		"The temporary file's path was not returned.";
	EXPECT_TRUE(fileExists(tempFileName)) <<
		"The temporary file was not created.";
	removeFile(tempFileName);
}

/**
 * Check that a temp file can be successfully created in the same directory as
 * the master file when no directories are passed to the method.
 */
TEST_F(File, TempFileCreateDefaultPath) {
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			NULL,
			0,
			tempFileName,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";
	EXPECT_NE('\0', tempFileName[0]) <<
		"The temporary file's path was not returned.";
	removeFile(tempFileName);
}

/**
 * Check that a temp file cannot be created in a directory which does not
 * exist.
 */
TEST_F(File, TempCreateInvalidPath) {
	const char* paths[] = { tempPath1 };
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	EXPECT_NE(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(fileName, paths, 1, tempFileName, FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A missing directory was not reported.";
	EXPECT_EQ('\0', tempFileName[0]) <<
		"The temporary file's path was not returned.";
}

/**
 * Check that a temp file cannot be created in a directory which does not
 * exist.
 */
TEST_F(File, TempFileCreateInvalidPath) {
	const char *paths[] = { tempPath1 };
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	EXPECT_NE(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			paths,
			1,
			tempFileName,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A missing directory was not reported.";
	EXPECT_EQ('\0', tempFileName[0]) <<
		"The temporary file's path was not returned.";
}

/**
 * Check that a temp file can be successfully created in a directory passed to
 * the method.
 */
TEST_F(File, TempCreateValidPath) {
	const char* paths[] = { tempPath1 };
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	createDir(tempPath1);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(fileName, paths, 1, tempFileName, FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";
	EXPECT_NE('\0', tempFileName[0]) <<
		"The temporary file's path was not returned.";
	EXPECT_TRUE(fileExists(tempFileName)) <<
		"The temporary file was not created.";
	removeFile(tempFileName);
	removeDir(tempPath1);
}

/**
 * Check that a temp file can be successfully created in a directory passed to
 * the method.
 */
TEST_F(File, TempFileCreateValidPath) {
	const char *paths[] = { tempPath1 };
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	createDir(tempPath1);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			paths,
			1,
			tempFileName,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";
	EXPECT_NE('\0', tempFileName[0]) <<
		"The temporary file's path was not returned.";
	EXPECT_TRUE(fileExists(tempFileName)) <<
		"The temporary file was not created.";
	removeFile(tempFileName);
	removeDir(tempPath1);
}

/*
 * Check is the right status code is returned if the destination length is not
 * big enough without paths
 */
TEST_F(File, TempCreateSmallBufferWithoutPaths) {
	char tempFileName[1];
	tempFileName[0] = '\0';
	createDir(tempPath1);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
		fiftyoneDegreesFileNewTempFile(fileName, NULL, 0, tempFileName, 1)) <<
		"Expected file path too long status.";
	EXPECT_EQ('\0', tempFileName[0]) <<
		"Expected string buffer to be set to zeros.";
	removeDir(tempPath1);
}

/*
 * Check is the right status code is returned if the destination length is not
 * big enough with paths
 */
TEST_F(File, TempCreateSmallBufferWithPaths) {
	const char* paths[] = { tempPath1 };
	char tempFileName[1];
	tempFileName[0] = '\0';
	createDir(tempPath1);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
		fiftyoneDegreesFileNewTempFile(fileName, paths, 1, tempFileName, 1)) <<
		"Expected file path too long status.";
	EXPECT_EQ('\0', tempFileName[0]) <<
		"Expected string buffer to be set to zeros.";
	removeDir(tempPath1);
}

/*
 * Check is the right status code is returned if the destination length is 0
 * with paths
 */
TEST_F(File, TempCreateZeroBufferWithPaths) {
	const char* paths[] = { tempPath1 };
	createDir(tempPath1);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
		fiftyoneDegreesFileNewTempFile(fileName, paths, 1, NULL, 0)) <<
		"Expected file path too long status.";
	removeDir(tempPath1);
}

/*
 * Check is the right status code is returned if the destination length is 0
 * without paths
 */
TEST_F(File, TempCreateZeroBufferWithoutPaths) {
	createDir(tempPath1);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
		fiftyoneDegreesFileNewTempFile(fileName, NULL, 0, NULL, 0)) <<
		"Expected file path too long status.";
	removeDir(tempPath1);
}

/**
 * Check a path that fills the destination with its separator, leaving no room
 * for the name, is too long and that nothing is written after the
 * destination. The path is in a folder that does not exist, so no file is
 * made if the check fails.
 */
TEST_F(File, TempCreatePathFillingTheBuffer) {
	const char* paths[] = { "absent/folder" };
	const size_t length = strlen(paths[0]) + 1;
	char buffer[FIFTYONE_DEGREES_FILE_MAX_PATH];
	memset(buffer, 'x', sizeof(buffer));
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
		fiftyoneDegreesFileNewTempFile(fileName, paths, 1, buffer, length));
	for (size_t i = length; i < sizeof(buffer); i++) {
		ASSERT_EQ('x', buffer[i]) <<
			"Byte " << i << " after the destination was written.";
	}
}

/*
 * Check if only one temp file is created in the target path
 */
TEST_F(File, TempFileCreateInvalidAndValidPaths) {
	const char* paths[] = { tempPath1, tempPath2 };
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	createDir(tempPath2);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName, paths, 2, tempFileName, FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";
	EXPECT_NE('\0', tempFileName[0]) <<
		"The temporary file's path was not returned.";
	EXPECT_TRUE(fileExists(tempFileName)) <<
		"The temporary file was not created.";
	EXPECT_EQ(0, strncmp(tempPath2, tempFileName, strlen(tempPath2))) <<
		"The temporary file was created in the wrong path.";
	removeFile(tempFileName);
	removeDir(tempPath2);
}

/**
 * Check that a file can be copied successfully, and that all the data has been
 * copied.
 */
TEST_F(File, FileCopy) {
	FILE *orig, *copy;
	const char *copiedFileName = "copiedfile";
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
			fiftyoneDegreesFileCopy(fileName, copiedFileName));
	fiftyoneDegreesFileOpen(fileName, &orig);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileOpen(copiedFileName, &copy));
	fseek(orig, 0, SEEK_END);
	fseek(copy, 0, SEEK_END);
	EXPECT_EQ(ftell(orig), ftell(copy));
	fclose(copy);
	fclose(orig);
	removeFile(copiedFileName);
}

#ifndef _WIN32
/** Sets the umask of the process until it goes out of scope. */
class Umask {
public:
	Umask(mode_t mask) : original(umask(mask)) {}
	~Umask() { umask(original); }
private:
	mode_t original;
};

/** Gets the permissions of a file. */
static int permissionsOf(const char *path) {
	struct stat details;
	EXPECT_EQ(0, stat(path, &details)) << path;
	return details.st_mode & (S_IRWXU | S_IRWXG | S_IRWXO);
}

/**
 * Check that a written file has the permissions the umask gives, that only
 * the owner can write to a copy or a temp file, and that the umask is kept.
 */
TEST_F(File, Permissions_FollowUmask) {
	struct {
		mode_t mask;
		int written;
		int copied;
	} testData[] = {
		{ 0, 0666, 0644 },
		{ 0002, 0664, 0644 },
		{ 0022, 0644, 0644 },
		{ 0027, 0640, 0640 },
		{ 0077, 0600, 0600 }
	};
	const std::string written = testProcessName("permissions-written");
	const std::string copied = testProcessName("permissions-copied");
	char temp[FIFTYONE_DEGREES_FILE_MAX_PATH];
	for (const auto &data : testData) {
		Umask mask(data.mask);
		createFile(written.c_str());
		EXPECT_EQ(
			FIFTYONE_DEGREES_STATUS_SUCCESS,
			fiftyoneDegreesFileCopy(fileName, copied.c_str()));
		EXPECT_EQ(
			FIFTYONE_DEGREES_STATUS_SUCCESS,
			fiftyoneDegreesFileNewTempFile(
				fileName, NULL, 0, temp, sizeof(temp)));
		EXPECT_EQ(data.written, permissionsOf(written.c_str())) << data.mask;
		EXPECT_EQ(data.copied, permissionsOf(copied.c_str())) << data.mask;
		EXPECT_EQ(data.copied, permissionsOf(temp)) << data.mask;
		EXPECT_EQ(data.mask, umask(data.mask));
		removeFile(written.c_str());
		removeFile(copied.c_str());
		removeFile(temp);
	}
}
#endif

/**
 * Check that a file which is already open elsewhere with write access can
 * still be opened for reading without an error. This reproduces the scenario
 * in issue #118 where a data file is being generated/written by another
 * process (using read/write access while sharing read access) and needs to be
 * read concurrently. Before the fix the Windows implementation used fopen_s,
 * which opens files without sharing and therefore failed with a permission
 * error in this case.
 */
TEST_F(File, OpenWhileInUse) {
	// Open the file with write access while permitting others to read it.
	// This mirrors a writer using FileAccess.ReadWrite with FileShare.Read.
	FILE *writer;
#ifdef _MSC_VER
	writer = _fsopen(fileName, "rb+", _SH_DENYNO);
#else
	writer = fopen(fileName, "rb+");
#endif
	ASSERT_NE((FILE *)NULL, writer) <<
		"Could not open the file with write access to set up the test.";

	// Now open the same file for reading. This must succeed even though the
	// file is in use.
	FILE *reader = NULL;
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileOpen(fileName, &reader)) <<
		"A file which is already in use could not be opened for reading.";

	if (reader != NULL) {
		fclose(reader);
	}
	fclose(writer);
}

/**
 * Check that a directory can be created, and returns the correct status.
 */
TEST_F(File, DirectoryCreate) {
	struct stat dir;

	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileCreateDirectory(tempPath1)) <<
		"The method did not report the operation successful.";
	ASSERT_TRUE(
		(stat(tempPath1, &dir) == 0 &&
			(dir.st_mode & S_IFMT) == S_IFDIR)) <<
		"The directory was not created.";
	removeDir(tempPath1);
}

/**
 * Check that an existing temporary file can be found by the get existing temp
 * file method, and that the path returned is correct.
 */
TEST_F(File, TempExists) {
	const char *paths[] = { tempPath1 };
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char foundFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	// Make the temp directory to use.
	createDir(tempPath1);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(fileName, paths, 1, tempFileName, FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";

	EXPECT_TRUE(fiftyoneDegreesFileGetExistingTempFile(
		fileName,
		paths,
		1,
		-1,
		foundFileName)) <<
		"The existing temporary file was not found.";
	EXPECT_STREQ(tempFileName, foundFileName) <<
		"The matching file name was not written to the memory passed in.";

	removeFile(tempFileName);
	removeDir(tempPath1);
}

/**
 * Check that an existing temporary file can be found and deleted by the
 * delete existing temp file method, and that the number of deleted files
 * returned is correct.
 */
TEST_F(File, TempExists_Delete) {
	const char *paths[] = { tempPath1 };
	char tempFileName1[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char tempFileName2[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char foundFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName1[0] = '\0';
	tempFileName2[0] = '\0';
	// Make the temp directory to use.
	createDir(tempPath1);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(fileName, paths, 1, tempFileName1, FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(fileName, paths, 1, tempFileName2, FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";

	EXPECT_TRUE(fiftyoneDegreesFileGetExistingTempFile(
		fileName,
		paths,
		1,
		-1,
		foundFileName)) <<
		"The existing temporary file was not found.";

	EXPECT_EQ(2,
		fiftyoneDegreesFileDeleteUnusedTempFiles(fileName, paths, 1, -1)) <<
		"2 temporary files should have been deleted.";

	EXPECT_FALSE(fiftyoneDegreesFileGetExistingTempFile(
		fileName,
		paths,
		1,
		-1,
		foundFileName)) <<
		"The existing temporary file was not deleted.";

	removeDir(tempPath1);
}

/**
 * Check that an existing temporary file is found when it is only in the
 * second of the directories passed to the method, and that the path returned
 * is the path of that file.
 */
TEST_F(File, TempExists_SecondPath) {
	const char *paths[] = { tempPath1, tempPath2 };
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char foundFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	foundFileName[0] = '\0';
	createDir(tempPath1);
	createDir(tempPath2);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			&paths[1],
			1,
			tempFileName,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created in the second directory.";

	EXPECT_TRUE(fiftyoneDegreesFileGetExistingTempFile(
		fileName,
		paths,
		2,
		-1,
		foundFileName)) <<
		"The existing temporary file in the second directory was not found.";
	EXPECT_STREQ(tempFileName, foundFileName) <<
		"The matching file name was not written to the memory passed in.";

	removeFile(tempFileName);
	removeDir(tempPath1);
	removeDir(tempPath2);
}

/**
 * Check that unused temporary files are deleted from every directory passed
 * to the delete method, and not only the first, and that the number of
 * deleted files returned counts both.
 */
TEST_F(File, TempExists_DeleteEveryPath) {
	const char *paths[] = { tempPath1, tempPath2 };
	char tempFileName1[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char tempFileName2[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName1[0] = '\0';
	tempFileName2[0] = '\0';
	createDir(tempPath1);
	createDir(tempPath2);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			&paths[0],
			1,
			tempFileName1,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created in the first directory.";
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			&paths[1],
			1,
			tempFileName2,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created in the second directory.";

	EXPECT_EQ(2,
		fiftyoneDegreesFileDeleteUnusedTempFiles(fileName, paths, 2, -1)) <<
		"2 temporary files should have been deleted.";

	EXPECT_FALSE(fileExists(tempFileName1)) <<
		"The temporary file in the first directory was not deleted.";
	EXPECT_FALSE(fileExists(tempFileName2)) <<
		"The temporary file in the second directory was not deleted.";

	// Remove anything left behind so the directories can be removed.
	if (fileExists(tempFileName1)) {
		removeFile(tempFileName1);
	}
	if (fileExists(tempFileName2)) {
		removeFile(tempFileName2);
	}
	removeDir(tempPath1);
	removeDir(tempPath2);
}

/**
 * Check that a temporary file is created only in the first of two writable
 * directories, as the directories are used in order of preference.
 */
TEST_F(File, TempFileCreate_FirstOfTwoPaths) {
	const char *paths[] = { tempPath1, tempPath2 };
	const std::string first = std::string(tempPath1) + "/";
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char foundFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	foundFileName[0] = '\0';
	createDir(tempPath1);
	createDir(tempPath2);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			paths,
			2,
			tempFileName,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";
	EXPECT_EQ(0, strncmp(first.c_str(), tempFileName, first.size())) <<
		"The temporary file '" << tempFileName << "' is not in the first " <<
		"directory.";
	EXPECT_FALSE(fiftyoneDegreesFileGetExistingTempFile(
		fileName,
		&paths[1],
		1,
		-1,
		foundFileName)) <<
		"A copy '" << foundFileName << "' was also left in the second " <<
		"directory.";

	EXPECT_EQ(1,
		fiftyoneDegreesFileDeleteUnusedTempFiles(fileName, paths, 2, -1)) <<
		"There should be one temporary file in the two directories.";
	removeDir(tempPath1);
	removeDir(tempPath2);
}

/**
 * Check that a temporary file is created in the first directory when the
 * second directory does not exist, rather than failing on the second.
 */
TEST_F(File, TempFileCreate_SecondPathMissing) {
	const char *paths[] = { tempPath1, tempPath2 };
	const std::string first = std::string(tempPath1) + "/";
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	createDir(tempPath1);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			paths,
			2,
			tempFileName,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created when only the first directory " <<
		"exists.";
	EXPECT_EQ(0, strncmp(first.c_str(), tempFileName, first.size())) <<
		"The temporary file '" << tempFileName << "' is not in the first " <<
		"directory.";
	EXPECT_TRUE(fileExists(tempFileName)) <<
		"The temporary file was not created.";

	EXPECT_EQ(1,
		fiftyoneDegreesFileDeleteUnusedTempFiles(fileName, paths, 1, -1)) <<
		"There should be one temporary file in the first directory.";
	removeDir(tempPath1);
}

/**
 * Check that a temporary file is created in the second directory when the
 * first directory does not exist.
 */
TEST_F(File, TempFileCreate_FirstPathMissing) {
	const char *paths[] = { tempPath1, tempPath2 };
	const std::string second = std::string(tempPath2) + "/";
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	createDir(tempPath2);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			paths,
			2,
			tempFileName,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created when only the second directory " <<
		"exists.";
	EXPECT_EQ(0, strncmp(second.c_str(), tempFileName, second.size())) <<
		"The temporary file '" << tempFileName << "' is not in the second " <<
		"directory.";
	EXPECT_TRUE(fileExists(tempFileName)) <<
		"The temporary file was not created.";

	EXPECT_EQ(1,
		fiftyoneDegreesFileDeleteUnusedTempFiles(
			fileName, &paths[1], 1, -1)) <<
		"There should be one temporary file in the second directory.";
	removeDir(tempPath2);
}

#ifndef __APPLE__

/**
 * Check that an existing temporary file (which is in use) can be found and is
 * not deleted by the delete existing temp file method, and that the number of
 * deleted files returned is correct.
 */
TEST_F(File, TempExists_DeleteInUse) {
	const char *paths[] = { tempPath1 };
	char tempFileName1[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char tempFileName2[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char foundFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName1[0] = '\0';
	tempFileName2[0] = '\0';
	// Make the temp directory to use.
	createDir(tempPath1);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			paths,
			1,
			tempFileName1,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			paths,
			1,
			tempFileName2,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";

	EXPECT_TRUE(fiftyoneDegreesFileGetExistingTempFile(
		fileName,
		paths,
		1,
		-1,
		foundFileName)) <<
		"The existing temporary file was not found.";

	FILE *handle;
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileOpen(foundFileName, &handle)) <<
		"The temp file could not be opened.";

	EXPECT_EQ(1,
		fiftyoneDegreesFileDeleteUnusedTempFiles(fileName, paths, 1, -1)) <<
		"1 temporary file should have been deleted.";

	EXPECT_TRUE(fiftyoneDegreesFileGetExistingTempFile(
		fileName,
		paths,
		1,
		-1,
		foundFileName)) <<
		"The existing temporary file was deleted even though it was in use.";

	fclose(handle);
	removeFile(foundFileName);
	removeDir(tempPath1);
}

/**
 * Check that temporary file which is not prefixed with the same base name is
 * not deleted by the delete existing temp file method, and that the number of
 * deleted files returned is correct.
 */
TEST_F(File, TempExists_DeleteDifferentPrefix) {
	const char *paths[] = { tempPath1 };
	char tempFileName1[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char tempFileName2[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName1[0] = '\0';
	tempFileName2[0] = '\0';
	// Make the temp directory to use.
	createDir(tempPath1);
	createFile(differentPrefixName);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			paths,
			1,
			tempFileName1,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			differentPrefixName,
			paths,
			1,
			tempFileName2,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";
	EXPECT_EQ(1,
		fiftyoneDegreesFileDeleteUnusedTempFiles(fileName, paths, 1, -1)) <<
		"1 temporary file should have been deleted.";

	EXPECT_TRUE(fiftyoneDegreesFileGetExistingTempFile(
		differentPrefixName,
		paths,
		1,
		-1,
		tempFileName2)) <<
		"The existing temporary file was deleted even though it had a different prefix.";

	removeFile(tempFileName2);
	removeFile(differentPrefixName);
	removeDir(tempPath1);
}

#endif

/**
 * Check that an existing temporary file can be found by the get existing temp
 * file method when only the first n bytes are compared, and that the path
 * returned is correct.
 */
TEST_F(File, TempExists_ComparePortion) {
	const char *paths[] = { tempPath1 };
	long bytesToCompare = 4;
	char alteredData[sizeof(someData)];
	memcpy(alteredData, someData, sizeof(someData));

	// Modify some of the data in altered data to make the temp file different
	// for the purposes of this test.
	alteredData[bytesToCompare]++;

	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char foundFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	// Make the temp directory to use.
	createDir(tempPath1);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			paths,
			1,
			tempFileName,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileWrite(
			tempFileName,
			(void*)alteredData,
			strlen(alteredData))) <<
		"Data was not written to the file.";

	EXPECT_FALSE(fiftyoneDegreesFileGetExistingTempFile(
		fileName,
		paths,
		1,
		bytesToCompare + 1,
		foundFileName)) <<
		"An incorrect temporary file was returned.";

	EXPECT_TRUE(fiftyoneDegreesFileGetExistingTempFile(
		fileName,
		paths,
		1,
		bytesToCompare,
		foundFileName)) <<
		"The existing temporary file was not found.";
	EXPECT_STREQ(tempFileName, foundFileName) <<
		"The matching file name was not written to the memory passed in.";

	removeFile(tempFileName);
	removeDir(tempPath1);
}

/**
 * Check that the get existing temp file method returns false if a matching
 * file is not found.
 */
TEST_F(File, TempDoesNotExist) {
	const char *paths[] = { tempPath1 };
	char foundFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	// Make the temp directory to use.
	createDir(tempPath1);
	EXPECT_FALSE(fiftyoneDegreesFileGetExistingTempFile(
		fileName,
		paths,
		1,
		-1,
		foundFileName)) <<
		"An existing temporary file does not exist yet, so false should " <<
		"have been returned.";
	removeDir(tempPath1);
}

/**
 * Check that the get existing temp file method returns false if a file matches
 * but is the master file passed in.
 */
TEST_F(File, TempDoesNotMatchSelf) {
	const char *paths[] = { tempPath1 };
	char tempFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char foundFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	tempFileName[0] = '\0';
	// Make the temp directory to use.
	createDir(tempPath1);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileNewTempFile(
			fileName,
			paths,
			1,
			tempFileName,
			FIFTYONE_DEGREES_FILE_MAX_PATH)) <<
		"A temporary file was not created.";

	EXPECT_FALSE(fiftyoneDegreesFileGetExistingTempFile(
		tempFileName,
		paths,
		1,
		-1,
		foundFileName)) <<
		"The same file was reported as a match for itself.";

	removeFile(tempFileName);
	removeDir(tempPath1);
}

/**
 * Check that a path longer than FIFTYONE_DEGREES_FILE_MAX_PATH is rejected
 * by the methods which search a path for temp files, and that nothing is
 * written to the destination.
 */
TEST_F(File, TempPathTooLong) {
	std::string longPath(FIFTYONE_DEGREES_FILE_MAX_PATH + 10, 'a');
	const char *paths[] = { longPath.c_str() };
	char foundFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	foundFileName[0] = '\0';
	EXPECT_FALSE(fiftyoneDegreesFileGetExistingTempFile(
		fileName,
		paths,
		1,
		-1,
		foundFileName)) <<
		"A path longer than the maximum should not be searched.";
	EXPECT_STREQ("", foundFileName) <<
		"Nothing should be written to the destination.";
	EXPECT_EQ(0, fiftyoneDegreesFileDeleteUnusedTempFiles(
		fileName,
		paths,
		1,
		-1)) <<
		"A path longer than the maximum should not be searched.";
}

/**
 * Check that a path which fills FIFTYONE_DEGREES_FILE_MAX_PATH, leaving no
 * room for the slash and null terminator, is also rejected.
 */
TEST_F(File, TempPathFillingTheBuffer) {
	std::string longPath(FIFTYONE_DEGREES_FILE_MAX_PATH - 1, 'a');
	const char *paths[] = { longPath.c_str() };
	char foundFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	foundFileName[0] = '\0';
	EXPECT_FALSE(fiftyoneDegreesFileGetExistingTempFile(
		fileName,
		paths,
		1,
		-1,
		foundFileName)) <<
		"A path with no room for a slash should not be searched.";
	EXPECT_STREQ("", foundFileName) <<
		"Nothing should be written to the destination.";
}

/**
 * Check that a path two characters shorter than the buffer, with no trailing
 * slash, is handled. A slash is added, which leaves no room for the search
 * pattern's * and terminator on Windows, so nothing is searched.
 */
TEST_F(File, TempPathTwoShortOfTheBuffer) {
	std::string longPath(FIFTYONE_DEGREES_FILE_MAX_PATH - 2, 'a');
	const char *paths[] = { longPath.c_str() };
	char foundFileName[FIFTYONE_DEGREES_FILE_MAX_PATH];
	foundFileName[0] = '\0';
	EXPECT_FALSE(fiftyoneDegreesFileGetExistingTempFile(
		fileName,
		paths,
		1,
		-1,
		foundFileName)) <<
		"A path that leaves no room for the search pattern should not be "
		"searched.";
	EXPECT_STREQ("", foundFileName) <<
		"Nothing should be written to the destination.";
}

/**
 * Check that an existing file is found by the getPath method, and that the
 * path it was found at is written correctly.
 */
TEST_F(File, GetPath) {
	char relativePath[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char absolutePath[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char foundPath[FIFTYONE_DEGREES_FILE_MAX_PATH];
	Snprintf(relativePath, FIFTYONE_DEGREES_FILE_MAX_PATH, "%s/%s", tempPath1, fileName);
	createDir(tempPath1);
	createFile(relativePath);

	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileGetPath(
			tempPath1,
			fileName,
			foundPath,
			sizeof(foundPath))) <<
		"The file was not found.";
	
    EXPECT_NE(GET_CURRENT_DIR(absolutePath, sizeof(absolutePath)), (char *)NULL);
	
	int written = Snprintf(absolutePath + strlen(absolutePath), FIFTYONE_DEGREES_FILE_MAX_PATH - strlen(absolutePath), "/%s", relativePath);
	if (written < 0 || written >= (int)(FIFTYONE_DEGREES_FILE_MAX_PATH - strlen(absolutePath))) {
		FAIL() << "The absolute path was too long.";
	}
	
	EXPECT_STREQ(absolutePath, foundPath) <<
		"The found file did not match the actual path.";
	
	removeFile(relativePath);
	removeDir(tempPath1);
}

/**
 * Check that a missing file is reported correctly with the file not found
 * status.
 */
TEST_F(File, GetPath_NoFile) {
	char relativePath[FIFTYONE_DEGREES_FILE_MAX_PATH];
	createDir(tempPath1);
	Snprintf(relativePath, FIFTYONE_DEGREES_FILE_MAX_PATH, "%s/%s", tempPath1, fileName);

	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_FILE_NOT_FOUND,
		fiftyoneDegreesFileGetPath(tempPath1, fileName, NULL, 0)) <<
		"File not found was not reported.";

	removeDir(tempPath1);
}

/**
 * Check that a missing directory is reported correctly with the file not found
 * status.
 */
TEST_F(File, GetPath_NoDirectory) {
	char relativePath[FIFTYONE_DEGREES_FILE_MAX_PATH];
	Snprintf(relativePath, FIFTYONE_DEGREES_FILE_MAX_PATH, "%s/%s", tempPath1, fileName);

	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_FILE_NOT_FOUND,
		fiftyoneDegreesFileGetPath(tempPath1, fileName, NULL, 0)) <<
		"File not found was not reported.";
}

/**
 * Check that an insufficient memory status is returned when the memory to
 * write the found path to is not enough to store the string.
 */
TEST_F(File, GetPath_InsufficientMemory) {
	char relativePath[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char foundPath[1];
	Snprintf(relativePath, FIFTYONE_DEGREES_FILE_MAX_PATH, "%s/%s", tempPath1, fileName);
	createDir(tempPath1);
	createFile(relativePath);

	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
		fiftyoneDegreesFileGetPath(
			tempPath1,
			fileName,
			foundPath,
			sizeof(foundPath))) <<
		"Insufficient memory to write the path was not reported.";

	removeFile(relativePath);
	removeDir(tempPath1);
}

/**
 * Check that an exception is not thrown when a data directory parameter is
 * null.
 */
TEST_F(File, GetPath_NullPath) {
	char foundPath[FIFTYONE_DEGREES_FILE_MAX_PATH];

	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_FILE_NOT_FOUND,
		fiftyoneDegreesFileGetPath(
			NULL,
			fileName,
			foundPath,
			sizeof(foundPath))) <<
		"A file should not have been found for a null path.";
}

/**
 * Check that an exception is not thrown when the file name parameter is null.
 */
TEST_F(File, GetPath_NullFile) {
	char foundPath[FIFTYONE_DEGREES_FILE_MAX_PATH];

	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_FILE_NOT_FOUND,
		fiftyoneDegreesFileGetPath(
			tempPath1,
			NULL,
			foundPath,
			sizeof(foundPath))) <<
		"A file should not have been found for a null file name.";
}

/**
 * Check that an insufficient memory status is reported if the parameters
 * passed result in a full path which cannot be stored in the method's array.
 */
TEST_F(File, GetPath_PathTooLong) {
	size_t i;
	char longName[FIFTYONE_DEGREES_FILE_MAX_PATH + 1];
	char foundPath[FIFTYONE_DEGREES_FILE_MAX_PATH];
	for (i = 0; i < sizeof(longName) / sizeof(char); i++) {
		longName[i] = 'A';
	}
	longName[sizeof(longName) / sizeof(char) - 1] = '\0';
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
		fiftyoneDegreesFileGetPath(
			tempPath1,
			longName,
			foundPath,
			sizeof(foundPath))) <<
		"Insufficient memory to store the path was not reported.";
}

/**
 * Check the base name is what follows the last separator of either kind,
 * including in a network share path, and that there is no base name without a
 * separator or after a trailing one.
 */
TEST_F(File, GetBaseName) {
	const char *withName[] = {
		"dir/name.dat",
		"dir\\name.dat",
		"a/b\\name.dat",
		"a\\b/name.dat",
		"//server/share/name.dat",
		"\\\\server\\share\\name.dat",
		"/name.dat",
		"\\name.dat"
	};
	for (const char *path : withName) {
		EXPECT_STREQ("name.dat", fiftyoneDegreesFileGetBaseName(path)) << path;
	}
	const char *withoutName[] = {
		"", "name.dat", "dir/", "dir\\", "//", "\\\\"
	};
	for (const char *path : withoutName) {
		EXPECT_EQ(nullptr, fiftyoneDegreesFileGetBaseName(path)) << path;
	}
}

/**
 * Check that the file name is all that follows the last separator, and the
 * whole path where there is none.
 */
TEST_F(File, GetFileName) {
	struct { const char *path; const char *name; } testData[] = {
		{ "dir/name.dat", "name.dat" },
		{ "a/b\\name.dat", "name.dat" },
		{ "/name.dat", "name.dat" },
		{ "name.dat", "name.dat" },
		{ "n", "n" },
		{ "dir/", "" },
		{ "", "" }
	};
	for (const auto &data : testData) {
		const std::string path = data.path;
		EXPECT_STREQ(
			data.name,
			fiftyoneDegreesFileGetFileName(path.c_str())) << path;
	}
	const char *empty = "";
	EXPECT_EQ(empty, fiftyoneDegreesFileGetFileName(empty));
}

/** Bytes a block starts after the memory it was allocated from. */
static const size_t blockOffset = 64;

static void* FIFTYONE_DEGREES_CALL_CONV offsetMalloc(size_t size) {
	char *memory = (char*)malloc(blockOffset + size);
	return memory == NULL ? NULL : memory + blockOffset;
}

static void FIFTYONE_DEGREES_CALL_CONV offsetFree(void *block) {
	free((char*)block - blockOffset);
}

/**
 * Check that a file with nothing to read gives its memory back to the
 * allocator the library was given.
 */
TEST_F(File, ReadToByteArray_EmptyFileUsesTheAllocator) {
	const std::string empty = testProcessName("empty");
	std::ofstream(empty).close();
	fiftyoneDegreesMemoryReader reader;
	{
		Allocator allocator(offsetMalloc, offsetFree);
		EXPECT_EQ(
			FIFTYONE_DEGREES_STATUS_FILE_FAILURE,
			fiftyoneDegreesFileReadToByteArray(empty.c_str(), &reader));
	}
	EXPECT_EQ(nullptr, reader.startByte);
	EXPECT_EQ(0, reader.length);
	removeFile(empty.c_str());
}

/**
 * Checks a file opens through the path, both directly and through a file pool
 * as an engine opens a data file it reads from.
 */
static void expectOpens(const char *path) {
	FILE *file = NULL;
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileOpen(path, &file)) << path;
	if (file != NULL) {
		fclose(file);
	}
	FIFTYONE_DEGREES_EXCEPTION_CREATE
	fiftyoneDegreesFilePool filePool;
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFilePoolInit(&filePool, path, 2, exception)) << path;
	EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY) << path;
	fiftyoneDegreesFilePoolRelease(&filePool);
}

/**
 * Check a file opens through a path written with each separator the system
 * has. A backslash is an ordinary character in a file name outside Windows.
 */
TEST_F(File, OpenWithEachSeparator) {
	char path[FIFTYONE_DEGREES_FILE_MAX_PATH];
	Snprintf(path, sizeof(path), "%s/%s", tempPath1, fileName);
	createDir(tempPath1);
	createFile(path);
	expectOpens(path);
#ifdef _WIN32
	std::replace(path, path + strlen(path), '/', '\\');
	expectOpens(path);
#endif
	removeFile(path);
	removeDir(tempPath1);
}

#ifdef FIFTYONE_DEGREES_LARGE_DATA_FILE_SUPPORT
/**
 * Check a seek to 3 GiB, which a 32 bit offset cannot hold, lands where it
 * was asked to. Seeking past the end of a file does not grow it.
 */
TEST_F(File, SeekPastTwoGiB) {
	const fiftyoneDegreesFileOffset offset =
		(fiftyoneDegreesFileOffset)3 << 30;
	FILE *file = NULL;
	ASSERT_EQ(
		FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileOpen(fileName, &file));
	EXPECT_EQ(0, fiftyoneDegreesFileSeek(file, offset, SEEK_SET));
	EXPECT_EQ(offset, fiftyoneDegreesFileTell(file));
	fclose(file);
}
#endif

#ifdef _WIN32
/**
 * Check a file opens through a network path written with each separator. The
 * path goes through this computer's administrative share for the drive, so
 * there is nothing to check where that share is not available.
 */
TEST_F(File, OpenNetworkPathWithEachSeparator) {
	char current[FIFTYONE_DEGREES_FILE_MAX_PATH];
	ASSERT_NE((char*)NULL, GET_CURRENT_DIR(current, sizeof(current)));
	const std::string back = std::string("\\\\localhost\\") + current[0] +
		"$" + (current + 2) + "\\" + fileName;
	std::string forward = back;
	std::replace(forward.begin(), forward.end(), '\\', '/');
	FILE *file = NULL;
	if (current[1] != ':' ||
		fiftyoneDegreesFileOpen(forward.c_str(), &file) !=
		FIFTYONE_DEGREES_STATUS_SUCCESS) {
		std::cout << "The administrative share is not available." << std::endl;
		return;
	}
	fclose(file);
	expectOpens(forward.c_str());
	expectOpens(back.c_str());
}
#endif

/**
 * A copy of a read-only file can be changed, and a second copy replaces the
 * first even where that has been made read-only.
 */
TEST(CopyDataFile, ReadOnlyFile) {
	const std::string from = testProcessName("copy-data-file-from");
	const std::string to = testProcessName("copy-data-file-to");
	const auto write = std::filesystem::perms::owner_write |
		std::filesystem::perms::group_write |
		std::filesystem::perms::others_write;
	std::ofstream(from) << "data";
	ASSERT_TRUE(std::filesystem::exists(from)) << from;
	std::filesystem::permissions(
		from, write, std::filesystem::perm_options::remove);
	for (int i = 0; i < 2; i++) {
		ASSERT_NO_THROW(copyDataFile(from, to)) << "Copy " << i;
		EXPECT_EQ(4u, std::filesystem::file_size(to)) << "Copy " << i;
		EXPECT_NO_THROW(std::filesystem::resize_file(to, 1)) << "Copy " << i;
		std::filesystem::permissions(
			to, write, std::filesystem::perm_options::remove);
	}
	for (const std::string &path : { from, to }) {
		std::filesystem::permissions(
			path, write, std::filesystem::perm_options::add);
		EXPECT_TRUE(std::filesystem::remove(path)) << path;
	}
}
