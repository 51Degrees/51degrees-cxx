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

#ifndef FIFTYONE_DEGREES_EXAMPLE_BASE_C_INCLUDED
#define FIFTYONE_DEGREES_EXAMPLE_BASE_C_INCLUDED

// Windows 'crtdbg.h' needs to be included before 'malloc.h'
#if defined(_DEBUG) && defined(_MSC_VER)
#define _CRTDBG_MAP_ALLOC
#include <stdlib.h>
#include <crtdbg.h>
#endif
#include "../../../../src/dd/hash/fiftyone.h"

/*
 * The return type of a thread routine, and the value it returns, so that a
 * routine has the type THREAD_CREATE takes and is passed without a cast. On
 * Windows that includes the calling convention CreateThread uses.
 */
#ifdef _MSC_VER
#define EXAMPLE_THREAD_RESULT DWORD WINAPI
#define EXAMPLE_THREAD_DONE 0
#else
#define EXAMPLE_THREAD_RESULT void*
#define EXAMPLE_THREAD_DONE NULL
#endif

#ifdef _MSC_VER
#define TIMER_CREATE double start, end
#define TIMER_START start = GetTickCount()
#define TIMER_END end = GetTickCount()
#define TIMER_ELAPSED (end == start ? 1 : end - start)
#else
#define TIMER_CREATE struct timespec start, end
#define TIMER_START clock_gettime(CLOCK_MONOTONIC, &start)
#define	TIMER_END clock_gettime(CLOCK_MONOTONIC, &end)
#define TIMER_ELAPSED (((end.tv_sec - start.tv_sec) + \
(end.tv_nsec - start.tv_nsec) / 1.0e9) * 1000.0)
#endif

/**
 * When used with the tests and configurations other than DEBUG and RELEASE the
 * example might be compiled differently to the underlying library where
 * NO_THREADING and MEMORY_ONLY might have been used. This check is needed to
 * ensure that the macro will not fail if there is no release method in the 
 * library that created the item being released.
 */
#define EXAMPLE_COLLECTION_RELEASE(c,i) \
if (c->release != NULL) {\
    FIFTYONE_DEGREES_COLLECTION_RELEASE(c, &i);\
}

/*
* Structure that contains the parameters that might be required by an example.
*/
typedef struct fiftyoneDegrees_example_parameters_t{
    char *dataFilePath; /**< Path to a data file */
    char *evidenceFilePath; /**< Path to a evidence file */
    char *outputFilePath; /**< Path to an output file */
    char *propertiesString; /**< Required properties string */
    fiftyoneDegreesConfigHash *config; /**< Hash Configuration */
    uint16_t numberOfThreads; /**< Concurrent threads */
    int iterations; /**< Count of evidence per thread */
    FILE* output; /**< Output target for the example */
    FILE* resultsOutput; /**< Output target for any results. Null if not required */
} fiftyoneDegreesExampleParameters;

typedef fiftyoneDegreesExampleParameters ExampleParameters;

/**
 * Function pointer for generic function to be implemented by each example.
 * @param param1 example parameters
 */
typedef void (*fiftyoneDegreesExampleRunPtr)(
    fiftyoneDegreesExampleParameters *);

/**
 * Gets the common name of the configuration as a string.
 * @param config configuration
 */
EXTERNAL const char* fiftyoneDegreesExampleGetConfigName(
    fiftyoneDegreesConfigHash config);

/**
 * Function that perform memory check on example function to run. This function
 * will exit if the memory check found a leak.
 * @param parameters example parameters
 * @param run function pointer to example function to perform memory check on.
 */
EXTERNAL void fiftyoneDegreesExampleMemCheck(
    fiftyoneDegreesExampleParameters *parameters,
    fiftyoneDegreesExampleRunPtr run);

/**
 * Reports the tier, date, and location of a data file, and warns when it is
 * more than 28 days old.
 * @param output stream to print to, which is standard error for an example
 * whose results go to standard output
 * @param dataTier tier of the data file, such as Lite
 * @param date the data file was published
 * @param location path of the data file, or NULL or an empty string when the
 * data set was created from memory
 * @param example the example's own source file, which the link to the contact
 * page carries as its utm_content, or NULL to leave the link out
 */
EXTERNAL void fiftyoneDegreesExampleReportDataFile(
    FILE *output,
    const char *dataTier,
    fiftyoneDegreesDate date,
    const char *location,
    const char *example);

/**
 * Reports the data file in use, and warns when it is old. On a free data
 * file, says what the Enterprise data file adds and where to ask for a copy.
 * @param dataset pointer to the dataset structure
 * @param example the example's own source file, which every link it
 * prints carries as its utm_content
 */
EXTERNAL void fiftyoneDegreesExampleCheckDataFile(
    fiftyoneDegreesDataSetHash *dataset,
    const char *example);

/**
 * Shown in place of a value for a property that the data file in use does
 * not have. Every property the examples ask for is in the Enterprise data
 * file.
 */
#define FIFTYONE_DEGREES_EXAMPLE_NEEDS_ENTERPRISE \
    "needs the Enterprise data file"

/**
 * Properties only the Enterprise data file holds. An example that names no
 * properties asks for all of them, and these are the ones it says a free
 * data file lacks.
 */
#define FIFTYONE_DEGREES_EXAMPLE_ENTERPRISE_PROPERTIES \
    "HardwareVendor,HardwareName,DeviceType"

/**
 * Says of each property the example asks for that the data file does not
 * have that it needs the Enterprise data file, one line each. An empty list
 * stands for #FIFTYONE_DEGREES_EXAMPLE_ENTERPRISE_PROPERTIES.
 * @param output stream to print to, which is standard error for an example
 * whose results go to standard output
 * @param dataset pointer to the dataset structure
 * @param propertyNames the properties the example asks for, separated by
 * commas
 */
EXTERNAL void fiftyoneDegreesExampleReportEnterpriseProperties(
    FILE *output,
    fiftyoneDegreesDataSetHash *dataset,
    const char *propertyNames);

/**
 * Says which of the properties the example asks for need the Enterprise data
 * file, as #fiftyoneDegreesExampleReportEnterpriseProperties does, then
 * reports the data file as #fiftyoneDegreesExampleOfferEnterprise does.
 * @param manager resource manager that holds a Device Detection dataset
 * @param propertyNames the properties the example asks for, separated by
 * commas
 * @param example the example's own source file, which every link it
 * prints carries as its utm_content
 */
EXTERNAL void fiftyoneDegreesExampleOfferEnterpriseProperties(
    fiftyoneDegreesResourceManager *manager,
    const char *propertyNames,
    const char *example);

/**
 * True when the data file has the property. The free data files leave out
 * the properties only the Enterprise data file has. The data file's own list
 * is read, so the answer does not depend on the required properties.
 * @param dataset pointer to the dataset structure
 * @param propertyName name of the property as the data file writes it
 * @return true when the data file has the property
 */
EXTERNAL bool fiftyoneDegreesExampleHasProperty(
    fiftyoneDegreesDataSetHash *dataset,
    const char *propertyName);

/**
 * Prints "   <property>: <value>" for a property, or that it needs the
 * Enterprise data file when the data file in use does not have the
 * property. The property must be one of the required properties.
 * @param results results of a match
 * @param propertyName name of the property as the data file writes it
 */
EXTERNAL void fiftyoneDegreesExampleOutputEnterpriseValue(
    fiftyoneDegreesResultsHash *results,
    const char *propertyName);

/**
 * Reports the data file the resource manager holds, as
 * #fiftyoneDegreesExampleCheckDataFile does, for an example that has no
 * dataset of its own to give. On a free data file this says what the
 * Enterprise data file adds and links to the contact page.
 * @param manager resource manager that holds a Device Detection dataset
 * @param example the example's own source file, which every link it
 * prints carries as its utm_content
 */
EXTERNAL void fiftyoneDegreesExampleOfferEnterprise(
    fiftyoneDegreesResourceManager *manager,
    const char *example);

/**
 * Prints the "Find out more" section that every example ends with, which
 * links to the Device Detection pages and to this repository.
 * @param output stream to print to, which is standard error for an example
 * whose results go to standard output
 * @param example the example's own source file, which every link it
 * prints carries as its utm_content
 */
EXTERNAL void fiftyoneDegreesExampleFindOutMore(
    FILE *output,
    const char *example);

/**
 * Finds a file in the data folder as fiftyoneDegreesFileGetPath does. When
 * the file is missing and the data repository has a link to it, runs the
 * data repository's download script for that file, and looks again if the
 * script succeeds.
 * @param dataFolderName name of the folder, such as data/device-detection
 * @param fileName name of the file to find
 * @param destination memory to write the path of the file to
 * @param size of the destination in bytes
 * @return the status of the last search
 */
EXTERNAL fiftyoneDegreesStatusCode fiftyoneDegreesExampleGetFilePath(
    const char *dataFolderName,
    const char *fileName,
    char *destination,
    size_t size);

/**
 * Copies a path, such as a command line argument, to the destination. A path
 * too long for the destination is not copied, and a message saying so is
 * written to standard error.
 * @param source path to copy
 * @param destination memory to copy the path to
 * @param size of the destination in bytes
 * @return SUCCESS, or FILE_PATH_TOO_LONG when the path does not fit
 */
EXTERNAL fiftyoneDegreesStatusCode fiftyoneDegreesExampleCopyPath(
    const char *source,
    char *destination,
    size_t size);

/**
 * Opens a text file for writing, replacing any file already there.
 * @param fileName path of the file to open
 * @return the open file, or NULL when it could not be opened
 */
EXTERNAL FILE* fiftyoneDegreesExampleFileOpenWrite(const char *fileName);

/**
 * Reads a YAML evidence file, such as "20000 Evidence Records.yml", and calls
 * the callback with the User-Agent of each record that has one. The
 * User-Agent is the value of the record's header.user-agent key.
 * @param fileName path of the evidence file
 * @param buffer memory the User-Agent is copied to before each call. A
 * longer User-Agent is cut to fit.
 * @param length of the buffer in bytes
 * @param state pointer passed to the callback
 * @param callback called with the User-Agent and the state
 */
EXTERNAL void fiftyoneDegreesExampleUserAgentsIterate(
    const char *fileName,
    char *buffer,
    int length,
    void *state,
    void(*callback)(const char*, void*));

/**
 * Reads the first records of a YAML evidence file as
 * #fiftyoneDegreesExampleUserAgentsIterate does.
 * @param fileName path of the evidence file
 * @param buffer memory the User-Agent is copied to before each call. A
 * longer User-Agent is cut to fit.
 * @param length of the buffer in bytes
 * @param limit number of records to read, or -1 to read them all
 * @param state pointer passed to the callback
 * @param callback called with the User-Agent and the state
 */
EXTERNAL void fiftyoneDegreesExampleUserAgentsIterateWithLimit(
    const char *fileName,
    char *buffer,
    int length,
    int limit,
    void *state,
    void(*callback)(const char*, void*));

#endif
