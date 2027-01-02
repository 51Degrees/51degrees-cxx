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
@example Hash/MatchMetrics.c
Match metrics example of using 51Degrees device detection.

The example also shows that asking for fewer properties can make detection
faster. Each property belongs to a component, such as the hardware or the
browser, and only the components of the required properties are matched. So when
the properties asked for all belong to one component the detection needs fewer
iterations, and less time, than when they belong to several.

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/dd/C/Hash/MatchMetrics.c).

The example shows how to:

1. Specify the name of the data file and properties the data set should be
initialised with.
```
const char* fileName = argv[1];
fiftyoneDegreesPropertiesRequired properties =
	fiftyoneDegreesPropertiesDefault;
properties.string = "IsMobile";
```

2. Instantiate the 51Degrees data set within a resource manager from the
specified data file with the required properties and the specified
configuration.
```
fiftyoneDegreesStatusCode status =
	fiftyoneDegreesHashInitManagerFromFile(
		&manager,
		&config,
		&properties,
		dataFilePath,
		exception);
```

3. Create a results instance ready to be populated by the data set.
```
fiftyoneDegreesResultsHash *results =
	fiftyoneDegreesResultsHashCreate(
		&manager,
		1,
		0);
```

4. Process a single HTTP User-Agent string to retrieve the values associated
with the User-Agent for the selected properties.
```
fiftyoneDegreesResultsHashFromUserAgent(
	results,
	mobileUserAgent,
	strlen(mobileUserAgent),
	exception);
```

5. Obtain the match metrics. The results hold a result for each component,
such as the hardware or the browser, and the metrics are taken across them.
A walk of a component's graph sets the metrics of its result, so any graph not
yet walked is walked first. A metric that is not needed can be passed as NULL.
```
fiftyoneDegreesHashMatchMethod method;
int32_t drift, difference, iterations;
fiftyoneDegreesResultsHashGetMatchMetrics(
	results,
	&method,
	&difference,
	&drift,
	&iterations,
	NULL,
	exception);
```

6. The drift is the largest number of characters a matched substring of a
result was from where it was expected to be found, added up over the results.
The maximum drift to allow when finding a match can be set through the
configuration structure.

7. The difference is the total difference in hash code values between the
matched substrings and the actual substrings. The maximum difference to allow
when finding a match can be set through the configuration structure.

8. The iterations are the number of iterations required to get the device
offset in the devices collection in the graph of nodes. This is indicative of
the time taken to fetch the result.

9. The method is the highest method any result used, which provides
information about the algorithm that was used to perform detection for a
particular User-Agent. For more information on what each method means please
see:
<a href="https://51degrees.com/documentation/_device_detection__hash.html?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-c-hash-matchmetrics.c&utm_term=header">
How device detection works</a>.

10. Obtain the matched User-Agent of the first result, which holds the matched
substrings of the User-Agent separated with underscores.
```
const char *matchedUserAgent =
	fiftyoneDegreesResultsHashGetMatchedUserAgent(results, 0, exception);
```

11. Release the memory used by the results.
```
fiftyoneDegreesResultsHashFree(results);
```

12. Finally release the memory used by the data set resource.
```
fiftyoneDegreesResourceManagerFree(&manager);
```
*/

#include <stdio.h>

// Include ExmapleBase.h before others as it includes Windows 'crtdbg.h'
// which requires to be included before 'malloc.h'.
#include "ExampleBase.h"
#include "../../../../src/dd/hash/hash.h"
#include "../../../../src/dd/hash/fiftyone.h"

/**
 * This example's source file, which every link it prints names as its
 * utm_content.
 */
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-c-hash-matchmetrics.c"

#ifndef TEST // Only main uses these, and the tests leave it out.
static const char *dataDir = "data/device-detection";

static const char *dataFileName = "51Degrees-LiteV4.1.hash";
#endif

// Returned by main. Set to 1 when the data file cannot be used.
static int exitCode = 0;

static char valueBuffer[1024] = "";

static const char* getPropertyValueAsString(
	ResultsHash *results,
	const char *propertyName) {
	EXCEPTION_CREATE;
	ResultsHashGetValuesString(
		results,
		propertyName,
		valueBuffer,
		sizeof(valueBuffer),
		(char*)",",
		exception);
	EXCEPTION_THROW;
	return valueBuffer;
}

static void outputMatchMetrics(ResultsHash *results) {
	EXCEPTION_CREATE;
	char deviceId[40];
	HashMatchMethod matchMethod;
	int32_t drift, difference, iterations;
	HashGetDeviceIdFromResults(
		results,
		deviceId,
		sizeof(deviceId),
		exception);
	EXCEPTION_THROW;
	ResultsHashGetMatchMetrics(
		results,
		&matchMethod,
		&difference,
		&drift,
		&iterations,
		NULL,
		exception);
	EXCEPTION_THROW;
	const char *method;
	switch (matchMethod) {
	case FIFTYONE_DEGREES_HASH_MATCH_METHOD_PERFORMANCE:
		method = "PERFORMANCE";
		break;
	case FIFTYONE_DEGREES_HASH_MATCH_METHOD_COMBINED:
		method = "COMBINED";
		break;
	case FIFTYONE_DEGREES_HASH_MATCH_METHOD_PREDICTIVE:
		method = "PREDICTIVE";
		break;
	case FIFTYONE_DEGREES_HASH_MATCH_METHOD_NONE:
	default:
		method = "NONE";
		break;
	}
	const char *matchedUserAgent = ResultsHashGetMatchedUserAgent(
		results,
		0,
		exception);
	EXCEPTION_THROW;
	printf("   IsMobile:    %s\n",
		getPropertyValueAsString(results, "IsMobile"));
	printf("   Id:          %s\n", deviceId);
	printf("   Drift:       %d\n", drift);
	printf("   Difference:  %d\n", difference);
	printf("   Iterations:  %d\n", iterations);
	printf("   Method:      %s\n", method);
	printf("   Sub Strings: %s\n",
		matchedUserAgent == NULL ? "" : matchedUserAgent);
	return;
}

/**
 * Reports the status of the data file initialization.
 */
static void reportStatus(StatusCode status,
	const char* fileName) {
	const char *message = StatusGetMessage(status, fileName);
	printf("%s\n", message);
	Free((void*)message);
}

// Number of times each User-Agent is processed to time the detection.
#define TIMED_PASSES 1000

/**
 * Processes the User-Agents and prints the iterations and the time they took
 * with the properties the data set was created with.
 * @param manager holding the data set
 * @param propertyNames the required properties of the data set
 * @param userAgents to process
 * @param count number of User-Agents
 */
static void outputDetectionCost(
	ResourceManager *manager,
	const char *propertyNames,
	const char **userAgents,
	int count) {
	EXCEPTION_CREATE;
	int32_t iterations = 0;
	int pass, i;
	ResultsHash *results = ResultsHashCreate(manager, 0);
	TIMER_CREATE;
	TIMER_START;
	for (pass = 0; pass < TIMED_PASSES; pass++) {
		iterations = 0;
		for (i = 0; i < count; i++) {
			int32_t current;
			ResultsHashFromUserAgent(
				results,
				userAgents[i],
				strlen(userAgents[i]),
				exception);
			EXCEPTION_THROW;
			// Getting the metrics completes the match of every component.
			ResultsHashGetMatchMetrics(
				results,
				NULL,
				NULL,
				NULL,
				&current,
				NULL,
				exception);
			EXCEPTION_THROW;
			iterations += current;
		}
	}
	TIMER_END;
	ResultsHashFree(results);
	printf("   Properties:  %s\n", propertyNames);
	printf("   Iterations:  %d\n", iterations);
	printf("   Average ms per detection: %f\n",
		TIMER_ELAPSED / ((double)TIMED_PASSES * count));
}

/**
 * Shows that asking for fewer properties can reduce the time for detection, by
 * processing the same User-Agents with the properties the example used and
 * then with one property.
 * @param dataFilePath path to the data file
 * @param config to create the second data set with
 * @param manager holding the data set the example used
 * @param propertyNames the required properties of that data set
 * @param userAgents to process
 * @param count number of User-Agents
 */
static void compareRequiredProperties(
	const char *dataFilePath,
	ConfigHash *config,
	ResourceManager *manager,
	const char *propertyNames,
	const char **userAgents,
	int count) {
	EXCEPTION_CREATE
	ResourceManager fewerManager;
	PropertiesRequired fewer = PropertiesDefault;
	fewer.string = "IsMobile";

	printf("\nAsking for fewer properties can make detection faster, as only "
		"the components they belong to are matched.\n");
	outputDetectionCost(manager, propertyNames, userAgents, count);

	// The required properties are set when the data set is created, so a
	// second one is needed to change them.
	StatusCode status = HashInitManagerFromFile(
		&fewerManager,
		config,
		&fewer,
		dataFilePath,
		exception);
	if (status != SUCCESS) {
		reportStatus(status, dataFilePath);
		exitCode = 1;
		return;
	}
	outputDetectionCost(&fewerManager, fewer.string, userAgents, count);
	ResourceManagerFree(&fewerManager);
	printf("\n");
}

void fiftyoneDegreesHashMatchMetrics(
	const char *dataFilePath,
	ConfigHash *config) {
	EXCEPTION_CREATE
	ResourceManager manager;

	// Set the properties to be returned for each User-Agent.
	PropertiesRequired properties = PropertiesDefault;
	properties.string = "ScreenPixelsWidth,HardwareModel,IsMobile,BrowserName,"
		"Id,HardwareVendor";

	// Initialise the manager for device detection.
	StatusCode status = HashInitManagerFromFile(
		&manager,
		config,
		&properties,
		dataFilePath,
		exception);
	if (status != SUCCESS) {
		reportStatus(status, dataFilePath);
		exitCode = 1;
		fgetc(stdin);
		return;
	}

	// Create a results instance to store and process User-Agents.
	ResultsHash *results = ResultsHashCreate(&manager, 0);

	// User-Agent string of an iPhone mobile device.
	const char* mobileUserAgent = ("Mozilla/5.0 (iPhone; CPU iPhone OS 7_1 "
		"like Mac OS X) AppleWebKit/537.51.2 (KHTML, like Gecko) Version/7.0 "
		"Mobile/11D167 Safari/9537.53");

	// User-Agent string of Firefox Web browser version 41 on desktop.
	const char* desktopUserAgent = (
		"Mozilla/5.0 (Windows NT 6.3; WOW64; rv:41.0) "
		"Gecko/20100101 Firefox/41.0");

	// User-Agent string of a MediaHub device.
	const char* mediaHubUserAgent = (
		"Mozilla/5.0 (Linux; Android 4.4.2; X8 Quad Core "
		"Build/KOT49H) AppleWebKit/537.36 (KHTML, like Gecko) Version/4.0 "
		"Chrome/30.0.0.0 Safari/537.36");

	printf("Starting Match Metrics Example.\n");

	// Carries out a match for a mobile User-Agent.
	printf("\nMobile User-Agent: %s\n", mobileUserAgent);
	ResultsHashFromUserAgent(
		results,
		mobileUserAgent,
		strlen(mobileUserAgent),
		exception);
	EXCEPTION_THROW;
	outputMatchMetrics(results);

	// Carries out a match for a desktop User-Agent.
	printf("\nDesktop User-Agent: %s\n", desktopUserAgent);
	ResultsHashFromUserAgent(
		results,
		desktopUserAgent,
		strlen(desktopUserAgent),
		exception);
	EXCEPTION_THROW;
	outputMatchMetrics(results);

	// Carries out a match for a MediaHub User-Agent.
	printf("\nMedia hub User-Agent: %s\n", mediaHubUserAgent);
	ResultsHashFromUserAgent(
		results,
		mediaHubUserAgent,
		strlen(mediaHubUserAgent),
		exception);
	EXCEPTION_THROW;
	outputMatchMetrics(results);

	// Show the effect of the number of properties on the time taken.
	const char *userAgents[] = {
		mobileUserAgent, desktopUserAgent, mediaHubUserAgent };
	compareRequiredProperties(
		dataFilePath,
		config,
		&manager,
		properties.string,
		userAgents,
		(int)(sizeof(userAgents) / sizeof(userAgents[0])));

	// Say what the Enterprise data file adds, on a free data file.
	fiftyoneDegreesExampleOfferEnterpriseProperties(
		&manager,
		properties.string,
		FIFTYONE_DEGREES_EXAMPLE_FILE);

	// Ensure the results are freed to avoid memory leaks.
	ResultsHashFree(results);

	// Free the resources used by the manager.
	ResourceManagerFree(&manager);
}

/**
 * Implementation of function fiftyoneDegreesExampleRunPtr.
 */
void fiftyoneDegreesExampleCMatchMetricsRun(ExampleParameters *params) {
	// Call the actual function.
	fiftyoneDegreesHashMatchMetrics(
		params->dataFilePath,
		params->config);
}

#ifndef TEST

int main(int argc, char* argv[]) {
	StatusCode status = SUCCESS;
	ConfigHash config = HashDefaultConfig;
	char dataFilePath[FILE_MAX_PATH];
	if (argc > 1) {
		status = fiftyoneDegreesExampleCopyPath(
			argv[1],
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
	if (CollectionGetIsMemoryOnly()) {
		config = HashInMemoryConfig;
	}

	ExampleParameters params;
	params.dataFilePath = dataFilePath;
	params.config = &config;
	// Run the example
	fiftyoneDegreesExampleMemCheck(
		&params,
		fiftyoneDegreesExampleCMatchMetricsRun);

	// End with where to find out more.
	fiftyoneDegreesExampleFindOutMore(stdout, FIFTYONE_DEGREES_EXAMPLE_FILE);

	// Wait for a character to be pressed.
	fgetc(stdin);

	return exitCode;
}

#endif
