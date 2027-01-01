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
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-cpp-ipintelligence-stronglytyped.cpp"

using namespace std;
using namespace FiftyoneDegrees::Common;
using namespace FiftyoneDegrees::IpIntelligence;
using namespace FiftyoneDegrees::Examples::IpIntelligence;

/**
@example IpIntelligence/StronglyTyped.cpp
Strongly typed example of using 51Degrees IP intelligence.

The example shows how to extract the strongly typed value from the
returned results of the 51Degrees on-premise IP intelligence.

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/ipi/CPP/IpIntelligence/StronglyTyped.cpp).

@include{doc} example-require-datafile-ipi.txt

@include{doc} example-how-to-run-ipi.txt

In detail, the example shows how to:

1. Specify the name of the data file, properties the data set should be
initialised with, and the configuration.
```
using namespace FiftyoneDegrees;

string dataFilePath = "51Degrees-LiteV41.ipi";
string propertiesString = "IpRangeStart,IpRangeEnd,"
	"RegisteredCountry,Town,Latitude,Longitude";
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
evidence->operator[]("query.client-ip-51d") = "116.154.188.222";
```

4. Process the evidence using the engine to retrieve the values associated
with the IP address for the selected properties.
```
using namespace FiftyoneDegrees;

IpIntelligence::ResultsIpi *results = engine->process(evidence);
```

5. Extract the values of a property as weighted doubles from the results.
Latitude needs the Enterprise data file, so check that there is a value first.
```
using namespace FiftyoneDegrees;

Common::Value<vector<IpIntelligence::WeightedValue<double>>> value =
	results->getValuesAsWeightedDoubleList("Latitude");
if (value.hasValue()) {
	for (const IpIntelligence::WeightedValue<double> &w : value.getValue()) {
		cout << "   Latitude: " <<
			w.getValue() <<
			" x" <<
			w.getWeight() << "\n";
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

Expected output with the free data file, which does not have these properties:
```
...
Ipv4 Address: 116.154.188.222
   Longitude -- needs the Enterprise data file
   Latitude -- needs the Enterprise data file
   Areas -- needs the Enterprise data file

Ipv6 Address: 2001:db8::
   Longitude -- needs the Enterprise data file
   Latitude -- needs the Enterprise data file
   Areas -- needs the Enterprise data file
...
```

 */

namespace FiftyoneDegrees {
	namespace Examples {
		namespace IpIntelligence {
			/**
			 * IP Intelligence Strongly Typed Example
			 */
			class StronglyTyped : public ExampleBase {
			public:
				/**
				 * @copydoc ExampleBase::ExampleBase(const string&)
				 */
				StronglyTyped(string dataFilePath)
					: ExampleBase(dataFilePath, FIFTYONE_DEGREES_EXAMPLE_FILE)
				{};

				/**
				 * Prints each property, or that it needs the Enterprise data
				 * file when the data file in use does not have it.
				 */
				void printResults(const std::unique_ptr<ResultsIpi> &results) const {
					const std::vector doubleProps = { "Longitude", "Latitude" };
					for (auto const &nextProperty : doubleProps) {
						if (!hasProperty(nextProperty)) {
							cout << "   " << nextProperty << " -- " <<
								needsEnterprise << "\n";
							continue;
						}
						Value<vector<WeightedValue<double>>> propValue
							= results->getValuesAsWeightedDoubleList(nextProperty);
						if (propValue.hasValue()) {
							cout << "   " << nextProperty << " (" << propValue.getValue().size() << "):\n";
							for (auto const &nextValue : propValue.getValue()) {
								cout << "    - " << nextValue.getValue() << " x" << nextValue.getWeight() << "\n";
							}
						} else {
							cout << "   " << nextProperty << " -- " << propValue.getNoValueMessage() << "\n";
						}
					}
					if (!hasProperty("Areas")) {
						cout << "   Areas -- " << needsEnterprise << "\n";
					}
					else {
						Value<vector<WeightedValue<string>>> areasValue
							= results->getValuesAsWeightedStringList("Areas");
						if (areasValue.hasValue()) {
							cout << "   Areas (" << areasValue.getValue().size() << "):\n";
							for (auto const &nextValue : areasValue.getValue()) {
								cout << "    - '" << nextValue.getValue() << "' x" << nextValue.getWeight() << "\n";
							}
						} else {
							cout << "   Areas -- " << areasValue.getNoValueMessage() << "\n";
						}
					}
				}

				/**
				 * @copydoc ExampleBase::run
				 */
				void run() override {
					std::unique_ptr<ResultsIpi> results;

					// Create an evidence instance to store and process Ip Addresses.
					auto const evidence = std::make_unique<EvidenceIpi>();

					cout << "Starting Strongly Typed Example.\n";

					// Carries out a match for a ipv4 address.
					cout << "\nIpv4 Address: " << ipv4Address << "\n";
					(*evidence)["query.client-ip-51d"] = ipv4Address;
					results = std::unique_ptr<ResultsIpi>(engine->process(evidence.get()));
					printResults(results);

					// Carries out a match for a ipv6 address.
					cout << "\nIpv6 Address: " << ipv6Address << "\n";
					(*evidence)["query.client-ip-51d"] = ipv6Address;
					results = std::unique_ptr<ResultsIpi>(engine->process(evidence.get()));
					printResults(results);

					// On a free data file, say what the Enterprise data file
					// adds and where to ask for a copy.
					offerEnterprise(
						"https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-cpp-ipintelligence-stronglytyped.cpp&utm_term=free-data-file");
				}
			};
		}
	}
}

#ifndef TEST

int main(int argc, char* argv[]) {
	fiftyoneDegreesStatusCode status = FIFTYONE_DEGREES_STATUS_SUCCESS;
	char dataFilePath[FIFTYONE_DEGREES_FILE_MAX_PATH];
	// An explicit data file path can be supplied in the _51DEGREES_IPI_PATH
	// environment variable, otherwise the parent folder structure is searched.
	const char* envDataFilePath = ExampleBase::getDataFilePathFromEnvironment();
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
		auto const stronglyTyped = std::make_unique<StronglyTyped>(dataFilePath);
		stronglyTyped->run();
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
#ifndef TEST
	fgetc(stdin);
#endif

	return 0;
}

#endif
