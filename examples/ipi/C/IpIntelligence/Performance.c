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

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

 // Include ExmapleBase.h before others as it includes Windows 'crtdbg.h'
 // which requires to be included before 'malloc.h'.
#include "../../Base/ExampleBase.h"

/**
 * This example's source file, which every link it prints names as its
 * utm_content.
 */
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-c-ipintelligence-performance.c"

/**
 * @example IpIntelligence/Performance.c
 * The example illustrates a "clock-time" benchmark for assessing IP address
 * lookup speed.
 *
 * Using a YAML formatted evidence file - "evidence.yml" - from the
 * [data repository on GitHub](https://github.com/51Degrees/data/blob/main/ip-intelligence/evidence.yml).
 *
 * It's important to understand the trade-offs between performance, memory usage and accuracy, that
 * the 51Degrees pipeline configuration makes available, and this example shows a range of
 * different configurations to illustrate the difference in performance. Run with no arguments
 * it measures InMemory, Balanced, and LowMemory on the free data file. Run with any argument, or
 * with another data file, it measures only InMemory, or the configuration named with
 * --profile, as the others can take minutes with a large data file.
 *
 * Requesting properties from a single component
 * reduces lookup time compared with requesting properties from multiple components. If you
 * don't specify any properties, then all properties are returned.
 *
 * The command line can choose one configuration, its required properties,
 * whether each lookup reads nothing, the weighted values or the text of every
 * required property, and how many times the evidence is processed. Run with
 * --help to list the options.
 *
 * This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/ipi/C/IpIntelligence/Performance.c).
 *
 * @include{doc} example-require-datafile-ipi.txt
 */

// the default number of threads if one is not provided.
#define DEFAULT_NUMBER_OF_THREADS 2
// the default number of tests to execute.
#define DEFAULT_ITERATIONS 10000

// Parameters used for allocating memory when reading evidence. 
#define SIZE_OF_KEY 500
#define SIZE_OF_VALUE 1000
#define MAX_EVIDENCE 20

#ifndef TEST // Only main uses these, and the tests leave it out.
// The ip intelligence data folder from the sub module with lite ip intel data.
static const char* dataDir = "data/ip-intelligence";

// The free ASN data file is used by default, as any data file will do for
// this example and it is far smaller than the Lite file. It is downloaded
// when it is missing, or another file may be given on the command line.
// Contact us for a copy of the Enterprise data file:
// https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-c-ipintelligence-performance.c&utm_term=datafilename
static const char* dataFileName = "51Degrees-IPIV4AsnIpiV41.ipi";

// This file contains the 20,000 random IP formatted as header values.
static const char* evidenceFileName = "evidence.yml";
#endif

// Returned by main. Set to 1 when the data file cannot be used.
static int exitCode = 0;

/**
 * Configuration to use when building the dataset for benchmarking.
 */
typedef struct performanceConfig_t {
	// Base configuration
	ConfigIpi *config;
	// The required properties, or NULL for every property
	const char *properties;
} performanceConfig;

/**
 * What each lookup reads once the result has been found.
 */
typedef enum {
	READ_NONE, // Nothing, so only the result is found
	READ_VALUES, // The weighted values of every required property
	READ_TEXT // The text of every required property, as other languages read it
} readMode;

static const char* readModeNames[] = { "none", "values", "text" };

// Bytes of text each thread can hold for one property. A larger value is
// still converted in full, and only the bytes that fit are written.
#define TEXT_BUFFER_BYTES (1024 * 1024)

/**
 * Choices the command line can make. The defaults are what the performance
 * tests measure.
 */
typedef struct performanceSettings_t {
	// The configuration to run, or NULL for every entry in performanceConfigs
	ConfigIpi *config;
	// The required properties when a configuration is chosen, or NULL for all
	const char *properties;
	// What each lookup reads
	readMode read;
	// Number of times each thread processes its evidence when timed
	int passes;
	// True to keep the concurrency of the configuration rather than setting
	// it to the number of threads
	bool presetConcurrency;
	// Cache sizes to use, such as "values=50000,profiles=100000", where
	// "memory" in place of a size holds the collection in memory
	const char *caches;
} performanceSettings;

static performanceSettings settings = {
	NULL, NULL, READ_VALUES, 1, false, NULL };

// Number of entries at the start of performanceConfigs that are always run.
#define DEFAULT_CONFIGS 2

// True to run every entry in performanceConfigs rather than the first
// DEFAULT_CONFIGS. Set by main when the example is run with no arguments on the
// free data file, which is small enough for the slower configurations.
static bool everyConfig = false;

/**
 * Dataset configurations to run benchmarking against. The first
 * DEFAULT_CONFIGS are run unless --profile names another to run in their
 * place, and the rest only when everyConfig is set.
 * 
 * The compiler directive FIFTYONE_DEGREES_MEMORY_ONLY (which is not part of 
 * configuration) to compile out considerations for file based operation and 
 * thus provide maximum performance can be used to further improve performance.
 * 
 * InMemory - all the data is loaded into memory and file closed. Fast.
 * HighPerformance - all the data is loaded into memory from the data file, or
 *   only what the required properties read when some are named. Fast.
 * Balanced - popular data is loaded into memory, other cached and loaded from 
 *   data file. Quite slow, but okay for web sites.
 * LowMemory - all data loaded from data file when needed. Slow.
 */
performanceConfig performanceConfigs[] = {
	{ &IpiInMemoryConfig, "RegisteredName,AsnName" },
	{ &IpiInMemoryConfig, NULL },
	{ &IpiBalancedConfig, "RegisteredName,AsnName" },
	{ &IpiBalancedConfig, NULL },
	{ &IpiLowMemoryConfig, "RegisteredName,AsnName" },
	{ &IpiLowMemoryConfig, NULL },
};

/**
 * Pointer to evidence, and the next item in the list. 
 */
typedef struct evidence_node_t evidenceNode;
typedef struct evidence_node_t {
	EvidenceKeyValuePairArray* array; // evidence 
	evidenceNode* next; // null if the end of the list
} evidenceNode;

/**
 * Pointer to a shared string, and the next one in the linked list. Used to 
 * reduce the memory used when conduction a performance test with a lot of
 * evidence in a memory constrained environment.
 */
typedef struct shared_string_node_t sharedStringNode;
typedef struct shared_string_node_t {
	const char* value;
	size_t length;
	sharedStringNode* next;
} sharedStringNode;

/**
 * Early declaration of the performance state.
 */
typedef struct performanceState_t performanceState;

/**
 * State specific to a single thread.
 */
typedef struct threadState_t {
	// The main state containing the dataset.
	performanceState* mainState;
	// Pointer to the first item of evidence available.
	evidenceNode* evidenceFirst;
	// Pointer to the last item of evidence available.
	evidenceNode* evidenceLast;
	// Used to ensure compiler optimiser doesn't optimise out the very
	// method that the benchmark is testing.
	unsigned long long checkSum;
	// Number of ip intelligence iterations.
	unsigned long long iterations;
	// Number of times to process the evidence.
	int passes;
} threadState;

/**
 * Single state containing everything needed for running and then
 * reporting the performance tests.
 */
typedef struct performanceState_t {
	// Number of concurrent threads to benchmark
	uint16_t numberOfThreads;
	// Pointer to the first shared string.
	sharedStringNode* sharedStringFirst;
	// Pointer to the last shared string.
	sharedStringNode* sharedStringLast;
	// Number of sets of evidence in the evidence array
	int evidenceCount;
	// Number of sets of evidence to process
	int iterations;
	// Location of the 51Degrees data file
	const char* dataFileLocation;
	// True once the data file has been reported
	bool dataFileReported;
	// File pointer to write output to, usually stdout
	FILE* output;
	// File pointer to write results to, usually null
	FILE* resultsOutput;
	// Manager containing the dataset
	ResourceManager manager;
	// Running threads
	FIFTYONE_DEGREES_THREAD* threads;
	// Time in millis to startup the ip intelligence component.
	double startUpMillis;
	// Number of property values retrieved for each iteration.
	int availableProperties;
	// Max number of evidence key values pairs that will be processed.
	int maxEvidence;
	// The total time taken to run all the threads.
	double elapsedMilliSeconds;
	// Pointer to an array of size numberOfThreads containing the thread states.
	threadState* threadStates;
	// Index in threadStates that should be used when preparing evidence.
	int threadIndex;
} performanceState;

static const char* getOrAddSharedString(
	performanceState* perfState, 
	const char* target) {
	sharedStringNode* node = perfState->sharedStringFirst;
	while (node != NULL) {
		if (strcmp(target, node->value) == 0) {
			return node->value;
		}
		node = node->next;
	}
	
	// Create a new node to add to the head of the list.
	size_t length = strlen(target) + 1;
	node = (sharedStringNode*)Malloc(sizeof(sharedStringNode));
	if (node == NULL) {
		return NULL;
	}
	node->next = NULL;
	node->value = (const char*)Malloc(sizeof(char) * length);
	if (node->value == NULL) {
		return NULL;
	}
	memcpy((char*)node->value, target, length);

	// Add to the linked list or start a new linked list if this is the first.
	if (perfState->sharedStringFirst == NULL) {
		perfState->sharedStringFirst = node;
		perfState->sharedStringLast = node;
	}
	else {
		perfState->sharedStringLast->next = node;
		perfState->sharedStringLast = node;
	}

	// Return the string from the node.
	return node->value;
}

/**
 * Callback function to allocate memory for, and store, the evidence values
 * read from the YAML file.
 */
static void storeEvidence(KeyValuePair* pairs, uint16_t size, void* state) {
	EXCEPTION_CREATE;
	(void)exception; // Not used when exceptions are disabled.
	char* ptr;
	performanceState* perfState = (performanceState*)state;

	// Get the thread state to store this evidence against.
	threadState* threadState = perfState->threadStates + perfState->threadIndex;

	// Allocate space for this node and the evidence.
	evidenceNode* node = (evidenceNode*)Malloc(sizeof(evidenceNode));
	node->next = NULL;
	EvidenceKeyValuePairArray* evidence = EvidenceCreate(size);
	node->array = evidence;

	// Add the evidence node to the linked list of evidence nodes.
	if (threadState->evidenceFirst == NULL) {
		threadState->evidenceFirst = node;
		threadState->evidenceLast = node;
	}
	else {
		threadState->evidenceLast->next = node;
		threadState->evidenceLast = node;
	}	

	// Get the target pair that was just allocated.
	for (uint32_t i = 0; i < size; i++) {

		// Set prefix for the key.
		EvidencePrefixMap* prefix = EvidenceMapPrefix(pairs[i].key);
		if (prefix != NULL) {
			evidence->items[i].prefix = prefix->prefixEnum;

			// Get a shared string for the field name without the prefix and 
			// use this. Reduces memory consumption as there are only a limited
			// number of keys.
			evidence->items[i].item.key = getOrAddSharedString(
				perfState, 
				pairs[i].key + prefix->prefixLength);
			if (evidence->items[i].item.key == NULL) {
				EXCEPTION_THROW
			}
			evidence->items[i].item.keyLength = 
				strlen(evidence->items[i].item.key);
		}
		else {
			evidence->items[i].prefix = FIFTYONE_DEGREES_EVIDENCE_IGNORE;
			evidence->items[i].item.key = NULL;
			evidence->items[i].item.keyLength = 0;
		}

		// The evidence values here are IP addresses, which are all unique, so
		// de-duplicating them through shared strings would only add a lookup
		// per record and a structure holding one entry per record, with no
		// memory saving. Always copy the value into its own memory, which is
		// freed after the test.
		evidence->items[i].item.valueLength =
			evidence->items[i].parsedLength =
			strlen(pairs[i].value);
		evidence->items[i].item.value = (const char*)Malloc(
			sizeof(char) * (evidence->items[i].item.valueLength + 1));
		ptr = (char*)evidence->items[i].item.value;
		if (ptr == NULL) {
			EXCEPTION_THROW
		}
		memcpy(ptr, pairs[i].value, evidence->items[i].item.valueLength);
		*(ptr + evidence->items[i].item.valueLength) = '\0';
		evidence->items[i].parsedValue = evidence->items[i].item.value;
	}
	evidence->count = size;

	// Set the maximum capacity needed in evidence if higher.
	if (size > perfState->maxEvidence) {
		perfState->maxEvidence = size;
	}

	// Increment the total evidence count.
	perfState->evidenceCount++;

	// Increment the thread state index.
	perfState->threadIndex++;
	if (perfState->threadIndex == perfState->numberOfThreads) {
		perfState->threadIndex = 0;
	}
}

/**
 * Finds the result for each item of the thread's evidence and reads what the
 * settings ask for.
 * @param thisState the thread state
 * @param results used to find and read the results
 * @param evidence working copy of the evidence for the thread
 * @param text buffer for text, or NULL when text is not read
 */
static void runPass(
	threadState *thisState,
	ResultsIpi *results,
	EvidenceKeyValuePairArray *evidence,
	char *text) {
	EXCEPTION_CREATE;
	String* value;
	DataSetIpi* dataSet = (DataSetIpi*)results->b.dataSet;

	// Execute the performance test moving through the linked list.
	evidenceNode* node = thisState->evidenceFirst;

	for(; node != NULL; node = node->next) {

		// The evidence data structure has a field for pseudoEvidence which is
		// modified during processing. Therefore the node in the list can't
		// be used directly as it might be in use by another thread. Therefore
		// copy the immutable members of the evidence node.
		*evidence = *node->array;
		if (!evidence->count) {
			continue;
		}

		ResultsIpiFromIpAddressString(
			results,
			(const char *)evidence->items[0].parsedValue,
			evidence->items[0].parsedLength,
			exception);
		EXCEPTION_THROW;

		// Update the total number of lookups performed by the thread.
		thisState->iterations += results->count;

		// With nothing to read, the number of results is the checksum.
		if (settings.read == READ_NONE) {
			thisState->checkSum += results->count;
			continue;
		}

		// Get the all properties from the results if this is part of the
		// performance evaluation.
		for (uint32_t j = 0;
			j < PropertiesGetRequiredPropertyCount(dataSet->b.b.available);
			j++) {
			if (text != NULL) {
				// Increase the checksum with the length of the text.
				thisState->checkSum +=
					ResultsIpiGetValuesStringByRequiredPropertyIndex(
						results,
						(int)j,
						text,
						TEXT_BUFFER_BYTES,
						"|",
						exception);
				EXCEPTION_THROW;
			}
			else if (ResultsIpiGetValues(
				results,
				j,
				exception) != NULL && EXCEPTION_OKAY) {
				value = (String*)results->values.items[0].item.data.ptr;
				if (results->values.count > 0 && value != NULL) {
					// Increase the checksum with the size of the string to
					// provide a crude checksum.
					thisState->checkSum += value->size;
				}
			}
		}
	}
}

/**
 * Run IP address lookups using the evidence on a single thread.
 * @param state pointer to the thread state
 */
EXAMPLE_THREAD_RESULT runPerformanceThread(void* state) {
	EXCEPTION_CREATE;
	(void)exception; // Not used when exceptions are disabled.
	threadState *thisState = (threadState*)state;

	// Create an instance of results to access the returned values.
	ResultsIpi *results = ResultsIpiCreate(&thisState->mainState->manager);

	// Thread specific evidence instance.
	EvidenceKeyValuePairArray* evidence = EvidenceCreate(
		thisState->mainState->maxEvidence);
	for (uint32_t i = 0; i < evidence->capacity; i++) {
		evidence->items[i].header = NULL;
	}

	// Text is read into a buffer for each thread, as other languages do.
	char* text = NULL;
	if (settings.read == READ_TEXT) {
		text = (char*)Malloc(TEXT_BUFFER_BYTES);
		if (text == NULL) {
			EXCEPTION_SET(INSUFFICIENT_MEMORY);
			EXCEPTION_THROW;
		}
	}

	for (int pass = 0; pass < thisState->passes; pass++) {
		runPass(thisState, results, evidence, text);
	}

	if (text != NULL) {
		Free(text);
	}
	EvidenceFree(evidence);
	ResultsIpiFree(results);

	if (ThreadingGetIsThreadSafe()) {
		THREAD_EXIT;
	}
	return EXAMPLE_THREAD_DONE;
}
/**
 * Execute IP address lookups on specified number of threads.
 * @param state continaing the dataset to use
 * @param passes number of times each thread processes its evidence
 * @return elapsed millis
 */
double runTests(performanceState *state, int passes) {

	// Reset the checksums for all the thread states before running the tests.
	for (int i = 0; i < state->numberOfThreads; i++) {
		state->threadStates[i].checkSum = 0;
		state->threadStates[i].iterations = 0;
		state->threadStates[i].passes = passes;
	}

	int thread;

	TIMER_CREATE;
	TIMER_START;

	if (ThreadingGetIsThreadSafe()) {

		// Create and start the threads.
		for (thread = 0; thread < state->numberOfThreads; thread++) {
			THREAD_CREATE(
				state->threads[thread],
				runPerformanceThread,
				&state->threadStates[thread]);
		}

		// Wait for them to finish.
		for (thread = 0; thread < state->numberOfThreads; thread++) {
			THREAD_JOIN(state->threads[thread]);
			THREAD_CLOSE(state->threads[thread]);
		}
	}
	else {
		fprintf(state->output, "Example not build with multi threading support.\n");
		runPerformanceThread(&state->threadStates[0]);
	}
	TIMER_END;
	return TIMER_ELAPSED;
}

/**
 * Report per thread and overall lookup performance.
 * @param state contains benchmarking results for each thread
 */
void doReport(performanceState *state) {

	// Work out the checksum and iterations from all threads.
	unsigned long long checksum = 0;
	unsigned long long iterations = 0;
	for (int i = 0; i < state->numberOfThreads; i++) {
		checksum += state->threadStates[i].checkSum;
		iterations += state->threadStates[i].iterations;
	}

	// output the results from the benchmark to the console
	const int lookups = state->evidenceCount * settings.passes;
	double millisPerTest = state->elapsedMilliSeconds / (double)lookups;
	fprintf(state->output,
		"%d lookups, Average ms per lookup: %f, Lookups per second: %.0lf\n",
		lookups,
		millisPerTest,
		round(1000.0 / millisPerTest));
	fprintf(state->output,
		"Concurrent threads: %d, Checksum: %llu, Iterations: %llu\n",
		state->numberOfThreads,
		checksum,
		iterations);
	fprintf(state->output,
		"Startup ms %.0lf\n",
		state->startUpMillis);
	fprintf(state->output,
		"Properties retrieved %d\n",
		state->availableProperties);
	fprintf(state->output, "\n");

	if (state->resultsOutput != NULL) {
		fprintf(state->resultsOutput, "  \"LookupsPerSecond\": %.2f,\n", round(1000.0 / millisPerTest));
		fprintf(state->resultsOutput, "  \"StartupMs\": %.0lf,\n", state->startUpMillis);
	}
}

/**
 * Gets the configuration of the collection with the name given.
 * @param config the configuration of the data set
 * @param name of the collection, which need not be null terminated
 * @param length of the name
 * @return the configuration, or NULL if there is no such collection
 */
static fiftyoneDegreesCollectionConfig* getCollectionConfig(
	ConfigIpi *config,
	const char *name,
	size_t length) {
	const struct {
		const char *name;
		fiftyoneDegreesCollectionConfig *config;
	} items[] = {
		{ "strings", &config->strings },
		{ "components", &config->components },
		{ "maps", &config->maps },
		{ "properties", &config->properties },
		{ "values", &config->values },
		{ "profiles", &config->profiles },
		{ "graphs", &config->graphs },
		{ "profileGroups", &config->profileGroups },
		{ "profileOffsets", &config->profileOffsets },
		{ "propertyTypes", &config->propertyTypes },
		{ "graph", &config->graph } };
	for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
		if (strlen(items[i].name) == length &&
			strncmp(items[i].name, name, length) == 0) {
			return items[i].config;
		}
	}
	return NULL;
}

/**
 * Sets the caches named in a list such as "values=50000,profiles=memory". A
 * size gives the collection a cache of that many entries, and "memory" holds
 * the collection in memory.
 * @param config the configuration to change
 * @param caches the list, or NULL to change nothing
 * @return false if the list cannot be used
 */
static bool applyCaches(ConfigIpi *config, const char *caches) {
	const char *next = caches;
	while (next != NULL && *next != '\0') {
		const char *equals = strchr(next, '=');
		if (equals == NULL) {
			return false;
		}
		fiftyoneDegreesCollectionConfig *collection = getCollectionConfig(
			config,
			next,
			(size_t)(equals - next));
		if (collection == NULL) {
			return false;
		}
		const char *value = equals + 1;
		if (strncmp(value, "memory", 6) == 0) {
			collection->loaded = true;
		}
		else {
			char *end;
			const unsigned long capacity = strtoul(value, &end, 10);
			if (end == value) {
				return false;
			}
			collection->loaded = false;
			collection->capacity = (uint32_t)capacity;
		}
		next = strchr(value, ',');
		if (next != NULL) {
			next++;
		}
	}
	return true;
}

/**
 * Set up and execute a benchmark test.
 * @param state overall performance state
 * @param config the configuration to use for this benchmark
 */
void executeBenchmark(
	performanceState *state,
	performanceConfig config) {
	// Make a local copy of the config as we're going to alter it a bit.
	ConfigIpi dataSetConfig = *config.config;

	// Output the name of the stock configuration before changing parameters.
	fprintf(state->output,
		"Benchmarking with profile: %s AllProperties: %s\n",
		fiftyoneDegreesExampleGetConfigName(dataSetConfig),
		config.properties == NULL ? "True" : "False");
	fprintf(state->output,
		"Read: %s, Passes: %d, Concurrency: %s, Caches: %s\n",
		readModeNames[settings.read],
		settings.passes,
		settings.presetConcurrency ? "preset" : "threads",
		settings.caches == NULL ? "preset" : settings.caches);

	EXCEPTION_CREATE;

	PropertiesRequired properties = PropertiesDefault;
	if (config.properties != NULL) {
		properties.string = config.properties;
	}

	if (settings.presetConcurrency == false) {
		dataSetConfig.strings.concurrency = state->numberOfThreads;
		dataSetConfig.components.concurrency = state->numberOfThreads;
		dataSetConfig.maps.concurrency = state->numberOfThreads;
		dataSetConfig.properties.concurrency = state->numberOfThreads;
		dataSetConfig.values.concurrency = state->numberOfThreads;
		dataSetConfig.profiles.concurrency = state->numberOfThreads;
		dataSetConfig.graph.concurrency = state->numberOfThreads;
		dataSetConfig.graphs.concurrency = state->numberOfThreads;
		dataSetConfig.profileGroups.concurrency = state->numberOfThreads;
		dataSetConfig.profileOffsets.concurrency = state->numberOfThreads;
		dataSetConfig.propertyTypes.concurrency = state->numberOfThreads;
	}
	if (applyCaches(&dataSetConfig, settings.caches) == false) {
		fprintf(state->output, "The caches '%s' are not valid\n",
			settings.caches);
		exitCode = 1;
		return;
	}

	state->threads = (FIFTYONE_DEGREES_THREAD*)
		Malloc(sizeof(FIFTYONE_DEGREES_THREAD) * state->numberOfThreads);

	fprintf(state->output, "Initialize ip intelligence\n");
	
	TIMER_CREATE;
	TIMER_START;
	
	StatusCode status = IpiInitManagerFromFile(
		&state->manager,
		&dataSetConfig,
		&properties,
		state->dataFileLocation,
		exception);
	if (status != SUCCESS) {
		const char* message = StatusGetMessage(status, state->dataFileLocation);
		fprintf(state->output, "%s\n", message);
		Free((void*)message);
		Free(state->threads);
		exitCode = 1;
		return;
	}
	EXCEPTION_THROW;
	
	TIMER_END;
	state->startUpMillis = TIMER_ELAPSED;

	// Check data file
	DataSetIpi* dataset = DataSetIpiGet(&state->manager);
	state->availableProperties = PropertiesGetRequiredPropertyCount(
		dataset->b.b.available);
	fiftyoneDegreesExampleReportEnterpriseProperties(
		stdout,
		dataset,
		properties.string);
	// Every configuration uses the same data file, so report it once.
	if (state->dataFileReported == false) {
		fiftyoneDegreesExampleCheckDataFile(
			dataset,
			FIFTYONE_DEGREES_EXAMPLE_FILE);
		state->dataFileReported = true;
	}
	DataSetIpiRelease(dataset);

	// Normally the benchmark is run twice, the first pass warming the caches.
	// The memory-only build holds the whole dataset in memory with no caches to
	// warm, so that warmup pass just doubles the work for no measurable benefit;
	// skip it there and only warm up the standard build, whose caches benefit.
	if (!CollectionGetIsMemoryOnly()) {
		fprintf(state->output, "Warming up\n");
		runTests(state, 1);
	}

	fprintf(state->output, "Running\n");
	fflush(state->output);
	state->elapsedMilliSeconds = runTests(state, settings.passes);
	fprintf(state->output,
		"Finished - Execution time was %lf ms\n",
		state->elapsedMilliSeconds);

	ResourceManagerFree(&state->manager);
	Free(state->threads);

	doReport(state);
}

/**
 * Frees the memory used by the evidence linked list.
 */
void freeEvidence(performanceState* state) {
	for(int i = 0; i < state->numberOfThreads; i++) {
		evidenceNode* node = state->threadStates[i].evidenceFirst;
		while (node != NULL) {
			EvidenceKeyValuePairArray* evidence = node->array;
			for (uint32_t j = 0; j < evidence->count; j++) {
				if (evidence->items[j].item.value != NULL) {
					Free((void*)evidence->items[j].item.value);
				}
			}
			EvidenceFree(evidence);
			evidenceNode* next = node->next;
			Free(node);
			node = next;
		}
	}
}

/**
 * Frees the memory used by the shared string linked list.
 */
void freeSharedStrings(performanceState* state) {
	sharedStringNode* node = state->sharedStringFirst;
	while (node != NULL) {
		Free((void*)node->value);
		sharedStringNode* next = node->next;
		Free(node);
		node = next;
	}
}

/**
 * Runs benchmarks for various configurations.
 *
 * @param dataFilePath path to the 51Degrees ip intel data file for testing
 * @param evidenceFilePath path to a text file of evidence
 * @param numberOfThreads number of concurrent threads
 * @param output file pointer to print output to
 * @param iterations number of evidence pairs to include
 * @param resultsOutput file pointer to print results file to
 */
void fiftyoneDegreesIpiPerformance(
	const char* dataFilePath,
	const char* evidenceFilePath,
	uint16_t numberOfThreads,
	int iterations,
	FILE* output,
	FILE* resultsOutput) {
	performanceState state;

	// Check that the memory only configuration is being used.
	fprintf(output, "Running Performance example - ");
	if (CollectionGetIsMemoryOnly()) {
		fprintf(output, "optimised build\n");
	}
	else {
		fprintf(output, "standard build\n");
		printf("\033[0;33m");
		fprintf(
			output,
			"Use FIFTYONE_DEGREES_MEMORY_ONLY directive for optimum " \
			"performance\n");
		printf("\033[0m");
	}

	state.dataFileLocation = dataFilePath;
	state.dataFileReported = false;
	state.output = output;
	state.resultsOutput = resultsOutput;
	state.evidenceCount = 0;
	if (ThreadingGetIsThreadSafe()) {
		state.numberOfThreads = numberOfThreads;
	}
	else {
		state.numberOfThreads = 1;
	}
	state.threadStates = (threadState*)
		Malloc(sizeof(threadState) * numberOfThreads);
	for(int i = 0; i < numberOfThreads; i++) {
		state.threadStates[i].evidenceFirst = NULL;
		state.threadStates[i].evidenceLast = NULL;
		state.threadStates[i].mainState = &state;
	}
	state.iterations = iterations;

	// Allocate working memory for iterating over the YAML evidence source.
	char buffer[MAX_EVIDENCE * (SIZE_OF_KEY + SIZE_OF_VALUE)];
	KeyValuePair pair[MAX_EVIDENCE];
	char key[MAX_EVIDENCE][SIZE_OF_KEY];
	char value[MAX_EVIDENCE][SIZE_OF_VALUE];
	for (int i = 0; i < MAX_EVIDENCE; i++) {
		pair[i].key = key[i];
		pair[i].keyLength = SIZE_OF_KEY;
		pair[i].value = value[i];
		pair[i].valueLength = SIZE_OF_VALUE;
	}
	// Iterate over the YAML evidence source storing each entry in memory as 
	// evidence.
	fprintf(
		state.output,
		"Reading '%i' evidence records into memory.\n",
		state.iterations);
	
	// Set the state to empty default values.
	state.evidenceCount = 0;
	state.maxEvidence = 0;
	state.threadIndex = 0;
	state.sharedStringFirst = NULL;
	state.sharedStringLast = NULL;

	YamlFileIterateWithLimit(
		evidenceFilePath,
		buffer,
		sizeof(buffer),
		pair,
		MAX_EVIDENCE,
		state.iterations,
		&state,
		storeEvidence);

	// Report the number of evidence records read.
	fprintf(
		state.output,
		"Read '%i' evidence records into memory.\n",
		state.evidenceCount);

	if (state.resultsOutput != NULL) {
		fprintf(state.resultsOutput, "{");
	}

	// The configuration chosen on the command line replaces the list.
	performanceConfig chosen = { settings.config, settings.properties };
	performanceConfig *configs = performanceConfigs;
	int configsCount = everyConfig ?
		(int)(sizeof(performanceConfigs) / sizeof(performanceConfig)) :
		DEFAULT_CONFIGS;
	if (settings.config != NULL) {
		configs = &chosen;
		configsCount = 1;
	}

	// Run the selected benchmarks using the evidence now in memory.
	for (int i = 0; i < configsCount; i++) {

		performanceConfig config = configs[i];

		if (CollectionGetIsMemoryOnly() == false ||
			config.config->b.allInMemory == true) {

			if (state.resultsOutput != NULL) {
				fprintf(state.resultsOutput, "%s\n\"%s%s\": {\n",
					i > 0 ? "," : "",
					fiftyoneDegreesExampleGetConfigName(*(config.config)),
					config.properties == NULL ? "_All" : "");
			}

			executeBenchmark(&state, config);

			if (state.resultsOutput != NULL) {
				fprintf(state.resultsOutput, "}");
			}
		}
	}
	
	if (state.resultsOutput != NULL) {
		fprintf(state.resultsOutput, "}\n");
	}

	// Free the memory used by the shared strings.
	freeSharedStrings(&state);

	// Free the memory used for the evidence.
	freeEvidence(&state);

	// Free the memory used for results and thread state.
	Free(state.threadStates);

	fprintf(output, "Finished Performance example\n");
}

/**
 * Implementation of function fiftyoneDegreesExampleRunPtr.
 */
void fiftyoneDegreesExampleCPerformanceRun(ExampleParameters* params) {
	// Call the actual function.
	fiftyoneDegreesIpiPerformance(
		params->dataFilePath,
		params->evidenceFilePath,
		params->numberOfThreads,
		params->iterations,
		params->output,
		params->resultsOutput);
}

#ifndef TEST

#define DATA_OPTION "--data-file"
#define DATA_OPTION_SHORT "-d"
#define IP_ADDRESSES_OPTION "--ip-addresses-file"
#define IP_ADDRESSES_OPTION_SHORT "-a"
#define THREAD_OPTION "--threads"
#define THREAD_OPTION_SHORT "-t"
#define JSON_OPTION "--json-output"
#define JSON_OPTION_SHORT "-j"
#define ITERATIONS_OPTION "--iterations"
#define ITERATIONS_OPTION_SHORT "-i"
#define PROFILE_OPTION "--profile"
#define PROFILE_OPTION_SHORT "-p"
#define PROPERTIES_OPTION "--properties"
#define PROPERTIES_OPTION_SHORT "-r"
#define READ_OPTION "--read"
#define READ_OPTION_SHORT "-e"
#define PASSES_OPTION "--passes"
#define PASSES_OPTION_SHORT "-n"
#define PRESET_CONCURRENCY_OPTION "--preset-concurrency"
#define PRESET_CONCURRENCY_OPTION_SHORT "-c"
#define CACHES_OPTION "--caches"
#define CACHES_OPTION_SHORT "-k"
#define HELP_OPTION "--help"
#define HELP_OPTION_SHORT "-h"
#define OPTION_PADDING(o) ((int)(30 - strlen(o)))
#define OPTION_MESSAGE(m, o, s) printf("  %s, %s%*s: %s\n", o, s, OPTION_PADDING(o), " ", m);

/**
 * Print the available options to the output.
 */
void printHelp() {
	printf("Available options are:\n");
	OPTION_MESSAGE("Path to a 51Degrees IPI data file", DATA_OPTION, DATA_OPTION_SHORT);
	OPTION_MESSAGE("Path to a IP Addresses YAML file", IP_ADDRESSES_OPTION, IP_ADDRESSES_OPTION_SHORT);
	OPTION_MESSAGE("Number of threads to run in parallel", THREAD_OPTION, THREAD_OPTION_SHORT);
	OPTION_MESSAGE("Number of iterations", ITERATIONS_OPTION, ITERATIONS_OPTION_SHORT);
	OPTION_MESSAGE("Path to a file to output JSON format results to", JSON_OPTION, JSON_OPTION_SHORT);
	OPTION_MESSAGE("One configuration to run, such as Balanced",
		PROFILE_OPTION, PROFILE_OPTION_SHORT);
	OPTION_MESSAGE("Its required properties, or all for every property",
		PROPERTIES_OPTION, PROPERTIES_OPTION_SHORT);
	OPTION_MESSAGE("What each lookup reads, which is none, values or text",
		READ_OPTION, READ_OPTION_SHORT);
	OPTION_MESSAGE("Times each thread processes its evidence when timed",
		PASSES_OPTION, PASSES_OPTION_SHORT);
	OPTION_MESSAGE("Keep the configuration's concurrency",
		PRESET_CONCURRENCY_OPTION, PRESET_CONCURRENCY_OPTION_SHORT);
	OPTION_MESSAGE("Caches, such as values=50000,profileGroups=memory",
		CACHES_OPTION, CACHES_OPTION_SHORT);
	OPTION_MESSAGE("Print this help", HELP_OPTION, HELP_OPTION_SHORT);
}

/**
 * Gets the configuration with the name given.
 * @param name of the configuration, such as Balanced
 * @return the configuration, or NULL if there is none of that name
 */
static ConfigIpi* getConfigByName(const char *name) {
	const struct {
		const char *name;
		ConfigIpi *config;
	} configs[] = {
		{ "InMemory", &IpiInMemoryConfig },
		{ "HighPerformance", &IpiHighPerformanceConfig },
		{ "LowMemory", &IpiLowMemoryConfig },
		{ "Balanced", &IpiBalancedConfig },
		{ "BalancedTemp", &IpiBalancedTempConfig } };
	for (size_t i = 0; i < sizeof(configs) / sizeof(configs[0]); i++) {
		if (strcmp(configs[i].name, name) == 0) {
			return configs[i].config;
		}
	}
	return NULL;
}

/**
 * Gets the read mode with the name given.
 * @param name of the read mode, such as text
 * @param read set to the read mode found
 * @return false if there is no read mode of that name
 */
static bool getReadModeByName(const char *name, readMode *read) {
	const int count = (int)(sizeof(readModeNames) / sizeof(readModeNames[0]));
	for (int i = 0; i < count; i++) {
		if (strcmp(readModeNames[i], name) == 0) {
			*read = (readMode)i;
			return true;
		}
	}
	return false;
}

/**
 * Only included if the example us being used from the console. Not included
 * when part of a test framework where the main method is not required.
 * @arg1 data file path
 * @arg2 IP addresses file path
 * @arg3 number of threads
 * @arg4 JSON output file
 */
int main(int argc, char* argv[]) {

	StatusCode status = SUCCESS;
	char dataFilePath[FILE_MAX_PATH];
	char evidenceFilePath[FILE_MAX_PATH];
	uint16_t numberOfThreads = DEFAULT_NUMBER_OF_THREADS;
	int iterations = DEFAULT_ITERATIONS;
	char *outFile = NULL;
	const char *envDataFilePath =
		fiftyoneDegreesExampleGetDataFilePathFromEnvironment();
	dataFilePath[0] = '\0';
	evidenceFilePath[0] = '\0';

	for (int i = 0; i < argc; i++) {
		if (strcmp(argv[i], DATA_OPTION) == 0 ||
			strcmp(argv[i], DATA_OPTION_SHORT) == 0) {
			// Set data file path
			if (fiftyoneDegreesExampleCopyPath(
				argv[i + 1],
				dataFilePath,
				sizeof(dataFilePath)) != SUCCESS) {
				return 1;
			}
		}
		else if (strcmp(argv[i], IP_ADDRESSES_OPTION) == 0 ||
			strcmp(argv[i], IP_ADDRESSES_OPTION_SHORT) == 0) {
			// Set evidence file path
			if (fiftyoneDegreesExampleCopyPath(
				argv[i + 1],
				evidenceFilePath,
				sizeof(evidenceFilePath)) != SUCCESS) {
				return 1;
			}
		}
		else if (strcmp(argv[i], THREAD_OPTION) == 0 ||
			strcmp(argv[i], THREAD_OPTION_SHORT) == 0) {
			// Set the number of threads
			numberOfThreads = (uint16_t)atoi(argv[i + 1]);
		}
		else if (strcmp(argv[i], JSON_OPTION) == 0 ||
			strcmp(argv[i], JSON_OPTION_SHORT) == 0) {
			// Set the JSON results file
			outFile = argv[i + 1];
		}
		else if (strcmp(argv[i], ITERATIONS_OPTION) == 0 ||
			strcmp(argv[i], ITERATIONS_OPTION_SHORT) == 0) {
			// Set the iterations per thread
			iterations = atoi(argv[i + 1]);
		}
		else if (strcmp(argv[i], PROFILE_OPTION) == 0 ||
			strcmp(argv[i], PROFILE_OPTION_SHORT) == 0) {
			// Set the one configuration to run
			settings.config = getConfigByName(argv[i + 1]);
			if (settings.config == NULL) {
				printf("The profile '%s' is not recognized.\n", argv[i + 1]);
				return 1;
			}
		}
		else if (strcmp(argv[i], PROPERTIES_OPTION) == 0 ||
			strcmp(argv[i], PROPERTIES_OPTION_SHORT) == 0) {
			// Set the required properties, where all names nothing
			settings.properties =
				strcmp(argv[i + 1], "all") == 0 ? NULL : argv[i + 1];
		}
		else if (strcmp(argv[i], READ_OPTION) == 0 ||
			strcmp(argv[i], READ_OPTION_SHORT) == 0) {
			// Set what each lookup reads
			if (getReadModeByName(argv[i + 1], &settings.read) == false) {
				printf("The read '%s' is not recognized.\n", argv[i + 1]);
				return 1;
			}
		}
		else if (strcmp(argv[i], PASSES_OPTION) == 0 ||
			strcmp(argv[i], PASSES_OPTION_SHORT) == 0) {
			// Set the number of timed passes over the evidence
			settings.passes = atoi(argv[i + 1]);
			if (settings.passes < 1) {
				printf("The passes must be at least 1.\n");
				return 1;
			}
		}
		else if (strcmp(argv[i], PRESET_CONCURRENCY_OPTION) == 0 ||
			strcmp(argv[i], PRESET_CONCURRENCY_OPTION_SHORT) == 0) {
			// Keep the concurrency of the configuration
			settings.presetConcurrency = true;
		}
		else if (strcmp(argv[i], CACHES_OPTION) == 0 ||
			strcmp(argv[i], CACHES_OPTION_SHORT) == 0) {
			// Set the caches to use
			settings.caches = argv[i + 1];
		}
		else if (strcmp(argv[i], HELP_OPTION) == 0 ||
			strcmp(argv[i], HELP_OPTION_SHORT) == 0) {
			// Print the help options
			printHelp();
			fiftyoneDegreesExampleFindOutMore(stdout, FIFTYONE_DEGREES_EXAMPLE_FILE);
			return 0;
		}
		else if (argv[i][0] == '-') {
			// Something invalid was entered, so do not continue
			printf(
				"The option '%s' is not recognized. Use %s (%s) to list options.",
				argv[i],
				HELP_OPTION,
				HELP_OPTION_SHORT);
			return 1;
		}
		else {
			// Do nothing, this is a value.
		}
	}

	// An explicit data file path can be supplied in the _51DEGREES_IPI_PATH
	// environment variable, otherwise the parent folder structure is searched.
	if (strlen(dataFilePath) == 0 &&
		envDataFilePath != NULL && envDataFilePath[0] != '\0') {
		if (strlen(envDataFilePath) >= sizeof(dataFilePath)) {
			printf("The data file path set in the environment is too "
				"long.\n");
#ifndef TEST
			fgetc(stdin);
#endif
			return 1;
		}
		memcpy(dataFilePath, envDataFilePath, strlen(envDataFilePath) + 1);
	}

	if (strlen(dataFilePath) == 0) {
		status = fiftyoneDegreesExampleGetFilePath(
			dataDir,
			dataFileName,
			dataFilePath,
			sizeof(dataFilePath));
		if (status != SUCCESS) {
			printf(("Failed to find an ip intelligence "
				"data file. Make sure the data submodule is there, "
				"by running `git submodule update --init data`, and "
				"run this example again to download the file.\n"));
#ifndef TEST
			fgetc(stdin);
#endif
			return 1;
		}
	}

	if (strlen(evidenceFilePath) == 0) {
		status = fiftyoneDegreesExampleGetFilePath(
			dataDir,
			evidenceFileName,
			evidenceFilePath,
			sizeof(evidenceFilePath));
		if (status != SUCCESS) {
			printf(("Failed to find an ip intelligence "
				"evidence file. Make sure the data submodule is there "
				"by running `git submodule update --init data`.\n"));
#ifndef TEST
			fgetc(stdin);
#endif
			return 1;
		}
	}

	// The slower configurations are only run on the free data file, and only
	// when nothing else was asked for.
	everyConfig = argc == 1 && strstr(dataFilePath, dataFileName) != NULL;

	ExampleParameters params;
	params.dataFilePath = dataFilePath;
	params.evidenceFilePath = evidenceFilePath;
	params.numberOfThreads = numberOfThreads;
	params.iterations = iterations;
	params.output = stdout;
	if (outFile != NULL) {
		params.resultsOutput = fiftyoneDegreesExampleFileOpenWrite(outFile);
	}
	else {
		params.resultsOutput = NULL;
	}
	// Run the example
	fiftyoneDegreesExampleMemCheck(
		&params,
		fiftyoneDegreesExampleCPerformanceRun);

	if (outFile != NULL) {
		fclose(params.resultsOutput);
	}

	// End with where to find out more.
	fiftyoneDegreesExampleFindOutMore(stdout, FIFTYONE_DEGREES_EXAMPLE_FILE);

	return exitCode;
}

#endif
