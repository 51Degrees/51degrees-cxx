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
 
// Include ExmapleBase.h before others as it includes Windows 'crtdbg.h'
// which requires to be included before 'malloc.h'.
#include "../../C/Hash/ExampleBase.h"
#include "ExampleBase.hpp"
#include <chrono>

/**
 * This example's source file, which every link it prints names as its
 * utm_content.
 */
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-cpp-hash-matchmetrics.cpp"

using namespace FiftyoneDegrees::Examples::Hash;

/**
@example Hash/MatchMetrics.cpp
Getting started example of using 51Degrees device detection.

The example also shows that asking for fewer properties can make detection
faster. Each property belongs to a component, such as the hardware or the
browser, and only the components of the required properties are matched. So when
the properties asked for all belong to one component the detection needs fewer
iterations, and less time, than when they belong to several.

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/dd/CPP/Hash/MatchMetrics.cpp).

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

5. Obtain the drift, which is the largest number of characters a matched
substring of a result was from where it was expected to be found, added up
over the results, one for each component. The maximum drift to allow when
finding a match can be set through the configuration structure.
```
int drift = results->getDrift();
```

6. Obtain the difference, which is the total difference in hash code values
between the matched substrings and the actual substrings. The maximum
difference to allow when finding a match can be set through the configuration
structure.
```
int difference = results->getDifference();
```

7. Obtain the iterations, which are the number of iterations required to get
the device offset in the devices collection in the graph of nodes. This is
indicative of the time taken to fetch the result.
```
int iterations = results->getIterations();
```

8. Obtain the method, which is the highest method any result used and
provides information about the algorithm that was used to perform detection
for a particular User-Agent. For more information on what each method means
please see:
<a href="https://51degrees.com/documentation/_device_detection__hash.html?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-cpp-hash-matchmetrics.cpp&utm_term=header">
How device detection works</a>.
```
int method = results->getMethod();
```

9. Obtain the matched User-Agent of the first result, which holds the matched
substrings of the User-Agent separated with underscores.
```
string matchedUserAgent = results->getUserAgent(0);
```

10. Release the memory used by the results and the evidence.
```
delete results;
delete evidence;
```

11. Finally release the memory used by the engine.
```
delete engine;
```
*/

namespace FiftyoneDegrees {
	namespace Examples {
		namespace Hash {
			/**
			 * Match Metrics Hash Example.
			 */
			class MatchMetrics : public ExampleBase {
			public:
				/**
				 * @copydoc ExampleBase::ExampleBase(string)
				 */
				MatchMetrics(string dataFilePath, DeviceDetection::Hash::ConfigHash *config)
					: ExampleBase(dataFilePath, config, FIFTYONE_DEGREES_EXAMPLE_FILE)
				{};

				const char* getMethodString(int method) {
					switch (method) {
					case FIFTYONE_DEGREES_HASH_MATCH_METHOD_PERFORMANCE:
						return "PERFORMANCE";
					case FIFTYONE_DEGREES_HASH_MATCH_METHOD_COMBINED:
						return "COMBINED";
					case FIFTYONE_DEGREES_HASH_MATCH_METHOD_PREDICTIVE:
						return "PREDICTIVE";
					case FIFTYONE_DEGREES_HASH_MATCH_METHOD_NONE:
					default:
						return "NONE";
					}
				}

				/**
				 * Processes the example User-Agents and prints the iterations
				 * and the time they took with the properties the engine was
				 * created with.
				 * @param timedEngine engine to process the User-Agents with
				 */
				static void printDetectionCost(const EngineHash &timedEngine) {
					// Number of times each User-Agent is processed.
					const int passes = 1000;
					const std::vector<const char*> userAgents {
						mobileUserAgent, desktopUserAgent, mediaHubUserAgent };
					int iterations = 0;
					EvidenceDeviceDetection evidence;
					const auto start = std::chrono::steady_clock::now();
					for (int pass = 0; pass < passes; pass++) {
						iterations = 0;
						for (const char *userAgent : userAgents) {
							evidence["header.user-agent"] = userAgent;
							std::unique_ptr<DeviceDetection::Hash::ResultsHash>
								results(timedEngine.process(&evidence));
							// Getting the metric completes the match of every
							// component.
							iterations += results->getIterations();
						}
					}
					const std::chrono::duration<double, std::milli> elapsed =
						std::chrono::steady_clock::now() - start;
					cout << "   Properties:  ";
					bool first = true;
					for (const string &name :
						timedEngine.getRequiredProperties()) {
						cout << (first ? "" : ",") << name;
						first = false;
					}
					cout << "\n   Iterations:  " << iterations << "\n" <<
						"   Average ms per detection: " << elapsed.count() /
						((double)passes * userAgents.size()) << "\n";
				}

				/**
				 * Shows that asking for fewer properties can reduce the time
				 * for detection, by processing the same User-Agents with the
				 * properties the example used and then with one property.
				 */
				void compareRequiredProperties() const {
					cout << "\n\nAsking for fewer properties can make "
						"detection faster, as only the components they belong "
						"to are matched.\n";
					printDetectionCost(*engine);

					// The required properties are set when the engine is
					// created, so a second one is needed to change them.
					RequiredPropertiesConfig fewer("IsMobile");
					const EngineHash fewerEngine(
						engine->getDataFilePath(),
						config.get(),
						&fewer);
					printDetectionCost(fewerEngine);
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

					cout << "Starting Match Metrics Example.\n";

					// Carries out a match for a mobile User-Agent.
					cout << "\nMobile User-Agent: " <<
						mobileUserAgent << "\n";
					evidence->operator[]("header.user-agent")
						= mobileUserAgent;
					results.reset(engine->process(evidence.get()));
					cout <<
						"   IsMobile:    " <<
						(*results->getValueAsString("IsMobile")).c_str() << "\n" <<
						"   Id:          " << results->getDeviceId() << "\n" <<
						"   Drift:       " << results->getDrift() << "\n" <<
						"   Difference:  " << results->getDifference() << "\n" <<
						"   Iterations:  " << results->getIterations() << "\n" <<
						"   Method:      " <<
						getMethodString(results->getMethod()) << "\n" <<
						"   Sub Strings: " << results->getUserAgent(0);

					// Carries out a match for a desktop User-Agent.
					cout << "\nDesktop User-Agent: " <<
						desktopUserAgent << "\n";
					evidence->operator[]("header.user-agent")
						= desktopUserAgent;
					results.reset(engine->process(evidence.get()));
					cout <<
						"   IsMobile:    " <<
						(*results->getValueAsString("IsMobile")).c_str() << "\n" <<
						"   Id:          " << results->getDeviceId() << "\n" <<
						"   Drift:       " << results->getDrift() << "\n" <<
						"   Difference:  " << results->getDifference() << "\n" <<
						"   Iterations:  " << results->getIterations() << "\n" <<
						"   Method:      " <<
						getMethodString(results->getMethod()) << "\n" <<
						"   Sub Strings: " << results->getUserAgent(0);

					// Carries out a match for a MediaHub User-Agent.
					cout << "\nMediaHub User-Agent: " <<
						mediaHubUserAgent << "\n";
					evidence->operator[]("header.user-agent")
						= mediaHubUserAgent;
					results.reset(engine->process(evidence.get()));
					cout <<
						"   IsMobile:    " <<
						(*results->getValueAsString("IsMobile")).c_str() << "\n" <<
						"   Id:          " << results->getDeviceId() << "\n" <<
						"   Drift:       " << results->getDrift() << "\n" <<
						"   Difference:  " << results->getDifference() << "\n" <<
						"   Iterations:  " << results->getIterations() << "\n" <<
						"   Method:      " <<
						getMethodString(results->getMethod()) << "\n" <<
						"   Sub Strings: " << results->getUserAgent(0);

					// Show the effect of the number of properties on the time
					// taken.
					compareRequiredProperties();

					// On the free Lite data file, say what the Enterprise data
					// file adds and where to ask for a copy.
					cout << "\n";
					reportEnterpriseProperties();
					offerEnterprise(
						"https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-cpp-hash-matchmetrics.cpp&utm_term=lite-data-file");
				}
			};
		}
	}
}

/**
 * Implementation of function fiftyoneDegreesExampleRunPtr.
 * Need to wrapped with 'extern "C"' as this will be called in C.
 */
extern "C" void fiftyoneDegreesExampleCPPMatchMetricsRun(ExampleParameters *params) {
	// Call the actual function.
	fiftyoneDegreesConfigHash configHash = fiftyoneDegreesHashDefaultConfig;
	DeviceDetection::Hash::ConfigHash* cppConfig = new DeviceDetection::Hash::ConfigHash(&configHash);

	try {
		// The example, and the engine it holds, is freed when it goes out of
		// scope, including when an exception is thrown.
		MatchMetrics matchMetrics(params->dataFilePath, cppConfig);
		matchMetrics.run();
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
		fiftyoneDegreesExampleCPPMatchMetricsRun);

	// End with where to find out more.
	fiftyoneDegreesExampleFindOutMore(stdout, FIFTYONE_DEGREES_EXAMPLE_FILE);

	// Wait for a character to be pressed.
	fgetc(stdin);

	return 0;
}

#endif