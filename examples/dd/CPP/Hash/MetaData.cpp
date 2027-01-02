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
#include <map>

/**
 * This example's source file, which every link it prints names as its
 * utm_content.
 */
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-cpp-hash-metadata.cpp"

using namespace FiftyoneDegrees::Examples::Hash;

/**
@example Hash/MetaData.cpp
Meta data example of using 51Degrees device detection.

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/dd/CPP/Hash/MetaData.cpp).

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

6. Get the evidence keys the engine accepts. The list belongs to the engine, so
it is not deleted. The components and the profiles are fetched, iterated over,
and released in the same way as the properties.
```
using namespace FiftyoneDegrees;

for (const string &key : *engine->getKeys()) {
	cout << key << "\n";
}
Common::Collection<unsigned char, Common::ComponentMetaData> *components =
	engine->getMetaData()->getComponents();
Common::Collection<uint32_t, Common::ProfileMetaData> *profiles =
	engine->getMetaData()->getProfiles();
delete profiles;
delete components;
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
			 * Hash Meta Data Example.
			 */
			class MetaDataExample : public ExampleBase {
			public:
				/**
				 * @copydoc ExampleBase::ExampleBase(string)
				 */
				MetaDataExample(string dataFilePath, DeviceDetection::Hash::ConfigHash *config)
					: ExampleBase(dataFilePath, config, FIFTYONE_DEGREES_EXAMPLE_FILE)
				{};

				/**
				 * Prints each component, such as the hardware or the browser,
				 * with its properties, the number of profiles the data file
				 * has for it and the profile used when nothing else matches.
				 */
				void printComponents() {
					// Count the profiles of each component in one pass.
					std::map<int, uint32_t> profileCounts;
					std::unique_ptr<Collection<uint32_t, ProfileMetaData>>
						profiles(engine->getMetaData()->getProfiles());
					for (uint32_t i = 0; i < profiles->getSize(); i++) {
						std::unique_ptr<ProfileMetaData> profile(
							profiles->getByIndex(i));
						profileCounts[(int)profile->getComponentId()]++;
					}

					cout << "\nComponents\n";
					std::unique_ptr<Collection<byte, ComponentMetaData>>
						components(engine->getMetaData()->getComponents());
					for (uint32_t i = 0; i < components->getSize(); i++) {
						std::unique_ptr<ComponentMetaData> component(
							components->getByIndex(i));
						cout << "   " << component->getName() << "\n";
						cout << "      Profiles: " <<
							profileCounts[component->getComponentIdAsInt()] <<
							"\n";
						cout << "      Default profile: " <<
							component->getDefaultProfileId() << "\n";
						cout << "      Properties:";
						std::unique_ptr<Collection<string, PropertyMetaData>>
							componentProperties(engine->getMetaData()->
								getPropertiesForComponent(component.get()));
						for (uint32_t j = 0;
							j < componentProperties->getSize();
							j++) {
							std::unique_ptr<PropertyMetaData> property(
								componentProperties->getByIndex(j));
							cout << (j == 0 ? " " : ", ") <<
								property->getName();
						}
						cout << "\n";
					}
				}

				/**
				 * Prints the keys the engine accepts as evidence. Evidence
				 * with any other key is ignored.
				 */
				void printEvidenceKeys() {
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
					// The collection holds a reference to the engine's data
					// set. The std::unique_ptr frees it when it goes out of
					// scope, including when an exception is thrown.
					std::unique_ptr<Collection<string, PropertyMetaData>>
						localProperties(engine->getMetaData()->getProperties());
					for (uint32_t i = 0; i < localProperties->getSize(); i++){
						std::unique_ptr<PropertyMetaData> property(
							localProperties->getByIndex(i));
						cout << property->getName() << " - " << property->getDescription() << "\n";
					}

					printComponents();
					printEvidenceKeys();
					cout << "\n";

					// On the free Lite data file, say what the Enterprise data
					// file adds and where to ask for a copy.
					reportEnterpriseProperties();
					offerEnterprise(
						"https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-cpp-hash-metadata.cpp&utm_term=lite-data-file");
				}
			};
		}
	}
}


/**
 * Implementation of function fiftyoneDegreesExampleRunPtr.
 * Need to wrapped with 'extern "C"' as this will be called in C.
 */
extern "C" void fiftyoneDegreesExampleCPPMetaDataRun(ExampleParameters *params) {
	// Call the actual function.
	fiftyoneDegreesConfigHash configHash = fiftyoneDegreesHashDefaultConfig;
	DeviceDetection::Hash::ConfigHash* cppConfig = new DeviceDetection::Hash::ConfigHash(&configHash);

	try {
		// The example, and the engine it holds, is freed when it goes out of
		// scope, including when an exception is thrown.
		MetaDataExample metaData(params->dataFilePath, cppConfig);
		metaData.run();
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
		fiftyoneDegreesExampleCPPMetaDataRun);

	// End with where to find out more.
	fiftyoneDegreesExampleFindOutMore(stdout, FIFTYONE_DEGREES_EXAMPLE_FILE);

	// Wait for a character to be pressed.
	fgetc(stdin);

	return 0;
}

#endif