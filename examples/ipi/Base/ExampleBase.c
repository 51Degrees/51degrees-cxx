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

#include "ExampleBase.h"
#include "../../../src/ipi/fiftyone.h"
#include <stdlib.h>
#include <string.h>

#define CONFIG_EQUALS(h) memcmp(&config, &h, sizeof(ConfigIpi)) == 0

// Sent with each download so that the downloads these examples make can be
// counted. It is left out inside GitHub Actions.
#define EXAMPLE_DOWNLOAD_SOURCE "examples-51degrees-cxx"

const char* fiftyoneDegreesExampleGetConfigName(ConfigIpi config) {
	if (CONFIG_EQUALS(IpiInMemoryConfig)) {
		return "InMemory";
	}
	if (CONFIG_EQUALS(IpiHighPerformanceConfig)) {
		return "HighPerformance";
	}
	if (CONFIG_EQUALS(IpiLowMemoryConfig)) {
		return "LowMemory";
	}
	if (CONFIG_EQUALS(IpiBalancedConfig)) {
		return "Balanced";
	}
	if (CONFIG_EQUALS(IpiBalancedTempConfig)) {
		return "BalancedTemp";
	}
	return "Unknown";
}

void fiftyoneDegreesExampleMemCheck(
    fiftyoneDegreesExampleParameters *parameters,
    fiftyoneDegreesExampleRunPtr run) {
// Windows specific memory checking
#if defined(_DEBUG) && defined(_MSC_VER)
	_CrtSetReportMode(_CRT_WARN, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_WARN, _CRTDBG_FILE_STDERR);
#endif
	
// Use memory tracking for non Windows platforms. can be enabled on Windows
// platform via FORCE_MEMORY_TRACKING
#if (defined(_DEBUG) && !defined(_MSC_VER)) || defined(FORCE_MEMORY_TRACKING)
	fiftyoneDegreesSetUpMemoryTracking();
#endif

	// Call the actual function.
	run(parameters);

// Use memory tracking for non Windows platforms. can be enabled on Windows
// platform via FORCE_MEMORY_TRACKING
#if (defined(_DEBUG) && !defined(_MSC_VER)) || defined(FORCE_MEMORY_TRACKING)
	if (fiftyoneDegreesUnsetMemoryTracking() != 0) {
		printf("ERROR: There is memory leak. All allocated memory should "
			"be freed at the end of this test.\n");
		exit(1);
	}
#endif

// Windows specific memory checking
#if defined(_DEBUG) && defined(_MSC_VER)
	_CrtDumpMemoryLeaks();
#endif
}

fiftyoneDegreesStatusCode fiftyoneDegreesExampleCopyPath(
	const char *source,
	char *destination,
	size_t size) {
	size_t length = strlen(source);
	if (length >= size) {
		fprintf(stderr, "The path '%s' is longer than the %d characters "
			"allowed.\n", source, (int)size - 1);
		return FILE_PATH_TOO_LONG;
	}
	memcpy(destination, source, length + 1);
	return SUCCESS;
}

FILE* fiftyoneDegreesExampleFileOpenWrite(const char *fileName) {
#ifdef _MSC_VER
	FILE *file = NULL;
	if (fopen_s(&file, fileName, "w") != 0) {
		return NULL;
	}
	return file;
#else
	return fopen(fileName, "w");
#endif
}

/**
 * Copies the value of an environment variable to the destination, cut to fit
 * when it is longer.
 * @param name of the environment variable
 * @param destination memory to copy the value to
 * @param size of the destination in bytes
 * @return true when the variable is set
 */
static bool exampleGetEnvironmentVariable(
	const char *name,
	char *destination,
	size_t size) {
	bool found = false;
	size_t length;
#ifdef _MSC_VER
	char *value = NULL;
	size_t valueSize = 0;
	if (_dupenv_s(&value, &valueSize, name) != 0) {
		value = NULL;
	}
#else
	const char *value = getenv(name);
#endif
	if (value != NULL && size > 0) {
		length = strlen(value);
		if (length >= size) {
			length = size - 1;
		}
		memcpy(destination, value, length);
		destination[length] = '\0';
		found = true;
	}
#ifdef _MSC_VER
	free(value);
#endif
	return found;
}

// Returns the last path separator in the path, or NULL if there is none.
static char* exampleLastSeparator(char *path) {
	char *last = NULL;
	char *current;
	for (current = path; *current != '\0'; current++) {
		if (*current == '/' || *current == '\\') {
			last = current;
		}
	}
	return last;
}

fiftyoneDegreesStatusCode fiftyoneDegreesExampleGetFilePath(
	const char *dataFolderName,
	const char *fileName,
	char *destination,
	size_t size) {
	char linkName[FILE_MAX_PATH];
	char dataPath[FILE_MAX_PATH];
	char command[FILE_MAX_PATH * 2];
	char actions[16];
	char *separator;
	int i, written;
	bool inActions;
	StatusCode status = FileGetPath(
		dataFolderName,
		fileName,
		destination,
		size);
	if (status != FILE_NOT_FOUND) {
		return status;
	}

	// A file the data repository downloads has <file>.link where the file
	// goes, and the data repository is the folder above that one.
	written = Snprintf(linkName, sizeof(linkName), "%s.link", fileName);
	if (written < 0 || (size_t)written >= sizeof(linkName) ||
		FileGetPath(
			dataFolderName,
			linkName,
			dataPath,
			sizeof(dataPath)) != SUCCESS) {
		return status;
	}
	for (i = 0; i < 2; i++) {
		separator = exampleLastSeparator(dataPath);
		if (separator == NULL) {
			return status;
		}
		*separator = '\0';
	}

	// Inside GitHub Actions the data repository's script names the build,
	// so that test runs are not counted as people using the examples.
	inActions = exampleGetEnvironmentVariable(
		"GITHUB_ACTIONS",
		actions,
		sizeof(actions)) &&
		strcmp(actions, "true") == 0;
#ifdef _WIN32
	// PowerShell 7 when it is on the path, otherwise Windows PowerShell,
	// which, started from PowerShell 7, inherits its module path and then
	// cannot load its own commands.
	written = Snprintf(command, sizeof(command),
		"%s -NoProfile -ExecutionPolicy Bypass -File "
		"\"%s\\get-data-files.ps1\" \"%s\"%s%s",
		system("where pwsh >NUL 2>NUL") == 0 ?
			"pwsh" : "set \"PSModulePath=\" && powershell",
		dataPath, fileName,
		inActions ? "" : " -Source ",
		inActions ? "" : EXAMPLE_DOWNLOAD_SOURCE);
#else
	written = Snprintf(command, sizeof(command),
		"sh \"%s/get-data-files.sh\"%s%s \"%s\"",
		dataPath,
		inActions ? "" : " -s ",
		inActions ? "" : EXAMPLE_DOWNLOAD_SOURCE,
		fileName);
#endif
	if (written < 0 || (size_t)written >= sizeof(command)) {
		return status;
	}

	// Flushed first, as the script writes to the same output.
	printf("%s is missing, so it is being downloaded by running\n%s\n",
		fileName, command);
	fflush(stdout);
	if (system(command) == 0) {
		status = FileGetPath(dataFolderName, fileName, destination, size);
	}
	if (status != SUCCESS) {
		printf("%s could not be downloaded. Run this command to try "
			"again.\n%s\n", fileName, command);
	}
	return status;
}

// The name the data file path is read from.
#define EXAMPLE_IPI_PATH "_51DEGREES_IPI_PATH"

const char* fiftyoneDegreesExampleGetDataFilePathFromEnvironment(void) {
	// One character longer than any path the examples accept, so that a
	// longer value, which is cut to fit, is still refused as too long.
	static char path[FILE_MAX_PATH + 1];
	if (exampleGetEnvironmentVariable(
		EXAMPLE_IPI_PATH,
		path,
		sizeof(path)) &&
		path[0] != '\0') {
		return path;
	}
	return NULL;
}

bool fiftyoneDegreesExampleHasProperty(
	fiftyoneDegreesDataSetIpi *dataset,
	const char *propertyName) {
	Item item;
	DataReset(&item.data);
	EXCEPTION_CREATE
	const Property *property = PropertyGetByName(
		dataset->properties,
		dataset->strings,
		propertyName,
		&item,
		exception);
	if (property == NULL) {
		return false;
	}
	// A property that was returned holds its item, even when the lookup set
	// the exception, so the item is released before the result is given.
	COLLECTION_RELEASE(item.collection, &item);
	return !EXCEPTION_FAILED;
}

/**
 * Writes a link with the example's own file as its utm_content in place of
 * this file's, so that an enquiry can be traced to the example.
 */
static void writeLink(FILE *output, const char *link, const char *example) {
	static const char content[] = "utm_content=";
	const char *start = strstr(link, content);
	const char *rest = start == NULL ? NULL : strchr(start, '&');
	if (example == NULL || rest == NULL) {
		fputs(link, output);
		return;
	}
	start += sizeof(content) - 1;
	fprintf(output, "%.*s%s%s", (int)(start - link), link, example, rest);
}

void fiftyoneDegreesExampleOfferEnterprise(
	fiftyoneDegreesResourceManager *manager,
	const char *example) {
	DataSetIpi *dataset = DataSetIpiGet(manager);
	fiftyoneDegreesExampleCheckDataFile(dataset, example);
	DataSetIpiRelease(dataset);
}

/**
 * True when one of the free data files holds the property.
 */
static bool isFreeProperty(const char *name) {
	size_t length = strlen(name);
	const char *start = FIFTYONE_DEGREES_EXAMPLE_FREE_PROPERTIES;
	while (start != NULL) {
		const char *end = strchr(start, ',');
		size_t itemLength = end == NULL ? strlen(start) : (size_t)(end - start);
		if (itemLength == length &&
			fiftyoneDegreesStringCompareLength(start, name, length) == 0) {
			return true;
		}
		start = end == NULL ? NULL : end + 1;
	}
	return false;
}

void fiftyoneDegreesExampleReportEnterpriseProperties(
	FILE *output,
	fiftyoneDegreesDataSetIpi *dataset,
	const char *propertyNames) {
	char name[100];
	const char *start = propertyNames == NULL || *propertyNames == '\0' ?
		FIFTYONE_DEGREES_EXAMPLE_ENTERPRISE_PROPERTIES : propertyNames;
	while (start != NULL) {
		const char *end = strchr(start, ',');
		size_t length = end == NULL ? strlen(start) : (size_t)(end - start);
		while (length > 0 && *start == ' ') {
			start++;
			length--;
		}
		while (length > 0 && start[length - 1] == ' ') {
			length--;
		}
		if (length > 0 && length < sizeof(name)) {
			memcpy(name, start, length);
			name[length] = '\0';
			if (isFreeProperty(name) == false &&
				fiftyoneDegreesExampleHasProperty(dataset, name) == false) {
				fprintf(output, "%s %s.\n", name,
					FIFTYONE_DEGREES_EXAMPLE_NEEDS_ENTERPRISE);
			}
		}
		start = end == NULL ? NULL : end + 1;
	}
}

void fiftyoneDegreesExampleOfferEnterpriseProperties(
	fiftyoneDegreesResourceManager *manager,
	const char *propertyNames,
	const char *example) {
	DataSetIpi *dataset = DataSetIpiGet(manager);
	fiftyoneDegreesExampleReportEnterpriseProperties(
		stdout,
		dataset,
		propertyNames);
	fiftyoneDegreesExampleCheckDataFile(dataset, example);
	DataSetIpiRelease(dataset);
}

// The age in days above which a data file is reported as old.
#define DATA_FILE_AGE_WARNING 28

void fiftyoneDegreesExampleReportDataFile(
	FILE *output,
	const char *dataTier,
	fiftyoneDegreesDate date,
	const char *location,
	const char *example) {

	// The header holds whatever bytes the file was written with, so the date
	// is only turned into a time when it is a real calendar date.
	const bool hasDate = DateIsValid(&date);
	// A data set created from memory has no file to name.
	const bool hasLocation = location != NULL && location[0] != '\0';
	const char *from = hasLocation ? "location " : "memory";
	time_t published = 0;
	time_t now = time(NULL);
	char timeStr[500] = "";
	if (location == NULL) {
		location = "";
	}
	if (hasDate) {
		struct tm gt;
		gt.tm_year = (date.year >= 1900) ? date.year - 1900 : date.year;
		gt.tm_mday = date.day;
		gt.tm_mon = (int)date.month - 1;
		gt.tm_hour = 0;
		gt.tm_min = 0;
		gt.tm_sec = 0;
		gt.tm_isdst = 0;
		gt.tm_wday = 0;
		gt.tm_yday = 0;
		published = mktime(&gt);
#if defined( _MSC_VER) || defined(__MINGW32__) || defined(__MINGW64__)
		if (asctime_s(timeStr, 500, (const struct tm*)&gt) != 0) {
#else
		if (asctime_r((const struct tm*)&gt, timeStr) != timeStr) {
#endif
			fprintf(output, "\033[0;33m");
			fprintf(output, "Failed to obtain textual representation of the "
				"data file published date\n");
			fprintf(output, "\033[0m");
		}
		// The text ends with a new line, which would split the sentence.
		timeStr[strcspn(timeStr, "\r\n")] = '\0';
		fprintf(output, "Using a %s data file created %s from %s%s\n",
			dataTier, timeStr, from, location);
	}
	else {
		fprintf(output, "Using a %s data file with no valid published date "
			"from %s%s\n", dataTier, from, location);
	}

	if (hasDate &&
		(now - published) / (24 * 60 * 60) > DATA_FILE_AGE_WARNING) {
		fprintf(output, "\033[0;33m");
		fprintf(output, "This example is using a data file "
			"that is more than %d days old. "
			"A more recent data file may be needed to "
			"correctly detect the IP ranges. "
			"Get the latest lite data file by running "
			"data/get-data-files.sh -u 51Degrees-LiteV41.ipi, "
			"or data/get-data-files.ps1 51Degrees-LiteV41.ipi "
			"-Update on Windows.", DATA_FILE_AGE_WARNING);
		if (example != NULL) {
			fprintf(output, " Contact us about the Enterprise data file, "
				"which includes automatic daily updates, at ");
			writeLink(output, "https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-base-examplebase.c&utm_term=data-file-age-warning", example);
		}
		fprintf(output, "\n\033[0m");
	}
}

void fiftyoneDegreesExampleCheckDataFile(
	fiftyoneDegreesDataSetIpi *dataset,
	const char *example) {
	Item item;
	DataReset(&item.data);

	EXCEPTION_CREATE
	StoredBinaryValueGet(
		dataset->strings,
		dataset->header.nameOffset,
		FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING, // result is unused anyway
		&item,
		exception);
	EXCEPTION_THROW

	const char* dataTier = STRING(item.data.ptr); // product is string

	fiftyoneDegreesExampleReportDataFile(
		stdout,
		dataTier,
		dataset->header.published,
		dataset->b.b.fileName,
		example);

	// Only the Enterprise data file has the range properties, so a check
	// for IpRangeStart tells the free data files, Lite and ASN, apart from
	// it.
	if (!fiftyoneDegreesExampleHasProperty(dataset, "IpRangeStart")) {
		printf("This example is using a free data file. The Enterprise "
			"data file adds the location, range and connection "
			"properties. Contact us for a copy at ");
		writeLink(stdout, "https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-base-examplebase.c&utm_term=free-data-file", example);
		printf("\n");
	}
	if (!CollectionGetIsMemoryOnly()) {
		COLLECTION_RELEASE(dataset->strings, &item);
	}
}

void fiftyoneDegreesExampleFindOutMore(FILE *output, const char *example) {
	fprintf(output, "\nFind out more\n-------------\nIP Intelligence: ");
	writeLink(output, "https://51degrees.com/ip-intelligence?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-base-examplebase.c&utm_term=find-out-more", example);
	fprintf(output, "\nDocumentation: ");
	writeLink(output, "https://51degrees.com/documentation/_ip_intelligence__quickstart.html?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-base-examplebase.c&utm_term=find-out-more", example);
	fprintf(output, "\nContact us: ");
	writeLink(output, "https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-base-examplebase.c&utm_term=find-out-more", example);
	fprintf(output, "\nSource code: https://github.com/51Degrees/51degrees-cxx\n");
}

uint32_t fiftyoneDegreesIterateFakeIPv4s(
	uint32_t const rangeStart,
	uint32_t const rangeEnd,
	uint32_t const increment,
	fiftyoneDegreesIpAddressHandlerPtr const ipAddressHandler,
	void * const state) {

	char buffer[16];
	uint32_t count = 0;
	for (uint64_t i = rangeStart; i <= rangeEnd; i += increment, ++count) {
		{
			StringBuilder builder = { buffer, sizeof(buffer), NULL, 0, 0, false };
			StringBuilderInit(&builder);
			StringBuilderAddInteger(&builder, (uint8_t)((i >> 24) & 0xFF));
			StringBuilderAddChar(&builder, '.');
			StringBuilderAddInteger(&builder, (uint8_t)((i >> 16) & 0xFF));
			StringBuilderAddChar(&builder, '.');
			StringBuilderAddInteger(&builder, (uint8_t)((i >> 8) & 0xFF));
			StringBuilderAddChar(&builder, '.');
			StringBuilderAddInteger(&builder, (uint8_t)(i & 0xFF));
			StringBuilderComplete(&builder);
		}
		ipAddressHandler(buffer, state);
	}
	return count;
}

// Parameters used for allocating memory when reading evidence.
#define SIZE_OF_KEY 500
#define SIZE_OF_VALUE 1000
#define MAX_EVIDENCE 20

/**
 * Data for TextFileIterate-to-YamlFileIterate callback adapter.
 */
typedef struct {
	char * const ipAddressBuffer;
	const int bufferLength;
	void * const state;
	void(* const callback)(const char*, void *);
} YamlCallbackState;

/**
 * Adapter of TextFileIterate-compatible callback
 * to YamlFileIterate-compatible one.
 *
 * @param pairs Pairs of YAML document
 * @param size Number of pairs in the YAML document
 * @param callbackState Wrapped callback and parameters
 */
static void yamlCallback(
	fiftyoneDegreesKeyValuePair * const pairs,
	const uint16_t size,
	void * const callbackState) {

	const YamlCallbackState * const state =
		(const YamlCallbackState *)callbackState;
	for (uint16_t i = 0; i < size; i++) {
		const size_t writeableBufferLength = (state->bufferLength > 0
			? (size_t)(state->bufferLength - 1) : 0);
		size_t const length = (writeableBufferLength < pairs[i].valueLength
			? writeableBufferLength : pairs[i].valueLength);
		memcpy(state->ipAddressBuffer, pairs[i].value, length);
		state->ipAddressBuffer[length] = '\0';
		state->callback(state->ipAddressBuffer, state->state);
	}
}

void fiftyoneDegreesEvidenceFileIterate(
	const char * const fileName,
	char * const buffer,
	const int length,
	void * const state,
	void(* const callback)(const char*, void *)) {

	// Allocate working memory for iterating over the YAML evidence source.
	char evidenceBuffer[MAX_EVIDENCE * (SIZE_OF_KEY + SIZE_OF_VALUE)];
	KeyValuePair pair[MAX_EVIDENCE];
	char key[MAX_EVIDENCE][SIZE_OF_KEY];
	char value[MAX_EVIDENCE][SIZE_OF_VALUE];
	for (int i = 0; i < MAX_EVIDENCE; i++) {
		pair[i].key = key[i];
		pair[i].keyLength = SIZE_OF_KEY;
		pair[i].value = value[i];
		pair[i].valueLength = SIZE_OF_VALUE;
	}

	YamlCallbackState callbackState = {
		buffer,
		length,
		state,
		callback,
	};

	YamlFileIterate(
		fileName,
		evidenceBuffer,
		sizeof(evidenceBuffer),
		pair,
		MAX_EVIDENCE,
		&callbackState,
		yamlCallback);
}

void fiftyoneDegreesEvidenceFileIterateWithLimit(
	const char * const fileName,
	char * const buffer,
	const int length,
	int limit,
	void * const state,
	void(* const callback)(const char*, void *)) {

	// Allocate working memory for iterating over the YAML evidence source.
	char evidenceBuffer[MAX_EVIDENCE * (SIZE_OF_KEY + SIZE_OF_VALUE)];
	KeyValuePair pair[MAX_EVIDENCE];
	char key[MAX_EVIDENCE][SIZE_OF_KEY];
	char value[MAX_EVIDENCE][SIZE_OF_VALUE];
	for (int i = 0; i < MAX_EVIDENCE; i++) {
		pair[i].key = key[i];
		pair[i].keyLength = SIZE_OF_KEY;
		pair[i].value = value[i];
		pair[i].valueLength = SIZE_OF_VALUE;
	}

	YamlCallbackState callbackState = {
		buffer,
		length,
		state,
		callback,
	};

	YamlFileIterateWithLimit(
		fileName,
		evidenceBuffer,
		sizeof(evidenceBuffer),
		pair,
		MAX_EVIDENCE,
		limit,
		&callbackState,
		yamlCallback);
}
