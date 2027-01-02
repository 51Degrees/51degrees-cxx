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
@example IpIntelligence/GettingStarted.c
Getting started example of using 51Degrees IP intelligence.

The example shows how to use 51Degrees on-premise IP intelligence to
determine the country of a given IP address.

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/ipi/C/IpIntelligence/GettingStarted.c).

@include{doc} example-require-datafile-ipi.txt

@include{doc} example-how-to-run-ipi.txt

In detail, the example shows how to

1. Specify the name of the data file and properties the data set should be
initialised with.
```
const char* fileName = argv[1];
fiftyoneDegreesPropertiesRequired properties =
	fiftyoneDegreesPropertiesDefault;
properties.string = "IpRangeStart,IpRangeEnd,RegisteredCountry,AccuracyRadiusMin";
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
fiftyoneDegreesResultsIpi *results =
	fiftyoneDegreesResultsIpiCreate(
		&manager);
```

4. Process a single IP address string to retrieve the values associated
with the IP address for the selected properties.
```
fiftyoneDegreesResultsIpiFromIpAddressString(
	results,
	ipv4Address,
	strlen(ipv4Address),
	exception);
```

An IP address can also be given as evidence, which is how an address that
comes with a web request is given. Each item of evidence has a key, made of a
prefix and a name, such as `query.client-ip` for an address being asked about,
or `server.client-ip` for the address a request came from. When both are given
the query one is used. The evidence holds pointers to the strings, so they must
last until it is freed.
```
fiftyoneDegreesEvidenceKeyValuePairArray *evidence =
	fiftyoneDegreesEvidenceCreate(1);
fiftyoneDegreesEvidenceAddString(
	evidence,
	FIFTYONE_DEGREES_EVIDENCE_QUERY,
	"client-ip",
	ipv4Address);
fiftyoneDegreesResultsIpiFromEvidence(
	results,
	evidence,
	exception);
fiftyoneDegreesEvidenceFree(evidence);
```

5. Extract the value of a property as a string from the results.
```
fiftyoneDegreesResultsIpiGetValuesString(
	results,
	propertyName,
	valueBuffer,
	sizeof(valueBuffer),
	"|",
	exception);
```

6. Release the memory used by the results.
```
fiftyoneDegreesResultsIpiFree(results);
```

7. Finally release the memory used by the data set resource.
```
fiftyoneDegreesResourceManagerFree(&manager);
```

Expected output with the free data file:
```
...
Ipv4 Address: 185.28.167.77

- IpRangeStart: needs the Enterprise data file
- IpRangeEnd: needs the Enterprise data file
- AccuracyRadiusMin: needs the Enterprise data file
- RegisteredCountry: "GB":1
- RegisteredName: "CUSTOMERS-Subnet9":1
- Longitude: needs the Enterprise data file
- Latitude: needs the Enterprise data file
- Areas: needs the Enterprise data file

(Results using ResultsIpiGetValuesCollection):
- [RegisteredCountry] (string) <x1> GB
- [RegisteredName] (string) <x1> CUSTOMERS-Subnet9

...

Evidence: query.client-ip = 185.28.167.77

- IpRangeStart: needs the Enterprise data file
- IpRangeEnd: needs the Enterprise data file
- AccuracyRadiusMin: needs the Enterprise data file
- RegisteredCountry: "GB":1
- RegisteredName: "CUSTOMERS-Subnet9":1
- Longitude: needs the Enterprise data file
- Latitude: needs the Enterprise data file
- Areas: needs the Enterprise data file
...
```

*/

#ifdef _DEBUG
#ifdef _MSC_VER
#define _CRTDBG_MAP_ALLOC
#include <stdlib.h>
#include <crtdbg.h>
#endif
#endif

#include <stdio.h>
#include <stdlib.h>
#include "../../Base/ExampleBase.h"
#include "../../../../src/ipi/ipi.h"
#include "../../../../src/ipi/fiftyone.h"
#include "../../../../src/ipi/ipi_weighted_results.h"

/**
 * This example's source file, which every link it prints names as its
 * utm_content.
 */
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-c-ipintelligence-gettingstarted.c"

#ifndef TEST // Only main uses these, and the tests leave it out.
static const char* dataDir = "data/ip-intelligence";

static const char* dataFileName = "51Degrees-LiteV41.ipi";
#endif

// Returned by main. Set to 1 when the data file cannot be used.
static int exitCode = 0;

static char valueBuffer[4096] = "";

static const char* getPropertyValueAsString(
	ResultsIpi* results,
	const char* propertyName) {
	EXCEPTION_CREATE;
	ResultsIpiGetValuesString(
		results,
		propertyName,
		valueBuffer,
		sizeof(valueBuffer),
		"|",
		exception);
	EXCEPTION_THROW;
	return valueBuffer;
}

/**
 * Reports the status of the data file initialization.
 */
static void reportStatus(StatusCode status,
	const char* fileName) {
	const char* message = StatusGetMessage(status, fileName);
	printf("%s\n", message);
	Free((void*)message);
}

/**
 * Prints a property, or that it needs the Enterprise data file when the
 * data file in use does not have it. The free data files have only some of
 * the properties.
 */
static void printPropertyValue(ResultsIpi *results, const char *name) {
	if (fiftyoneDegreesExampleHasProperty(
		(DataSetIpi*)results->b.dataSet,
		name)) {
		printf("- %s: %s\n", name, getPropertyValueAsString(results, name));
	}
	else {
		printf("- %s: %s\n", name, FIFTYONE_DEGREES_EXAMPLE_NEEDS_ENTERPRISE);
	}
}

static void printPropertyValueFromResults(ResultsIpi *results) {
	if (results != NULL && results->count > 0) {
		printPropertyValue(results, "IpRangeStart");
		printPropertyValue(results, "IpRangeEnd");
		printPropertyValue(results, "AccuracyRadiusMin");
		printPropertyValue(results, "RegisteredCountry");
		printPropertyValue(results, "RegisteredName");
		printPropertyValue(results, "Longitude");
		printPropertyValue(results, "Latitude");
		printPropertyValue(results, "Areas");
		// printf("- Mcc: %s\n", getPropertyValueAsString(results, "Mcc"));
	}
	else {
		printf("No results.");
	}
}

static void printPropertyValueFromResults2(ResultsIpi *results) {
	printf("\n(Results using ResultsIpiGetValuesCollection):\n");
	if (results != NULL && results->count > 0) {
		EXCEPTION_CREATE;
		fiftyoneDegreesWeightedValuesCollection collection =
			fiftyoneDegreesResultsIpiGetValuesCollection(
				results,
				NULL,
				0,
				NULL,
				exception);
		if (EXCEPTION_OKAY) {
			const DataSetIpi * const dataSet = (DataSetIpi*)results->b.dataSet;
			for (uint32_t i = 0, n = collection.itemsCount; i < n; i++) {
				const fiftyoneDegreesWeightedValueHeader * const nextHeader =
					collection.items[i];
				const int requiredPropertyIndex =
					nextHeader->requiredPropertyIndex;
				const String * const propNameRaw =
					PropertiesGetNameFromRequiredIndex(
						dataSet->b.b.available,
						requiredPropertyIndex);
				const char * const propName = &propNameRaw->value;
				const double weight =
					(double)nextHeader->rawWeighting /
					(double)FIFTYONE_DEGREES_WEIGHTED_ITEM_MAX_WEIGHT;
				switch (nextHeader->valueType) {
					case FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER: {
						printf("- [%s] (int) <x%g> %d\n",
							propName,
							weight,
							((const fiftyoneDegreesWeightedInt*)nextHeader)
							->value);
						break;
					}
					case FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DOUBLE: {
						printf("- [%s] (double) <x%g> %g\n",
							propName,
							weight,
							((const fiftyoneDegreesWeightedDouble*)nextHeader)
							->value);
						break;
					}
					case FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_BOOLEAN: {
						printf("- [%s] (bool) <x%g> %d\n",
							propName,
							weight,
							((const fiftyoneDegreesWeightedBool*)nextHeader)
							->value);
						break;
					}
					case FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_BYTE: {
						printf("- [%s] (byte) <x%g> %d\n",
							propName,
							weight,
							((const fiftyoneDegreesWeightedByte*)nextHeader)
							->value);
						break;
					}
					case FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING:
					default: {
						printf("- [%s] (string) <x%g> %s\n",
							propName,
							weight,
							((const fiftyoneDegreesWeightedString*)nextHeader)
							->value);
						break;
					}
				}
			}
			fiftyoneDegreesWeightedValuesCollectionRelease(&collection);
		}
	}
	else {
		printf("No results.");
	}
}

/**
 * Carries out a match for an IP address given as evidence, rather than
 * straight to the lookup, and prints the results.
 * @param results instance to populate
 * @param ipAddress to add to the evidence
 */
static void matchEvidence(ResultsIpi *results, const char *ipAddress) {
	EXCEPTION_CREATE;

	// Create evidence with room for one item, and add the address to it. The
	// prefix and the name make the key query.client-ip.
	EvidenceKeyValuePairArray *evidence = EvidenceCreate(1);
	if (evidence == NULL) {
		printf("There was not enough memory for the evidence.\n");
		return;
	}
	fiftyoneDegreesEvidenceAddString(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_QUERY,
		"client-ip",
		ipAddress);

	printf("\nEvidence: query.client-ip = %s\n\n", ipAddress);
	ResultsIpiFromEvidence(results, evidence, exception);
	if (EXCEPTION_FAILED) {
		printf("%s\n", ExceptionGetMessage(exception));
	}
	printPropertyValueFromResults(results);

	// The results do not use the evidence once they are populated.
	EvidenceFree(evidence);
}

void fiftyoneDegreesIpiGettingStarted(
	const char* dataFilePath,
	ConfigIpi* config) {
	ResourceManager manager;
	EXCEPTION_CREATE;

	// Set the properties to be returned for each ip
	PropertiesRequired properties = PropertiesDefault;
	properties.string = "IpRangeStart,IpRangeEnd,AccuracyRadiusMin,RegisteredCountry,RegisteredName,Longitude,Latitude,Areas";

	StatusCode status = IpiInitManagerFromFile(
		&manager,
		config,
		&properties,
		dataFilePath,
		exception);
	if (status != SUCCESS) {
		reportStatus(status, dataFilePath);
		exitCode = 1;
#ifndef TEST
		fgetc(stdin);
#endif
		return;
	}
	EXCEPTION_THROW;

	// Create a results instance to store and process ip
	ResultsIpi* results = ResultsIpiCreate(&manager);

	// an ipv4 address string
	const char* ipv4Address = "185.28.167.77";

	// an ipv6 address string
	const char* ipv6Address = "fdaa:bbcc:ddee:0:995f:d63a:f2a1:f189";

	printf("Starting Getting Started Example.\n");

	// Carries out a match for the ipv4 address
	printf("\nIpv4 Address: %s\n\n", ipv4Address);
	ResultsIpiFromIpAddressString(
		results,
		ipv4Address,
		strlen(ipv4Address),
		exception);
	if (EXCEPTION_FAILED) {
		printf("%s\n", ExceptionGetMessage(exception));
	}
	printPropertyValueFromResults(results);
	printPropertyValueFromResults2(results);

	// Carries out a match for the ipv6 address
	printf("\nIpv6 Address: %s\n\n", ipv6Address);
	ResultsIpiFromIpAddressString(
		results,
		ipv6Address,
		strlen(ipv6Address),
		exception);
	if (EXCEPTION_FAILED) {
		printf("%s\n", ExceptionGetMessage(exception));
	}
	printPropertyValueFromResults(results);
	printPropertyValueFromResults2(results);

	// Carries out the match for the ipv4 address again, this time giving it as
	// evidence, which finds the same values
	matchEvidence(results, ipv4Address);

	// Report the data file, and on a free one what the Enterprise data file
	// adds and where to ask for a copy.
	printf("\n");
	fiftyoneDegreesExampleCheckDataFile((DataSetIpi*)results->b.dataSet, FIFTYONE_DEGREES_EXAMPLE_FILE);

	// Ensure the results are freed to avoid memory leaks.
	ResultsIpiFree(results);

	// Free the resources used by the manager
	ResourceManagerFree(&manager);
}

#ifndef TEST

int main(int argc, char* argv[]) {
	StatusCode status = SUCCESS;
	// ConfigIpi config = IpiDefaultConfig;
	ConfigIpi config = IpiInMemoryConfig;
	// ConfigIpi config = IpiHighPerformanceConfig;
	// ConfigIpi config = IpiLowMemoryConfig;
	// ConfigIpi config = IpiBalancedConfig;
	char dataFilePath[FILE_MAX_PATH];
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


	fiftyoneDegreesIpiGettingStarted(
		dataFilePath,
		&config);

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