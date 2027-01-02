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
@example IpIntelligence/ReloadFromMemory.c
Reload from file example of using 51Degrees IP intelligence.

This example illustrates how to use a single reference to the resource manager
to use 51Degrees on-premise IP intelligence and invoke the reload functionality
instead of maintaining a reference to the dataset directly.

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/ipi/C/IpIntelligence/ReloadFromMemory.c).

@include{doc} example-require-datafile-ipi.txt

@include{doc} example-how-to-run-ipi.txt

In detail, this example shows how to:

1. Only maintain a reference to the fiftyoneDegreesResourceManager and use the
reference to access dataset.

2. Use the #fiftyoneDegreesIpiReloadManagerFromMemory function to reload the
dataset from the data file that has been read into a continuous memory space.

3. Retrieve a results instance from the data set and release it when done with
looking up the current IP address.

4. Use the reload functionality in a single threaded environment.

5. Use the reload functionality in a multi threaded environment.

This example illustrates how to use a single reference to the resource manager
to use IP intelligence and invoke the reload functionality instead of
maintaining a reference to the dataset directly.

The #fiftyoneDegreesIpiReloadManagerFromMemory function requires an
existing resource with initialized dataset. Function reloads the dataset from
the provided pointer to the continuous memory space containing the data file.
New dataset is created with the same parameters as the original dataset.
	
**Important** : unlike the reload from file example you need to decide if the
51Degrees API should dispose of the allocated memory when the resources	are
deallocated or if you wish to retain the allocated memory for later	use. To
instruct the API to free the continuous memory space set the
fiftyoneDegreesConfigBase.freeMemory option to true.
```
config.b.b.freeMemory = true;
```

Please keep in mind that even if the current dataset was constructed with
all available properties this does not guarantee that the new dataset will
be initialized with the same set of properties. If the new data file
contains properties that were not part of the original data file, the new
extra property(ies) will not be initialized. If the new data file does not
contain one or more property that were previously available, then these
property(ies) will not be initialized.

Each successful data file reload should be accompanied by the integrity
check to verify that the properties you want have indeed been loaded. This
can be achieved by simply comparing the number of properties before and
after the reload as the number can not go up but it can go down.

The reload functionality works both with the single threaded as well as the
multi threaded modes. To try the reload functionality in single threaded
mode build with FIFTYONE_DEGREES_NO_THREADING defined. Or build without
FIFTYONE_DEGREES_NO_THREADING for multi threaded example.

In a single threaded environment the reload function is executed as part of
the normal flow of the program execution and will prevent any other actions
until the reload is complete.

Expected output:
```
...
Finished with hashcode '548397166'
Finished with hashcode '548397166'
Finished with hashcode '548397166'
Finished with hashcode '548397166'
Reloaded '3' times.
Failed to reload '0' times.
...
```

*/

#include <stdio.h>
#include <stdlib.h>

#ifdef _MSC_VER
#include <Windows.h>
#else
#include <unistd.h>
#endif

#ifdef _DEBUG
#ifdef _MSC_VER
#define _CRTDBG_MAP_ALLOC
#include <crtdbg.h>
#endif
#endif

#include "../../Base/ExampleBase.h"
#include "../../../../src/common/textfile.h"
#include "../../../../src/ipi/ipi.h"
#include "../../../../src/ipi/fiftyone.h"

/**
 * This example's source file, which every link it prints names as its
 * utm_content.
 */
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-c-ipintelligence-reloadfrommemory.c"

#define THREAD_COUNT 4

#ifndef TEST // Only main uses these, and the tests leave it out.
static const char *dataDir = "data/ip-intelligence";

// The free ASN data file is used by default, as any data file will do for
// this example and it is far smaller than the Lite file. It is downloaded
// when it is missing, or another file may be given on the command line.
static const char *dataFileName = "51Degrees-IPIV4AsnIpiV41.ipi";

static const char *ipAddressFileName = "evidence.yml";
#endif

// Returned by main. Set to 1 when the data file cannot be used.
static int exitCode = 0;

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
 * Bytes for the text of a property's values. Only the start of a longer text,
 * such as that of a detailed area, is in the hash code.
 */
#define VALUE_TEXT_BYTES 4096

/**
 * State containing the states for all threads running in the example.
 */
typedef struct shared_state_t {
	ResourceManager *manager; /**< Pointer to the manager containing the data
							  set */
	const char *ipAddressFilePath; /**< Path to the IP addresses to process */
	volatile long threadsFinished; /**< Number of threads that have finished
								   their processing */
	THREAD threads[THREAD_COUNT]; /**< Pointers to the running threads */
} sharedState;

/**
 * State for a single thread carrying out processing.
 */
typedef struct thread_state_t {
	ResourceManager *manager; /**< Pointer to the manager containing the data
							  set */
	unsigned long hashCode; /**< Running hash code for the processing being carried out.
				  This is used to verify the work carried out */
} threadState;

/**
 * Returns a basic hash code for the string value provided.
 * @param value string whose hash code is required.
 * @return the hash code for the string provided.
 */
static unsigned long generateHash(unsigned char *value) {
	unsigned long hashCode = 5381;
	for (int i; (i = *value++) != 0; ) {
		hashCode = ((hashCode << 5) + hashCode) + i;
	}
	return hashCode;
}

/**
 * Returns the hash code for the values of properties contained in the results.
 * @param results containing the results of processing
 */
static unsigned long getHashCode(ResultsIpi *results) {
	EXCEPTION_CREATE;
	unsigned long hashCode = 0;
	uint32_t requiredPropertyIndex;
	char valueText[VALUE_TEXT_BYTES] = "";
	DataSetIpi* dataSet = (DataSetIpi*)results->b.dataSet;
	for (requiredPropertyIndex = 0;
		requiredPropertyIndex < PropertiesGetRequiredPropertyCount(
			dataSet->b.b.available);
		requiredPropertyIndex++) {
		EXCEPTION_CLEAR;
		if (ResultsIpiGetHasValues(
			results,
			requiredPropertyIndex,
			exception) == true) {
			EXCEPTION_THROW;
			// Hash the text of all the property's values.
			ResultsIpiGetValuesStringByRequiredPropertyIndex(
				results,
				(int)requiredPropertyIndex,
				valueText,
				sizeof(valueText),
				",",
				exception);
			EXCEPTION_THROW;
			hashCode ^= generateHash((unsigned char*)valueText);
		}
	}
	return hashCode;
}

/**
 * Runs the performance test for the IP address provided. Called from the text
 * file iterator.
 * @param ipAddress to be used for the test
 * @param state instance of performanceThreadState
 */
static void executeTest(const char *ipAddress, void *state) {
	threadState* thread = (threadState*)state;
	ResultsIpi* results = ResultsIpiCreate(
		thread->manager);
	EvidenceKeyValuePairArray* evidence = EvidenceCreate(1);
	EvidenceAddString(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_QUERY,
		"client-ip-51d",
		ipAddress);
	EXCEPTION_CREATE;
	ResultsIpiFromEvidence(results, evidence, exception);
	EXCEPTION_THROW;
	thread->hashCode ^= getHashCode(results);
	EvidenceFree(evidence);
	ResultsIpiFree(results);
}

static void runRequestsSingle(sharedState *state) {
	sharedState *shared = (sharedState*)state;
	threadState thread;
	thread.hashCode = 0;
	thread.manager = shared->manager;

	const uint32_t ipsCount = fiftyoneDegreesIterateFakeIPv4s(
		0x00000000U,
		0xFFFFE381U,
		0x00068DB8U,
		executeTest,
		&thread);

	printf("Finished '%lu' addresses with hash code '%lu'\r\n",
		(unsigned long)ipsCount, (unsigned long)thread.hashCode);
}

static EXAMPLE_THREAD_RESULT runRequestsMulti(void *state) {
	sharedState *shared = (sharedState*)state;
	runRequestsSingle(shared);
	INTERLOCK_INC(&shared->threadsFinished);
	return EXAMPLE_THREAD_DONE;
}

/**
 * Starts threads that run IP intelligence. Must be done after the dataset
 * has been initialized.
 */
static void startThreads(sharedState *state) {
	int thread;
	for (thread = 0; thread < THREAD_COUNT; thread++) {
		THREAD_CREATE(
			state->threads[thread],
			runRequestsMulti,
			state);
	}
}

/**
 * Joins the threads and frees the memory occupied by the threads.
 */
static void joinThreads(sharedState *state) {
	int thread;
	for (thread = 0; thread < THREAD_COUNT; thread++) {
		THREAD_JOIN(state->threads[thread]);
		THREAD_CLOSE(state->threads[thread]);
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
	const char *message = StatusGetMessage(status, fileName);
	printf("%s\n", message);
	Free((void*)message);
}

static void run(
	ResourceManager *manager,
	const char *ipAddressFilePath,
	MemoryReader *reader) {
	StatusCode status;
	int numberOfReloads = 0;
	int numberOfReloadFails = 0;
	sharedState state;
	state.manager = manager;
	state.ipAddressFilePath = ipAddressFilePath;
	state.threadsFinished = 0;
	EXCEPTION_CREATE;

	if (ThreadingGetIsThreadSafe()) {
		printf("** Multi Threaded Reload Example **\r\n");
		startThreads(&state);
		// Reload before looking at the count, so there is always at least one
		// reload, even if the threads finish first.
		do {
			status = IpiReloadManagerFromMemory(
				manager,
				reader->startByte,
				reader->length,
				exception);
			if (status == SUCCESS) {
				numberOfReloads++;
			}
			else {
				// The data set in use stays, so carry on with it. Clear the
				// exception, as the next call needs one that is not set.
				numberOfReloadFails++;
				EXCEPTION_CLEAR;
			}
#ifdef _MSC_VER
			Sleep(50); // milliseconds
#else
			usleep(500000); // microseconds
#endif
			// The threads increment the count as it is read here, so it is
			// read atomically: compare and exchange 0 for 0 returns the
			// count and leaves it as it is.
		} while (INTERLOCK_EXCHANGE(state.threadsFinished, 0, 0) <
			THREAD_COUNT);
		joinThreads(&state);
	}
	else {
		printf("** Single Threaded Reload Example **\r\n");
		runRequestsSingle(&state);
		status = IpiReloadManagerFromMemory(
			manager,
			reader->startByte,
			reader->length,
			exception);
		if (status == SUCCESS) {
			numberOfReloads++;
		}
		else {
			// The data set in use stays, so carry on with it. Clear the
			// exception, as the next call needs one that is not set.
			numberOfReloadFails++;
			EXCEPTION_CLEAR;
		}
		runRequestsSingle(&state);
	}

	// Report the number of reloads.
	printf("Reloaded '%i' times.\r\n", numberOfReloads);
	printf("Failed to reload '%i' times.\r\n", numberOfReloadFails);
	printf("Program execution complete. Press Return to exit.");
}

void fiftyoneDegreesIpiReloadFromMemoryRun(
	const char *dataFilePath,
	const char *ipAddressFilePath,
	const char *requiredProperties,
	ConfigIpi config) {
	MemoryReader reader;
	StatusCode status;

	// Read the data file into memory for the initialise and reload operations.
	status = FileReadToByteArray(dataFilePath, &reader);
	if (status != SUCCESS) {
		reportStatus(status, dataFilePath);
		exitCode = 1;
		return;
	}

	// Set the required properties to the string provided in the arguments.
	PropertiesRequired reqProps = PropertiesDefault;

	// Set the required properties for hashing each test thread.
	reqProps.string = requiredProperties;

	ResourceManager manager;
	EXCEPTION_CREATE;
	status = IpiInitManagerFromMemory(
		&manager,
		&config,
		&reqProps,
		reader.startByte,
		reader.length,
		exception);

	if (status != SUCCESS) {
		reportStatus(status, dataFilePath);
		exitCode = 1;
	}
	else {
		EXCEPTION_THROW;

		// Run the reload tests.
		run(&manager, ipAddressFilePath, &reader);

		// Say what the Enterprise data file adds, on a free data file.
		fiftyoneDegreesExampleOfferEnterpriseProperties(
			&manager,
			requiredProperties,
			FIFTYONE_DEGREES_EXAMPLE_FILE);

		// Free the memory used by the manager.
		ResourceManagerFree(&manager);
	}

	// Free the memory for the test.
	Free(reader.startByte);
}

#ifndef TEST

int main(int argc, char* argv[]) {

	// Memory leak detection code.
#ifdef _DEBUG
#ifdef _MSC_VER
	_CrtSetReportMode(_CRT_WARN, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_WARN, _CRTDBG_FILE_STDERR);
#endif
#endif

	StatusCode status = SUCCESS;
	char dataFilePath[FILE_MAX_PATH];
	char ipAddressFilePath[FILE_MAX_PATH] = "";
	// An explicit data file path can be supplied in the _51DEGREES_IPI_PATH
	// environment variable, otherwise the parent folder structure is searched.
	const char *envDataFilePath =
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

	// Run the performance test.
	fiftyoneDegreesIpiReloadFromMemoryRun(
		dataFilePath,
		ipAddressFilePath,
		argc > 3 ? argv[3] : "RegisteredName,AsnName,IpRangeStart",
		CONFIG);

#ifdef _DEBUG
#ifdef _MSC_VER
	_CrtDumpMemoryLeaks();
#endif
#endif

	// End with where to find out more.
	fiftyoneDegreesExampleFindOutMore(stdout, FIFTYONE_DEGREES_EXAMPLE_FILE);

	// Wait for a character to be pressed.
	fgetc(stdin);

	return exitCode;
}

#endif
