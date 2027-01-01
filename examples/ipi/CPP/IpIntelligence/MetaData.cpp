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
#include <iomanip>
#include <sstream>
#include <cstdlib>
#include "../../../../src/ipi/EngineIpi.hpp"
#include "ExampleBase.hpp"

/**
 * This example's source file, which every link it prints names as its
 * utm_content.
 */
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-cpp-ipintelligence-metadata.cpp"

using namespace std;
using namespace FiftyoneDegrees::Common;
using namespace FiftyoneDegrees::IpIntelligence;
using namespace FiftyoneDegrees::Examples::IpIntelligence;

/**
@example IpIntelligence/MetaData.cpp
Meta data example of using 51Degrees IP intelligence.

The example shows how to retrieve meta data from 51Degrees on-premise
IP intelligence. This feature can be used to get information such as
the category that a property belongs to or the possible values a property
can have, as well as the evidence keys the engine accepts, the components the
data file holds, and the date and tier of the data file.

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/ipi/CPP/IpIntelligence/MetaData.cpp).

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

3. Fetch a collection containing the meta data of all the properties in the
engine's data set.
```
using namespace FiftyoneDegrees;

Common::Collection<string, Common::PropertyMetaData> *allProperties =
	engine->getMetaData()->getProperties();
```

4. Iterate over all the properties and print the name and description. Note
that getting a property meta data instance will return a new instance which
holds no reference to the engine nor any of its internals. Therefore it is the
responsibility of the caller to delete it once it is no longer needed.
```
using namespace FiftyoneDegrees;

for (uint32_t i = 0; i < allProperties->getSize(); i++){
	Common::PropertyMetaData *property = allProperties->getByIndex(i);
	cout << property->getName() << " - " << property->getDescription() << "\n";
	delete property;
}
```

5. Release the memory used by the properties collection, and its reference to
the engine's underlying data set.
```
delete allProperties;
```

6. Get the published date and the tier of the data file, and the evidence keys
the engine accepts. The list of keys belongs to the engine, so it is not
deleted. The components are fetched, iterated over, and released in the same way
as the properties.
```
using namespace FiftyoneDegrees;

Common::Date published = engine->getPublishedTime();
string tier = engine->getProduct();
for (const string &key : *engine->getKeys()) {
	cout << key << "\n";
}
Common::Collection<unsigned char, Common::ComponentMetaData> *components =
	engine->getMetaData()->getComponents();
delete components;
```

7. Finally release the memory used by the engine.
```
delete engine;
```

Expected output with the free data file:
```
...
RegisteredCountry - Country code of the registered range. [cat = Network, type = string]
   -> default value = 'Unknown', description = ''
...
Get specific property value
IpRangeStart - needs the Enterprise data file

Data file
   Tier: IPIV4Lite
   Format: IPIV41
   Published: 2026-12-01
   Next update: 2026-12-02

Components
   Network [id = 1]: RegisteredCountry, RegisteredName, RegisteredOwner

Accepted evidence keys
   query.true-client-ip-51d
   server.true-client-ip-51d
   query.client-ip-51d
   server.client-ip-51d
   query.client-ip
   server.client-ip
...
```

*/

namespace FiftyoneDegrees {
	namespace Examples {
		namespace IpIntelligence {
			/**
			 * IP Intelligence Meta Data Example.
			 */
			class MetaDataExample : public ExampleBase {
			public:
				/**
				 * @copydoc ExampleBase::ExampleBase(const string&)
				 */
				MetaDataExample(string dataFilePath)
					: ExampleBase(dataFilePath, FIFTYONE_DEGREES_EXAMPLE_FILE)
				{};

				/**
				 * Prints the tier, format, and dates of the data file.
				 */
				void printDataFile() const {
					cout << "\nData file\n";
					cout << "   Tier: " << engine->getProduct() << "\n";
					cout << "   Format: " << engine->getType() << "\n";
					cout << "   Published: " <<
						dateAsString(engine->getPublishedTime()) << "\n";
					cout << "   Next update: " <<
						dateAsString(engine->getUpdateAvailableTime()) << "\n";
				}

				/**
				 * Prints each component and the properties it has. A
				 * component is a part of what an IP address tells, such as
				 * its network or its location.
				 */
				void printComponents() const {
					cout << "\nComponents\n";
					auto const components = std::unique_ptr<Collection<::byte, ComponentMetaData>>(
						engine->getMetaData()->getComponents());
					for (uint32_t i = 0; i < components->getSize(); i++) {
						auto const component = std::unique_ptr<ComponentMetaData>(components->getByIndex(i));
						if (!component) {
							continue;
						}
						cout << "   " << component->getName() << " [id = " <<
							component->getComponentIdAsInt() << "]:";
						auto const componentProperties = std::unique_ptr<Collection<string, PropertyMetaData>>(
							engine->getMetaData()->getPropertiesForComponent(component.get()));
						for (uint32_t j = 0; j < componentProperties->getSize(); j++) {
							auto const property = std::unique_ptr<PropertyMetaData>(componentProperties->getByIndex(j));
							if (property) {
								cout << (j == 0 ? " " : ", ") << property->getName();
							}
						}
						cout << "\n";
					}
				}

				/**
				 * Prints the keys the engine accepts as evidence. Evidence
				 * with any other key is ignored.
				 */
				void printEvidenceKeys() const {
					cout << "\nAccepted evidence keys\n";
					for (const string &key : *engine->getKeys()) {
						cout << "   " << key << "\n";
					}
				}

				/**
				 * @copydoc ExampleBase::run
				 */
				void run() {
					cout << "Starting MetaData Example.\n";
					auto const fileProperties = std::unique_ptr<Collection<string, PropertyMetaData>>(engine->getMetaData()->getProperties());
					for (uint32_t i = 0; i < fileProperties->getSize(); i++){
						auto const property = std::unique_ptr<PropertyMetaData>(fileProperties->getByIndex(i));
						if (!property) {
							continue;
						}
						auto const propName = property->getName();
						auto const propDesc = property->getDescription();
						auto const propCat = property->getCategory();
						auto const propType = property->getType();
						cout << propName << " - " << propDesc << " [cat = " << propCat << ", type = " << propType << "]\n";
						auto const defaultValue = std::unique_ptr<ValueMetaData>(
							engine->getMetaData()->getDefaultValueForProperty(property.get()));
						if (defaultValue) {
							auto const defName = defaultValue->getName();
							auto const defDesc = defaultValue->getDescription();
							cout << "   -> default value = '" << defName << "', description = '" << defDesc << "'\n";
						}
					}


					cout << "\n\nGet specific property value\n";
					if (!hasProperty("IpRangeStart")) {
						cout << "IpRangeStart - " << needsEnterprise << "\n";
					}
					auto const values = std::unique_ptr<Collection<ValueMetaDataKey, ValueMetaData>>(engine->getMetaData()->getValues());
					auto const value = std::unique_ptr<ValueMetaData>(values->getByKey(ValueMetaDataKey("IpRangeStart", "0.0.0.0")));
					if (value != nullptr) {
						cout << value->getKey().getPropertyName() << " - " << value->getName() 
							<< " - " << value->getDescription() << "\n";
					}

					printDataFile();
					printComponents();
					printEvidenceKeys();

					// On a free data file, say what the Enterprise data file
					// adds and where to ask for a copy.
					offerEnterprise(
						"https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-cpp-ipintelligence-metadata.cpp&utm_term=free-data-file");
				}

			private:
				/**
				 * Writes a date as year, month, and day.
				 * @param date to write
				 * @return the date, such as 2027-01-31, or that there is none
				 * when the data file holds no valid date
				 */
				static string dateAsString(const Date &date) {
					if (date.getYear() == 0) {
						return "not in the data file";
					}
					ostringstream text;
					text << setfill('0') << setw(4) << date.getYear() << "-" <<
						setw(2) << date.getMonth() << "-" <<
						setw(2) << date.getDay();
					return text.str();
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
		auto const metaData = std::make_unique<MetaDataExample>(dataFilePath);
		metaData->run();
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
