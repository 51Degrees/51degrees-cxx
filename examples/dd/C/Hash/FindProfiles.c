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
@example Hash/FindProfiles.c
Getting started example of using 51Degrees device detection.

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/dd/C/Hash/FindProfiles.c).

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

3. Iterate over all the profiles in the data set which match a specified
property value pair.
```
fiftyoneDegreesHashIterateProfilesForPropertyAndValue(
	manager,
	"IsMobile",
	"True",
	&isMobileTrue,
	count,
	exception);
```

4. Finally release the memory used by the data set resource.
```
fiftyoneDegreesResourceManagerFree(&manager);
```
*/
#include <stdio.h>

// Include ExmapleBase.h before others as it includes Windows 'crtdbg.h'
// which requires to be included before 'malloc.h'.
#include "ExampleBase.h"

/**
 * This example's source file, which every link it prints names as its
 * utm_content.
 */
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-c-hash-findprofiles.c"

#ifndef TEST // Only main uses these, and the tests leave it out.
static const char *dataDir = "data/device-detection";

static const char *dataFileName = "51Degrees-LiteV4.1.hash";
#endif

// Returned by main. Set to 1 when the data file cannot be used.
static int exitCode = 0;

/**
 * CHOOSE THE DEFAULT MEMORY CONFIGURATION BY UNCOMMENTING ONE OF THE FOLLOWING
 * MACROS.
 */

#define CONFIG fiftyoneDegreesHashInMemoryConfig
// #define CONFIG fiftyoneDegreesHashHighPerformanceConfig
// #define CONFIG fiftyoneDegreesHashLowMemoryConfig
// #define CONFIG fiftyoneDegreesHashBalancedConfig
// #define CONFIG fiftyoneDegreesHashBalancedTempConfig

static bool count(void *state, Item *item) {
	(void)item;
	(*(uint32_t*)state) += 1;
	return true;
}

void run(ResourceManager* manager) {
	EXCEPTION_CREATE;
	uint32_t isMobileTrue = 0;
	uint32_t isMobileFalse = 0;
	
	printf("Starting Find Profiles Example.\n\n");
	
	HashIterateProfilesForPropertyAndValue(
		manager,
		"IsMobile",
		"True",
		&isMobileTrue,
		count,
		exception);
	printf("There are '%d' mobile profiles in the data set.\n", isMobileTrue);

	HashIterateProfilesForPropertyAndValue(
		manager,
		"IsMobile",
		"False",
		&isMobileFalse,
		count,
		exception);
	printf("There are '%d' non-mobile profiles in the data set.\n", 
		isMobileFalse);
}

/**
 * Reports the status of the data file initialization.
 */
static void reportStatus(
	StatusCode status,
	const char* fileName) {
	const char *message = StatusGetMessage(status, fileName);
	printf("%s\n", message);
	Free((void*)message);
}

void fiftyoneDegreesHashFindProfiles(
	const char *dataFilePath, 
	ConfigHash config) {
	EXCEPTION_CREATE;
	ResourceManager manager;

	// Set the properties to be returned for each User-Agent.
	PropertiesRequired properties = PropertiesDefault;
	properties.string = "IsMobile,HardwareVendor";

	// Initialise the manager for device detection.
	StatusCode status = HashInitManagerFromFile(
		&manager,
		&config,
		&properties,
		dataFilePath,
		exception);
	if (status != SUCCESS) {
		reportStatus(status, dataFilePath);
		exitCode = 1;
		fgetc(stdin);
		return;
	}

	run(&manager);

	// Say what the Enterprise data file adds, on a free data file.
	fiftyoneDegreesExampleOfferEnterpriseProperties(
		&manager,
		properties.string,
		FIFTYONE_DEGREES_EXAMPLE_FILE);

	// Free the manager and related data structures.
	ResourceManagerFree(&manager);
}

/**
 * Implementation of function fiftyoneDegreesExampleRunPtr.
 */
void fiftyoneDegreesExampleCFindProfilesRun(ExampleParameters *params) {
	// Call the actual function.
	fiftyoneDegreesHashFindProfiles(
		params->dataFilePath,
		*params->config);
}

#ifndef TEST

int main(int argc, char* argv[]) {
	StatusCode status = SUCCESS;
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

	ConfigHash config = CONFIG;
	ExampleParameters params;
	params.dataFilePath = dataFilePath;
	params.config = &config;
	// Run the example
	fiftyoneDegreesExampleMemCheck(
		&params,
		fiftyoneDegreesExampleCFindProfilesRun);

	// End with where to find out more.
	fiftyoneDegreesExampleFindOutMore(stdout, FIFTYONE_DEGREES_EXAMPLE_FILE);

	// Wait for a character to be pressed.
	fgetc(stdin);

	return exitCode;
}

#endif