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
@example IpIntelligence/ProcIpi.c
Command line example of using 51Degrees IP intelligence.

The example reads IP addresses from standard input, one on each line, and writes
the properties of each to standard output.

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/ipi/C/IpIntelligence/ProcIpi.c).

@include{doc} example-require-datafile-ipi.txt

@include{doc} example-how-to-run-ipi.txt
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../Base/ExampleBase.h"
#include "../../../../src/ipi/ipi.h"
#include "../../../../src/ipi/fiftyone.h"

/**
 * This example's source file, which every link it prints names as its
 * utm_content.
 */
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-c-ipintelligence-procipi.c"

#ifndef TEST // Only main uses these, and the tests leave it out.
static const char* dataDir = "data/ip-intelligence";

static const char* dataFileName = "51Degrees-LiteV41.ipi";
#endif

// Returned by main. Set to 1 when the data file cannot be used.
static int exitCode = 0;

static void buildString(
	fiftyoneDegreesResultsIpi* const results,
	StringBuilder* const builder,
	Exception *exception) {
	int i;
	const char* property;
	DataSetIpi* dataSet = (DataSetIpi*)results->b.dataSet;
	for (i = 0;
		i < (int)PropertiesGetRequiredPropertyCount(dataSet->b.b.available);
		i++) {
		property = STRING( // name is string
			PropertiesGetNameFromRequiredIndex(
				dataSet->b.b.available,
				i));
		if (i) {
			StringBuilderAddChar(builder, ';');
		}
		StringBuilderAddChars(builder, property, strlen(property));
		StringBuilderAddChar(builder, '=');
		StringBuilderAddChar(builder, '[');
		ResultsIpiAddValuesString(results, property, builder, ",", exception);
		EXCEPTION_THROW;
		StringBuilderAddChar(builder, ']');
	}
	StringBuilderComplete(builder);
}

/**
 * Reports the status of the data file initialization.
 * @param status code to be displayed
 * @param fileName to be used in any progress
 */
static void reportStatus(
	fiftyoneDegreesStatusCode status,
	const char* fileName) {
	const char* message = StatusGetMessage(status, fileName);
	printf("%s\n", message);
	Free((void*)message);
}

static int run(fiftyoneDegreesResourceManager *manager) {
	EXCEPTION_CREATE;
	char ipAddress[50], output[50000];
	int count = 0;
	ResultsIpi *results = ResultsIpiCreate(manager);
	while (fgets(ipAddress, sizeof(ipAddress), stdin) != 0) {
		// The line ending is not part of the address.
		ipAddress[strcspn(ipAddress, "\r\n")] = '\0';
		if (!strlen(ipAddress)) {
			continue;
		}
		StringBuilder builder = { output, sizeof(output), NULL, 0, 0, false };
		StringBuilderInit(&builder);

		// Set the results from the IP address provided from standard in.
		ResultsIpiFromIpAddressString(
			results,
			ipAddress,
			strlen(ipAddress),
			exception);
		EXCEPTION_THROW;

		// Print the values for all the required properties.
		buildString(results, &builder, exception);
		EXCEPTION_THROW;

		printf("%s\n", output);

		count++;
	}
	ResultsIpiFree(results);
	return count;
}

/**
 * On a free data file, says on standard error what the Enterprise data file
 * adds and where to ask for a copy.
 */
static void offerEnterprise(
	fiftyoneDegreesResourceManager *manager,
	const char *requiredProperties) {
	DataSetIpi *dataset = DataSetIpiGet(manager);
	fiftyoneDegreesExampleReportEnterpriseProperties(
		stderr,
		dataset,
		requiredProperties);
	if (fiftyoneDegreesExampleHasProperty(dataset, "IpRangeStart") ==
		false) {
		fprintf(stderr, "This example is using a free data file. The "
			"Enterprise data file adds the location, range and connection "
			"properties. Contact us for a copy at https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-c-ipintelligence-procipi.c&utm_term=free-data-file\n");
	}
	DataSetIpiRelease(dataset);
}

int fiftyoneDegreesProcIpiRun(
	const char *dataFilePath,
	const char *requiredProperties,
	fiftyoneDegreesConfigIpi *config) {
	EXCEPTION_CREATE;
	int count = 0;
	ResourceManager manager;
	PropertiesRequired properties = PropertiesDefault;
	properties.string = requiredProperties;
	StatusCode status = IpiInitManagerFromFile(
		&manager,
		config,
		&properties,
		dataFilePath,
		exception);
	if (status != SUCCESS) {
		reportStatus(status, dataFilePath);
		exitCode = 1;
	}
	else {
		EXCEPTION_THROW;
		count = run(&manager);

		// Standard output holds the processed addresses, so the note goes
		// to standard error.
		offerEnterprise(&manager, requiredProperties);

		ResourceManagerFree(&manager);
	}
	return count;
}

#ifndef TEST

/**
 * Only included if the example is being used from the console. Not included
 * when part of a test framework where the main method is not required.
 * @arg1 data file path
 * @arg2 required properties
 */
int main(int argc, char* argv[]) {
	char dataFilePath[FILE_MAX_PATH];
	StatusCode status = SUCCESS;
	ConfigIpi config = fiftyoneDegreesIpiInMemoryConfig;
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
	if (CollectionGetIsMemoryOnly()) {
		config = fiftyoneDegreesIpiInMemoryConfig;
	}

	// Capture input from standard in and display property value.
	fiftyoneDegreesProcIpiRun(
		dataFilePath,
		argc > 2 ? argv[2] : "IpRangeStart,IpRangeEnd,"
			"RegisteredCountry,AccuracyRadiusMin",
		& config);

	// Standard output holds the results, so where to find out more goes
	// to standard error.
	fiftyoneDegreesExampleFindOutMore(stderr, FIFTYONE_DEGREES_EXAMPLE_FILE);

		return exitCode;
}

#endif
