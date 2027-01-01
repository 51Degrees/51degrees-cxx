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

#include <string>
#include <iostream>
#include <cstdlib>
#include "../../../../src/ipi/EngineIpi.hpp"
#include "ExampleBase.hpp"

/**
 * This example's source file, which every link it prints names as its
 * utm_content.
 */
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-cpp-ipintelligence-gettingstarted.cpp"

using namespace std;
using namespace FiftyoneDegrees::Common;
using namespace FiftyoneDegrees::IpIntelligence;
using namespace FiftyoneDegrees::Examples::IpIntelligence;

/**
@example IpIntelligence/GettingStarted.cpp
Getting started example of using 51Degrees IP intelligence.

The example shows how to use 51Degrees on-premise IP intelligence to
determine the country of a given IP address.

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/ipi/CPP/IpIntelligence/GettingStarted.cpp).

@include{doc} example-require-datafile-ipi.txt

@include{doc} example-how-to-run-ipi.txt

In detail, the example shows how to:

1. Specify the name of the data file, properties the data set should be
initialised with, and the configuration.
```
using namespace FiftyoneDegrees;

string dataFilePath = "51Degrees-LiteV41.ipi";
string propertiesString = "IpRangeStart,IpRangeEnd,"
	"RegisteredCountry,Town,AccuracyRadiusMin";
Common::RequiredPropertiesConfig *properties =
	new Common::RequiredPropertiesConfig(&propertiesString);
IpIntelligence::ConfigIpi *config =
	new IpIntelligence::ConfigIpi();
```

2. Construct a new engine from the specified data file with the required
properties and the specified configuration.
```
using namespace FiftyoneDegrees;

IpIntelligence::EngineIpi *engine =
	new IpIntelligence::EngineIpi(
	dataFilePath,
	config,
	properties);
```

3. Create an evidence instance and add a single IP address string to be
processed.
```
using namespace FiftyoneDegrees;

IpIntelligence::EvidenceIpi *evidence =
	new IpIntelligence::EvidenceIpi();
evidence->operator[]("query.client-ip") = "116.154.188.222";
```

4. Process the evidence using the engine to retrieve the values associated
with the IP address for the selected properties.
```
using namespace FiftyoneDegrees;

IpIntelligence::ResultsIpi *results = engine->process(evidence);
```

5. Extract the value of a property as a weighted string from the results.
```
using namespace FiftyoneDegrees;

Common::Value<vector<IpIntelligence::WeightedValue<string>>> value =
	results->getValuesAsWeightedStringList("RegisteredCountry");
if (value.hasValue()) {
	for (const IpIntelligence::WeightedValue<string> &w : value.getValue()) {
		cout << "   RegisteredCountry: " <<
			w.getValue() <<
			", Percentage: " <<
			w.getWeight() * 100 << "%\n";
	}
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

Expected output with the free data file:
```
...
Ipv4 Address: 116.154.188.222
   RegisteredName: UNICOM, Percentage: 100%
   RegisteredCountry: CN, Percentage: 100%
   IpRangeStart: needs the Enterprise data file
...

Ipv6 Address: 2001:db8::
   RegisteredName: IPV6-DOC-AP, Percentage: 100%
   RegisteredCountry: AU, Percentage: 100%
   IpRangeStart: needs the Enterprise data file
...
```

*/

namespace FiftyoneDegrees {
	namespace Examples {
		namespace IpIntelligence {
			/**
			 * IP Intelligence Getting Started Example.
			 */
			class GettingStarted : public ExampleBase {
			public:
				/**
				 * @copydoc ExampleBase::ExampleBase(const string&)
				 */
				GettingStarted(string dataFilePath)
					: ExampleBase(dataFilePath, FIFTYONE_DEGREES_EXAMPLE_FILE) {
				};

				/**
				 * Prints each property, or that it needs the Enterprise data
				 * file when the data file in use does not have it. Checks that
				 * the value is populated before using the result.
				 */
				void printResults(const std::unique_ptr<ResultsIpi> &results) const {
					const std::vector props {
						"RegisteredName",
						"RegisteredCountry",
						"IpRangeStart",
						"IpRangeEnd",
						"Latitude",
						"Longitude",
						"Areas",
						"AccuracyRadiusMin",
					};
					for (auto const &nextProp : props) {
						if (!hasProperty(nextProp)) {
							cout << "   " << nextProp << ": " <<
								needsEnterprise << "\n";
							continue;
						}
						Value<vector<WeightedValue<string>>> value
							= results->getValuesAsWeightedStringList(nextProp);
						if (value.hasValue()) {
							for (const WeightedValue<string>& w : value.getValue()) {
								cout << "   " << nextProp << ": " <<
									w.getValue() <<
									", Percentage: " <<
									w.getWeight() * 100 << "%\n";
							}
						} else {
							cout << "   " << nextProp << ": " <<
								value.getNoValueMessage() << "\n";
						}
					}
				}

				/**
				 * @copydoc ExampleBase::run
				 */
				void run() override {
					std::unique_ptr<ResultsIpi> results;

					// Create an evidence instance to store and process
					// IP Address.
					const auto evidence = make_unique<EvidenceIpi>();

					cout << "Starting Getting Started Example.\n";

					// Carries out a match for a ipv4 address.
					cout << "\nIpv4 Address: " << ipv4Address << "\n";
					(*evidence)["query.client-ip"] = ipv4Address;
					results = std::unique_ptr<ResultsIpi>(engine->process(evidence.get()));
					printResults(results);

					// Carries out a match for a ipv4 address.
					cout << "\nIpv6 Address: " << ipv6Address << "\n";
					(*evidence)["query.client-ip"] = ipv6Address;
					results = std::unique_ptr<ResultsIpi>(engine->process(evidence.get()));
					printResults(results);

					// On a free data file, say what the Enterprise data file
					// adds and where to ask for a copy.
					offerEnterprise(
						"https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-cpp-ipintelligence-gettingstarted.cpp&utm_term=free-data-file");
				}
			};
		}
	}
}

#ifndef TEST

int main(int argc, char *argv[]) {
	fiftyoneDegreesStatusCode status = FIFTYONE_DEGREES_STATUS_SUCCESS;
	char dataFilePath[FIFTYONE_DEGREES_FILE_MAX_PATH];
	// An explicit data file path can be supplied in the _51DEGREES_IPI_PATH
	// environment variable, otherwise the parent folder structure is searched.
	const char *envDataFilePath = ExampleBase::getDataFilePathFromEnvironment();
	if (argc > 1) {
		status = ExampleBase::copyPath(
			argv[1],
			dataFilePath,
			sizeof(dataFilePath));
	}
	else if (envDataFilePath != NULL && envDataFilePath[0] != '\0') {
		status = ExampleBase::copyPath(
			envDataFilePath,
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
#ifndef TEST
		fgetc(stdin);
#endif
		return 1;
	}


	try {
		auto const gettingStarted = std::make_unique<GettingStarted>(dataFilePath);
		gettingStarted->run();
	}
	catch (const StatusCodeException &e) {
		ExampleBase::reportStatus(e.getCode(), dataFilePath);
		return 1;
	}

#ifdef _DEBUG
	#ifdef _MSC_VER
	_CrtDumpMemoryLeaks();
#endif
#endif

	// End with where to find out more.
	ExampleBase::findOutMore(FIFTYONE_DEGREES_EXAMPLE_FILE);

	// Wait for a character to be pressed.
	fgetc(stdin);

	return 0;
}

#endif
