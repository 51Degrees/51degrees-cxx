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
 
#include "ExampleBase.hpp"

/**
 * This example's source file, which every link it prints names as its
 * utm_content.
 */
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-cpp-hash-stronglytyped.cpp"

using namespace FiftyoneDegrees::Examples::Hash;

/**
@example Hash/StronglyTyped.cpp
Strongly typed example of using 51Degrees device detection.

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/dd/CPP/Hash/StronglyTyped.cpp).

The example shows how to:

1. Specify the name of the data file, properties the data set should be
initialised with, and the configuration.
```
using namespace FiftyoneDegrees;

string dataFilePath = "51Degrees-LiteV4.1.hash";
string propertiesString = "ScreenPixelsWidth,HardwareModel,IsMobile,BrowserName";
Common::RequiredPropertiesConfig *properties =
	new Common::RequiredPropertiesConfig(&propertiesString);
DeviceDetection::Hash::ConfigHash *config =
	new DeviceDetection::Hash::ConfigHash();
```

2. Construct a new engine from the specified data file with the required
properties and the specified configuration.
```
using namespace FiftyoneDegrees;

DeviceDetection::Hash::EngineHash *engine =
	new DeviceDetection::Hash::EngineHash(
		dataFilePath,
		config,
		properties);
```

3. Create an evidence instance and add a single HTTP User-Agent string to be
processed.
```
using namespace FiftyoneDegrees;

DeviceDetection::EvidenceDeviceDetection *evidence =
	new DeviceDetection::EvidenceDeviceDetection();
evidence->operator[]("header.user-agent") = userAgent;
```

4. Process the evidence using the engine to retrieve the values associated
with the User-Agent for the selected properties.
```
using namespace FiftyoneDegrees;

DeviceDetection::Hash::ResultsHash *results = engine->process(evidence);
```

5. Extract the value of a property as a boolean from the results.
```
using namespace FiftyoneDegrees;

Common::Value<bool> value = results->getValueAsBool("IsMobile");
if (value.hasValue()) {
    bool isMobile = *value;
}
```

6. Release the memory used by the results and the evidence.
```
delete results;
delete evidence;
```

7. Finally release the memory used by the engine.
```
delete engine;
```
 */

namespace FiftyoneDegrees {
	namespace Examples {
		namespace Hash {
			/**
			 * Hash Strongly Typed Example
			 */
			class StronglyTyped : public ExampleBase {
			public:
				/**
				 * @copydoc ExampleBase::ExampleBase(string)
				 */
				StronglyTyped(
					string dataFilePath, 
					DeviceDetection::Hash::ConfigHash *config)
					: ExampleBase(dataFilePath, config, FIFTYONE_DEGREES_EXAMPLE_FILE)
				{};

				/**
				 * Prints a property only the Enterprise data file has, or
				 * that it needs the Enterprise data file when the data file in
				 * use does not have it.
				 */
				void printEnterpriseValue(
					DeviceDetection::Hash::ResultsHash *results,
					const char *name) {
					if (!hasProperty(name)) {
						cout << name << ": " <<
							FIFTYONE_DEGREES_EXAMPLE_NEEDS_ENTERPRISE << "\n";
						return;
					}
					Common::Value<string> value =
						results->getValueAsString(name);
					cout << name << ": " << (value.hasValue() ?
						value.getValue() :
						value.getNoValueMessage()) << "\n";
				}

				/**
				 * @copydoc ExampleBase::run
				 */
				void run() {
					// Each std::unique_ptr in this example frees what it holds
					// when it is reset or goes out of scope, including when an
					// exception is thrown. Results hold a reference to the
					// engine's data set, so they must always be freed.
					std::unique_ptr<DeviceDetection::Hash::ResultsHash> results;

					// Create an evidence instance to store and process User-Agents.
					std::unique_ptr<EvidenceDeviceDetection> evidence(
						new EvidenceDeviceDetection());

					cout << "Starting Strongly Typed Example.\n";

					// Carries out a match for a mobile User-Agent.
					cout << "\nMobile User-Agent: " <<
						mobileUserAgent << "\n";
					evidence->operator[]("header.user-agent")
						= mobileUserAgent;
					results.reset(engine->process(evidence.get()));
					if (*results->getValueAsBool("IsMobile")) {
						cout << "Mobile\n";
					}
					else {
						cout << "Non-Mobile\n";
					}
					printEnterpriseValue(results.get(), "HardwareVendor");

					// Carries out a match for a desktop User-Agent.
					cout << "\nDesktop User-Agent: " <<
						desktopUserAgent << "\n";
					evidence->operator[]("header.user-agent")
						= desktopUserAgent;
					results.reset(engine->process(evidence.get()));
					if (*results->getValueAsBool("IsMobile")) {
						cout << "Mobile\n";
					}
					else {
						cout << "Non-Mobile\n";
					}
					printEnterpriseValue(results.get(), "HardwareVendor");

					// Carries out a match for a MediaHub User-Agent.
					cout << "\nMediaHub User-Agent: " <<
						mediaHubUserAgent << "\n";
					evidence->operator[]("header.user-agent")
						= mediaHubUserAgent;
					results.reset(engine->process(evidence.get()));
					if (*results->getValueAsBool("IsMobile")) {
						cout << "Mobile\n";
					}
					else {
						cout << "Non-Mobile\n";
					}
					printEnterpriseValue(results.get(), "HardwareVendor");

					// On the free Lite data file, say what the Enterprise data
					// file adds and where to ask for a copy.
					offerEnterprise(
						"https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-cpp-hash-stronglytyped.cpp&utm_term=lite-data-file");
				}
			};
		}
	}
}

/**
 * Implementation of function fiftyoneDegreesExampleRunPtr.
 * Need to wrapped with 'extern "C"' as this will be called in C.
 */
extern "C" void fiftyoneDegreesExampleCPPStronglyTypedRun(
	ExampleParameters *params) {
	// Call the actual function.
	fiftyoneDegreesConfigHash configHash = fiftyoneDegreesHashDefaultConfig;
	DeviceDetection::Hash::ConfigHash* cppConfig = 
		new DeviceDetection::Hash::ConfigHash(&configHash);

	try {
		// The example, and the engine it holds, is freed when it goes out of
		// scope, including when an exception is thrown.
		StronglyTyped stronglyTyped(params->dataFilePath, cppConfig);
		stronglyTyped.run();
	}
	catch (const StatusCodeException &e) {
		ExampleBase::reportStatus(e.getCode(), params->dataFilePath);
		exit(1);
	}
}

#ifndef TEST

int main(int argc, char* argv[]) {
	fiftyoneDegreesStatusCode status = FIFTYONE_DEGREES_STATUS_SUCCESS;
	char dataFilePath[FIFTYONE_DEGREES_FILE_MAX_PATH];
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

	ExampleParameters params;
	params.dataFilePath = dataFilePath;
	// run the example
	fiftyoneDegreesExampleMemCheck(
		&params,
		fiftyoneDegreesExampleCPPStronglyTypedRun);

	// End with where to find out more.
	fiftyoneDegreesExampleFindOutMore(stdout, FIFTYONE_DEGREES_EXAMPLE_FILE);

	// Wait for a character to be pressed.
	fgetc(stdin);

	return 0;
}

#endif