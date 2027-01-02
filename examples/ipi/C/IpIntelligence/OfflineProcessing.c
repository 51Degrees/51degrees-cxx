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

/**
@example IpIntelligence/OfflineProcessing.c
Offline processing example of using 51Degrees IP intelligence.

This example demonstrates one possible use of the 51Degrees on-premise IP intelligence
API and data for offline data processing. It also demonstrates that you can reuse the
retrieved results for multiple uses and only then release it.

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/ipi/C/IpIntelligence/OfflineProcessing.c).

@include{doc} example-require-datafile-ipi.txt

@include{doc} example-how-to-run-ipi.txt

In detail, the example shows how to:

1. Specify the name of the data file and properties the data set should be
initialised with.
```
const char* fileName = argv[1];
fiftyoneDegreesPropertiesRequired properties =
	fiftyoneDegreesPropertiesDefault;
properties.string = "IpRangeStart,IpRangeEnd,"
		"RegisteredCountry,AccuracyRadiusMin";
```

2. Instantiate the 51Degrees data set within a resource manager from the
specified data file with the required properties and the specified
configuration.
```
fiftyoneDegreesStatusCode status =
	fiftyoneDegreesIpiInitManagerFromFile(
		&manager,
		&config,
		&properties,
		dataFilePath,
		exception);
```

3. Create a results instance ready to be populated by the data set.
```
fiftyoneDegreesResultsIpi* results =
	fiftyoneDegreesResultsIpiCreate(
		&manager);
```

4. Open an output file to write the results to.
```
	FILE* fout = fiftyoneDegreesExampleFileOpenWrite(outputFile);
```

5. Write a header to the output file with the property names in CSV format. The
columns are separated by commas. The values of a property that has more than
one are separated by '|', because the columns, and some values, use commas.
```
fprintf(fout, "\"IP Address\"");
for (i = 0; i < PropertiesGetRequiredPropertyCount(dataSet->b.b.available); i++) {
	fprintf(fout, ",\"%s\"",
		&PropertiesGetNameFromRequiredIndex(
			dataSet->b.b.available,
			(int)i)->value);
}
fprintf(fout, "\n");
```

6. Iterate over the IP Addresses in an input file writing the processing results
to the output file.
```
fiftyoneDegreesTextFileIterate(
	ipAddressFilePath,
	ipAddress,
	sizeof(ipAddress),
	&state,
	executeTest);
```

7. Finally release the memory used by the data set resource.
```
fiftyoneDegreesResourceManagerFree(&manager);
```

Expected output:
```
Output Written to [Full Path]/data/ip-intelligence/evidence.processed.csv

```
Expected content of output file:
```
"IP Address","RegisteredName","RegisteredCountry","IpRangeStart",...
"172.37.8.109","""TMO9"":1","""US"":1","",...
...
```
Each row has one column for each name in the header. A value is written as the
value in quotes, a colon, and its weight, and a quote inside a column is written
twice, as CSV needs. A CSV reader gives `"US":1` for the country above, and
`"US":0.75|"CA":0.25` for a property with two values.

*/

#ifdef _DEBUG
#ifdef _MSC_VER
#define _CRTDBG_MAP_ALLOC
#include <crtdbg.h>
#endif
#endif

#include <stdlib.h>

#include "../../Base/ExampleBase.h"
#include "../../../../src/ipi/ipi.h"
#include "../../../../src/common/textfile.h"
#include "../../../../src/ipi/fiftyone.h"

/**
 * This example's source file, which every link it prints names as its
 * utm_content.
 */
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-c-ipintelligence-offlineprocessing.c"

#ifndef TEST // Only main uses these, and the tests leave it out.
static const char* dataDir = "data/ip-intelligence";

static const char* dataFileName = "51Degrees-LiteV41.ipi";

static const char* ipAddressFileName = "evidence.yml";
#endif

// Returned by main. Set to 1 when the data file cannot be used or the output
// file cannot be written.
static int exitCode = 0;

// Where to ask for a copy of the Enterprise data file, tagged with this
// example.
#define CONTACT_US "https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-c-ipintelligence-offlineprocessing.c&utm_term=enterprise-data-file"

// The properties written for each IP address. On a free data file the ones
// only the Enterprise data file has are left out of the output, and the
// example says which.
#define OFFLINE_PROPERTIES "RegisteredName,RegisteredCountry," \
	"IpRangeStart,IpRangeEnd,Country,AccuracyRadiusMin"

// Written between the values of a property that has more than one. Not a comma,
// as that separates the columns.
#define VALUE_SEPARATOR "|"

static char valueBuffer[1024] = "";

static char* getPropertyValueAsString(
	ResultsIpi* results,
	uint32_t requiredPropertyIndex) {
	EXCEPTION_CREATE;
	ResultsIpiGetValuesStringByRequiredPropertyIndex(
		results,
		requiredPropertyIndex,
		valueBuffer,
		sizeof(valueBuffer),
		VALUE_SEPARATOR,
		exception);
	EXCEPTION_THROW;
	return valueBuffer;
}

/**
 * CHOOSE THE DEFAULT MEMORY CONFIGURATION BY UNCOMMENTING ONE OF THE FOLLOWING
 * MACROS.
 */

#define CONFIG fiftyoneDegreesIpiInMemoryConfig
// #define CONFIG fiftyoneDegreesIpiHighPerformanceConfig
// #define CONFIG fiftyoneDegreesIpiLowMemoryConfig
// #define CONFIG fiftyoneDegreesIpiBalancedConfig
// #define CONFIG fiftyoneDegreesIpiBalancedTempConfig

 /**
  * State used for the offline processing operation.
  */
typedef struct t_offline_processing_state {
	FILE* output; /**< Output stream for the results */
	ResultsIpi* results; /**< The results used by the thread */
} offlineProcessState;

/**
 * Writes text as one column of a CSV file. The text is put in quotes and each
 * quote in it is written twice, so that a CSV reader gives the text back
 * whatever commas and quotes it holds.
 * @param output stream to write to
 * @param text to write
 */
static void writeColumn(FILE* output, const char* text) {
	fputc('"', output);
	for (; *text != '\0'; text++) {
		if (*text == '"') {
			fputc('"', output);
		}
		fputc(*text, output);
	}
	fputc('"', output);
}

/**
 * Gets the path the output is written to when none is given, which is the
 * evidence file's path with its extension replaced by ".processed.csv". Only
 * a dot in the file's own name starts an extension, as the folders it is in
 * can have dots in their names.
 * @param evidenceFilePath path of the evidence file
 * @param destination memory to write the path to
 * @param size of the destination in bytes
 * @return the status of the copy
 */
static StatusCode getDefaultOutputPath(
	const char* evidenceFilePath,
	char* destination,
	size_t size) {
	static const char ending[] = ".processed.csv";
	size_t i, length = strlen(evidenceFilePath);
	for (i = length; i > 0; i--) {
		const char current = evidenceFilePath[i - 1];
		if (current == '/' || current == '\\') {
			break;
		}
		if (current == '.') {
			length = i - 1;
			break;
		}
	}
	// The size of the ending includes its terminator.
	if (length + sizeof(ending) > size) {
		return FILE_PATH_TOO_LONG;
	}
	memcpy(destination, evidenceFilePath, length);
	memcpy(destination + length, ending, sizeof(ending));
	return SUCCESS;
}

/**
 * Processes the IP Addresses provided, writing the results to the output file.
 * Called from the text file iterator.
 * @param ipAddress to be used for the test
 * @param state instance of offlineProcessState
 */
static void process(const char* ipAddress, void* state) {
	EXCEPTION_CREATE;
	uint32_t i;
	offlineProcessState* offline = (offlineProcessState*)state;
	DataSetIpi* dataSet = (DataSetIpi*)offline->results->b.dataSet;
	ResultsIpiFromIpAddressString(
		offline->results,
		ipAddress,
		strlen(ipAddress),
		exception);

	// Write the IP Address.
	fprintf(offline->output, "\"%s\"", ipAddress);

	// Write all the available properties.
	for (i = 0;
		i < PropertiesGetRequiredPropertyCount(dataSet->b.b.available);
		i++) {
		if (ResultsIpiGetValues(
			offline->results,
			i,
			exception) == NULL ||
			EXCEPTION_FAILED ||
			offline->results->values.count == 0) {

			// Write an empty value if one isn't available.
			fprintf(offline->output, ",\"\"");
		}
		else {
			// Write the value(s) after a comma, as the headers are. Each
			// value is followed by a colon and its weight, and all the
			// values of the property go in its one column.
			fprintf(offline->output, ",");
			writeColumn(offline->output, getPropertyValueAsString(
				offline->results,
				i));
		}
	}
	fprintf(offline->output, "\n");
}

void run(
	ResourceManager* manager,
	const char* ipAddressFilePath,
	const char* outputFilePath) {
	uint32_t i;
	char ipAddress[50];
	offlineProcessState state;
	DataSetIpi* dataSet;

	// Open a fresh data file for writing the output to.
	FileDelete(outputFilePath);
	state.output = fiftyoneDegreesExampleFileOpenWrite(outputFilePath);
	if (state.output == NULL) {
		printf("Could not open file %s for write\n", outputFilePath);
		exitCode = 1;
		return;
	}

	// Get the results and data set from the manager.
	state.results = ResultsIpiCreate(manager);
	dataSet = (DataSetIpi*)state.results->b.dataSet;

	printf("Starting Offline Processing Example.\n");

	// Print CSV headers to output file.
	fprintf(state.output, "\"IP Address\"");
	for (i = 0;
		i < PropertiesGetRequiredPropertyCount(dataSet->b.b.available);
		i++) {
		fprintf(state.output, ",\"%s\"",
			&PropertiesGetNameFromRequiredIndex(
				dataSet->b.b.available,
				(int)i)->value);
	}
	fprintf(state.output, "\n");

	// Perform offline processing.
	fiftyoneDegreesEvidenceFileIterate(
		ipAddressFilePath,
		ipAddress,
		sizeof(ipAddress),
		&state,
		process);

	fclose(state.output);
	printf("Output Written to %s\n", outputFilePath);

	// Free the memory used by the results instance.
	ResultsIpiFree(state.results);
}

/**
 * Writes which of the required properties the data file does not have, as
 * needing the Enterprise data file, and where to ask for a copy. Writes
 * nothing when the data file has them all.
 * @param dataSet the data set in use
 * @param requiredProperties the property names, separated by commas
 */
static void reportEnterpriseProperties(
	DataSetIpi* dataSet,
	const char* requiredProperties) {
	char names[1024];
	char missing[1024] = "";
	char *name, *next;
	snprintf(names, sizeof(names), "%s", requiredProperties);
	for (name = names; name != NULL && *name != '\0'; name = next) {
		next = strchr(name, ',');
		if (next != NULL) {
			*next++ = '\0';
		}
		if (!fiftyoneDegreesExampleHasProperty(dataSet, name)) {
			size_t used = strlen(missing);
			int written = snprintf(missing + used, sizeof(missing) - used,
				"%s%s", used > 0 ? ", " : "", name);
			// Stop when the list is full.
			if (written < 0 || (size_t)written >= sizeof(missing) - used) {
				break;
			}
		}
	}
	if (missing[0] != '\0') {
		printf("The output leaves out %s, which need the Enterprise data "
			"file. Contact us for a copy at %s\n", missing, CONTACT_US);
	}
}

/**
 * Reports the status of the data file initialization.
 * @param status code to be displayed
 * @param fileName to be used in any messages
 */
static void reportStatus(
	StatusCode status,
	const char* fileName) {
	const char* message = StatusGetMessage(status, fileName);
	printf("%s\n", message);
	Free((void*)message);
}

/**
 * Start the offline processing with the files and configuration provided.
 * @param dataFilePath full file path to the ip intelligence data file
 * @param ipAddressFilePath full file path to the IP Address test data
 * @param config configuration to use for the memory test
 */
void fiftyoneDegreesOfflineProcessingRun(
	const char* dataFilePath,
	const char* ipAddressFilePath,
	const char* outputFilePath,
	const char* requiredProperties,
	ConfigIpi config) {
	EXCEPTION_CREATE;

	// Set concurrency to ensure sufficient shared resources available.
	config.graph.concurrency =
		config.graphs.concurrency =
		config.profiles.concurrency =
		config.profileOffsets.concurrency =
		config.values.concurrency =
		config.strings.concurrency = 1;

	// Set the required properties for the output file.
	PropertiesRequired properties = PropertiesDefault;
	properties.string = requiredProperties;

	ResourceManager manager;
	StatusCode status = IpiInitManagerFromFile(
		&manager,
		&config,
		&properties,
		dataFilePath,
		exception);

	if (status != SUCCESS) {
		reportStatus(status, dataFilePath);
		exitCode = 1;
	}
	else {

		// Process the IP Addresses writing the results to the output path.
		run(&manager, ipAddressFilePath, outputFilePath);

		// Say which properties need the Enterprise data file.
		DataSetIpi* dataSet = DataSetIpiGet(&manager);
		reportEnterpriseProperties(dataSet, requiredProperties);
		DataSetIpiRelease(dataSet);

		// Free the memory used by the data set.
		ResourceManagerFree(&manager);
	}
}

#ifndef TEST

/**
 * Only included if the example us being used from the console. Not included
 * when part of a test framework where the main method is not required.
 * @arg1 data file path
 * @arg2 IP Addresses file path
 */
int main(int argc, char* argv[]) {
	StatusCode status = SUCCESS;
	char dataFilePath[FILE_MAX_PATH];
	char ipAddressFilePath[FILE_MAX_PATH] = "";
	char outputFilePath[FILE_MAX_PATH];
	// An explicit data file path can be supplied in the _51DEGREES_IPI_PATH
	// environment variable, otherwise the parent folder structure is searched.
	const char* envDataFilePath =
		fiftyoneDegreesExampleGetDataFilePathFromEnvironment();
	if (argc > 1) {
		status = fiftyoneDegreesExampleCopyPath(
			argv[1],
			dataFilePath,
			sizeof(dataFilePath));
	}
	else if (envDataFilePath != NULL && envDataFilePath[0] != '\0') {
		status = fiftyoneDegreesExampleCopyPath(
			envDataFilePath,
			dataFilePath,
			sizeof(dataFilePath));
	}
	else {
		status = fiftyoneDegreesExampleGetFilePath(
			dataDir,
			dataFileName,
			dataFilePath,
			sizeof(dataFilePath));
	}
	if (status != SUCCESS) {
		reportStatus(status, dataFileName);
		fgetc(stdin);
		return 1;
	}
	if (argc > 2) {
		status = fiftyoneDegreesExampleCopyPath(
			argv[2],
			ipAddressFilePath,
			sizeof(ipAddressFilePath));
	}
	else {
		status = fiftyoneDegreesExampleGetFilePath(
			dataDir,
			ipAddressFileName,
			ipAddressFilePath,
			sizeof(ipAddressFilePath));
	}
	if (status != SUCCESS) {
		reportStatus(status, ipAddressFilePath);
		fgetc(stdin);
		return 1;
	}
	if (argc > 3) {
		status = fiftyoneDegreesExampleCopyPath(
			argv[3],
			outputFilePath,
			sizeof(outputFilePath));
	}
	else {
		status = getDefaultOutputPath(
			ipAddressFilePath,
			outputFilePath,
			sizeof(outputFilePath));
	}
	if (status != SUCCESS) {
		reportStatus(status, ipAddressFilePath);
		fgetc(stdin);
		return 1;
	}

#ifdef _DEBUG
#ifndef _MSC_VER
#else
	_CrtSetReportMode(_CRT_WARN, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_WARN, _CRTDBG_FILE_STDERR);
#endif
#endif

	// Start the offline processing.
	fiftyoneDegreesOfflineProcessingRun(
		dataFilePath,
		ipAddressFilePath,
		outputFilePath,
		argc > 4 ? argv[4] : OFFLINE_PROPERTIES,
		CONFIG);

#ifdef _DEBUG
#ifdef _MSC_VER
	_CrtDumpMemoryLeaks();
#else
#endif
#endif

	// End with where to find out more.
	fiftyoneDegreesExampleFindOutMore(stdout, FIFTYONE_DEGREES_EXAMPLE_FILE);

	// Wait for a character to be pressed.
	fgetc(stdin);

	return exitCode;
}

#endif
