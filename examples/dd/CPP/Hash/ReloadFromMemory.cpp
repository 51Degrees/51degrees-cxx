/* *********************************************************************
 * This Original Work is copyright of 51 Degrees Mobile Experts Limited.
 * Copyright 2026 51 Degrees Mobile Experts Limited, Davidson House,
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

// Include ExmapleBase.h before others as it includes Windows 'crtdbg.h'
// which requires to be included before 'malloc.h'.
#include "../../C/Hash/ExampleBase.h" 
#include "ExampleBase.hpp"

/**
 * This example's source file, which every link it prints names as its
 * utm_content.
 */
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-cpp-hash-reloadfrommemory.cpp"

using namespace FiftyoneDegrees::Examples::Hash;

/**
@example Hash/ReloadFromMemory.cpp
Reload from file example of using 51Degrees device detection.

This example shows how to:

1. Only maintain a reference to a single EngineHash instance and use the
reference to process data.

2. Use the EngineHash->refreshData() function to reload the dataset from the
data file that has been read into a continuous memory space.

3. Retrieve a results instance from the engine and release it when done with
detecting current User-Agent.
	
4. Use the reload functionality in a single threaded environment.

5. Use the reload functionality in a multi threaded environment.

This example illustrates how to use a single reference to the engine to use
device detection and invoke the reload functionality instead of maintaining a
reference to the dataset directly.

The EngineHash->refreshData() function requires an existing resource with
initialized dataset. Function reloads the dataset from the provided pointer to
the continuous memory space containing the data file. New dataset is created
with the same parameters as the original dataset.
	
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
until the reload is complete. The reload itself takes less than half a
second even for Enterprise dataset. For more information see:
https://51degrees.com/documentation/_product_summaries__benchmarks.html?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-cpp-hash-reloadfrommemory.cpp&utm_term=header
*/

namespace FiftyoneDegrees {
	namespace Examples {
		namespace Hash {
			/**
			 * Hash Reload From Memory Example.
			 */
			class ReloadFromMemory : public ExampleBase {
			public:
				/**
				 * @copydoc ExampleBase::ExampleBase(byte*, long, DeviceDetection::Hash::ConfigHash*)
				 * @param userAgentFilePath path to the YAML evidence file
				 * containing the User-Agents to process
				 */
				ReloadFromMemory(
					byte* data,
					long length,
					string userAgentFilePath,
					DeviceDetection::Hash::ConfigHash *config)
					: ExampleBase(data, length, config) {
					this->data = data;
					this->length = length;
					this->userAgentFilePath = userAgentFilePath;
				};

				/**
				 * @copydoc ExampleBase::run
				 */
				void run() {
					int numberOfReloads = 0;
					int numberOfReloadFails = 0;
					ExampleBase::SharedState state(
						engine.get(),
						userAgentFilePath);

					if (fiftyoneDegreesThreadingGetIsThreadSafe()) {
						printf("** Multi Threaded Reload Example **\r\n");
						state.startThreads();
						// Reload before looking at the count, so there is
						// always at least one reload, even if the threads
						// finish first.
						do {
							try {
								engine->refreshData(data, length);
								numberOfReloads++;
							}
							catch (StatusCodeException&) {
								numberOfReloadFails++;
							}
#ifdef _MSC_VER
							Sleep(2000); // milliseconds
#else
							usleep(20000000); // microseconds
#endif
						} while (state.threadsFinished < THREAD_COUNT);
						state.joinThreads();
					}
					else {
						printf("** Single Threaded Reload Example **\r\n");
						state.processUserAgentsSingle();
						try {
							engine->refreshData(data, length);
							numberOfReloads++;
						}
						catch (StatusCodeException&) {
							numberOfReloadFails++;
						}
						state.processUserAgentsSingle();
					}

					// Report the number of reloads.
					printf("Reloaded '%i' times.\r\n", numberOfReloads);
					printf("Failed to reload '%i' times.\r\n", numberOfReloadFails);

					// On the free Lite data file, say what the Enterprise data
					// file adds and where to ask for a copy.
					reportEnterpriseProperties();
					offerEnterprise(
						"https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-cpp-hash-reloadfrommemory.cpp&utm_term=lite-data-file");
					printf("Program execution complete. Press Return to exit.");
				}

			private:
				string userAgentFilePath;
				byte *data;
				long length;
			};
		}
	}
}

/**
 * Implementation of function fiftyoneDegreesExampleRunPtr.
 * Need to wrapped with 'extern "C"' as this will be called in C.
 */
extern "C" void fiftyoneDegreesExampleCPPReloadFromMemoryRun(ExampleParameters *params) {
	// Read the data file into memory for the initialise and reload operations.
	fiftyoneDegreesMemoryReader reader;
	fiftyoneDegreesStatusCode status = fiftyoneDegreesFileReadToByteArray(
		params->dataFilePath, &reader);
	if (status != FIFTYONE_DEGREES_STATUS_SUCCESS) {
		ExampleBase::reportStatus(status, params->dataFilePath);
		exit(1);
	}

	// Call the actual function.
	DeviceDetection::Hash::ConfigHash *cppConfig = new DeviceDetection::Hash::ConfigHash();
	cppConfig->setConcurrency(THREAD_COUNT);
	try {
		// The example, and the engine it holds, is freed when it goes out of
		// scope, including when an exception is thrown.
		ReloadFromMemory reloadFromMemory(
			reader.startByte,
			reader.length,
			params->evidenceFilePath,
			cppConfig);
		reloadFromMemory.run();
	}
	catch (const StatusCodeException &e) {
		// The engine only has the memory, so the file name is added here.
		ExampleBase::reportStatus(e.getCode(), params->dataFilePath);
		exit(1);
	}
	// Free the memory for the test.
	fiftyoneDegreesFree(reader.startByte);
}

#ifndef TEST

/**
 * Main entry point.
 */
int main(int argc, char* argv[]) {
	fiftyoneDegreesStatusCode status = FIFTYONE_DEGREES_STATUS_SUCCESS;
	char dataFilePath[FIFTYONE_DEGREES_FILE_MAX_PATH];
	char userAgentFilePath[FIFTYONE_DEGREES_FILE_MAX_PATH];
	if (argc > 1) {
		status = fiftyoneDegreesExampleCopyPath(
			argv[1],
			dataFilePath,
			sizeof(dataFilePath));
	}
	else {
		status = ExampleBase::getFilePath(
			dataDir,
			dataFileName,
			dataFilePath,
			sizeof(dataFilePath));
	}
	if (status != FIFTYONE_DEGREES_STATUS_SUCCESS) {
		ExampleBase::reportStatus(status, dataFileName);
		fgetc(stdin);
		return 1;
	}

	if (argc > 2) {
		status = fiftyoneDegreesExampleCopyPath(
			argv[2],
			userAgentFilePath,
			sizeof(userAgentFilePath));
	}
	else {
		status = ExampleBase::getFilePath(
			dataDir,
			userAgentFileName,
			userAgentFilePath,
			sizeof(userAgentFilePath));
	}
	if (status != FIFTYONE_DEGREES_STATUS_SUCCESS) {
		ExampleBase::reportStatus(status, userAgentFileName);
		fgetc(stdin);
		return 1;
	}

	ExampleParameters params;
	params.dataFilePath = dataFilePath;
	params.evidenceFilePath = userAgentFilePath;
	// run the example
	fiftyoneDegreesExampleMemCheck(
		&params,
		fiftyoneDegreesExampleCPPReloadFromMemoryRun);

	// End with where to find out more.
	fiftyoneDegreesExampleFindOutMore(stdout, FIFTYONE_DEGREES_EXAMPLE_FILE);

	// Wait for a character to be pressed.
	fgetc(stdin);

	return 0;
}

#endif
