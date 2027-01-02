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
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-cpp-hash-gettingstarted.cpp"

using namespace FiftyoneDegrees::Examples::Hash;

/**
@example Hash/GettingStarted.cpp
Getting started example of using 51Degrees device detection with User-Agent
HTTP header values and User Agent Client Hint (UACH) header values.

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/dd/CPP/Hash/GettingStarted.cpp).

The example shows how to:

1. Specify the name of the data file, properties the data set should be
initialised with, and the configuration.
```
using namespace FiftyoneDegrees;

string dataFilePath = "51Degrees-LiteV4.1.hash";
string propertiesString = 	
	"ScreenPixelsWidth,IsMobile,BrowserName,PlatformName,PlatformVersion,"
	"SetHeaderPlatformAccept-CH";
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

3a. Create an evidence instance and add a single HTTP User-Agent string to be
processed.
```
using namespace FiftyoneDegrees;

DeviceDetection::EvidenceDeviceDetection *evidence =
	new DeviceDetection::EvidenceDeviceDetection();
evidence->operator[]("header.user-agent") = userAgent;
```

3b. Where UACH headers are being used add evidence for the Sec-CH-UA-Platform 
and Sec-CH-UA-Platform-Version HTTP header values to the same instance.

```
evidence->operator[]("header.Sec-CH-UA-Platform") = uachPlatform;
evidence->operator[]("header.Sec-CH-UA-Platform-Version") = uachPlatformVersion;
```

4. Process the evidence using the engine to retrieve the values associated
with the User-Agent for the selected properties.
```
using namespace FiftyoneDegrees;

DeviceDetection::Hash::ResultsHash *results = engine->process(evidence);
```

5a. Extract the value of the IsMobile property as a string from the results.
```
using namespace FiftyoneDegrees;

Common::Value<string> value = results->getValueAsString("IsMobile");
if (value.hasValue()) {
	string isMobile = *value;
}
```

5b. If using UACH example then get the platform name and version. 
```
value = results->getValueAsString("PlatformName");
if (value.hasValue()) {
	string platformName = *value;
}
value = results->getValueAsString("PlatformVersion");
if (value.hasValue()) {
	string platformVersion = *value;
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
			 * Hash Getting Started Example.
			 */
			class GettingStarted : public ExampleBase {
			public:
				/**
				 * @copydoc ExampleBase::ExampleBase(string)
				 */
				GettingStarted(string dataFilePath, DeviceDetection::Hash::ConfigHash *config)
					: ExampleBase(dataFilePath, config, FIFTYONE_DEGREES_EXAMPLE_FILE) {
				};

				/**
				 * Check that the value is populated before using the result.
				 */
				void printResults(DeviceDetection::Hash::ResultsHash* results) {
					Common::Value<string> value;
					value = results->getValueAsString("PlatformName");
					cout << "\tPlatformName: " << (value.hasValue() ? 
						value.getValue() : 
						value.getNoValueMessage()) << "\n";
					value = results->getValueAsString("PlatformVersion");
					cout << "\tPlatformVersion: " << (value.hasValue() ?
						value.getValue() :
						value.getNoValueMessage()) << "\n";
					value = results->getValueAsString("IsMobile");
					cout << "\tIsMobile: " << (value.hasValue() ?
						value.getValue() :
						value.getNoValueMessage()) << "\n";
					printEnterpriseValue(results, "HardwareVendor");
					printEnterpriseValue(results, "HardwareName");
					printEnterpriseValue(results, "DeviceType");
					cout << "\tDevice ID: " << results->getDeviceId() << "\n";
				}

				/**
				 * Prints a property only the Enterprise data file has, or that
				 * it needs the Enterprise data file when the data file in use
				 * does not have it.
				 */
				void printEnterpriseValue(
					DeviceDetection::Hash::ResultsHash* results,
					const char *name) {
					if (!hasProperty(name)) {
						cout << "\t" << name << ": " <<
							FIFTYONE_DEGREES_EXAMPLE_NEEDS_ENTERPRISE << "\n";
						return;
					}
					Common::Value<string> value =
						results->getValueAsString(name);
					cout << "\t" << name << ": " << (value.hasValue() ?
						value.getValue() :
						value.getNoValueMessage()) << "\n";
				}

				/**
				 * @copydoc ExampleBase::run
				 */
				void run() {
					// Create an evidence instance to store and process
					// User-Agents. Each std::unique_ptr in this example frees
					// what it holds when it goes out of scope, including when
					// an exception is thrown. Results hold a reference to the
					// engine's data set, so they must always be freed.
					std::unique_ptr<EvidenceDeviceDetection> evidence(
						new EvidenceDeviceDetection());

					cout << "Starting Getting Started Example.\n";

					std::string deviceId_mobile;
					{
                        evidence->clear();
						// Carries out a match for a mobile User-Agent.
						cout << "\n";
						cout << "Mobile User-Agent: " <<
							mobileUserAgent << "\n";
						evidence->operator[]("header.user-agent")
							= mobileUserAgent;

						std::unique_ptr<DeviceDetection::Hash::ResultsHash>
							results(engine->process(evidence.get()));
						printResults(results.get());
						deviceId_mobile = results->getDeviceId();
					};
					{
                        evidence->clear();
						// Carries out a match for a desktop User-Agent.
						cout << "\n[---]\n";
						cout << "Desktop User-Agent: " <<
							desktopUserAgent << "\n";
						evidence->operator[]("header.user-agent")
							= desktopUserAgent;

						std::unique_ptr<DeviceDetection::Hash::ResultsHash>
							results(engine->process(evidence.get()));
						printResults(results.get());
					};
					{
                        evidence->clear();
						// Carries out a match for a MediaHub User-Agent.
						cout << "\n[---]\n";
						cout << "MediaHub User-Agent: " <<
							mediaHubUserAgent << "\n";
						evidence->operator[]("header.user-agent")
							= mediaHubUserAgent;

						std::unique_ptr<DeviceDetection::Hash::ResultsHash>
							results(engine->process(evidence.get()));
						printResults(results.get());
					};
					std::string deviceId_hintedHub;
					{
                        evidence->clear();
						// Carries out a match for a platform based on UACH headers.
						cout << "\n(+)\n";
						cout << "UACH Sec-CH-UA-Platform: " <<
							uachPlatform << "\n";
						cout << "UACH Sec-CH-UA-Platform-Version: " <<
							uachPlatformVersion << "\n";
                        evidence->operator[]("header.user-agent") = mediaHubUserAgent;
						evidence->operator[]("header.Sec-CH-UA-Platform")
							= uachPlatform;
						evidence->operator[]("header.Sec-CH-UA-Platform-Version")
							= uachPlatformVersion;

						std::unique_ptr<DeviceDetection::Hash::ResultsHash>
							results(engine->process(evidence.get()));
						printResults(results.get());
						deviceId_hintedHub = results->getDeviceId();
					};
					{
                        evidence->clear();
						// Carries out a match for a platform based on device ID.
						cout << "\n[---]\n";
						cout << "DeviceID: " << deviceId_mobile << " -- Mobile\n";
                        
						evidence->operator[]("query.51D_deviceId")
							= deviceId_mobile.c_str();

						std::unique_ptr<DeviceDetection::Hash::ResultsHash>
							results(engine->process(evidence.get()));
						printResults(results.get());
						cout << "  [control platform ID: " << deviceId_hintedHub << " -- MediaHub (hinted, no-deviceId)]\n";
					};
					{
                        evidence->clear();
                        // Carries out a match for a platform with invalid device ID.
						cout << "\n(+)\n";
						const char* const deviceId_dummy = "123234-2244-1242-2412";
						cout << "DeviceID: " << deviceId_dummy << " -- Dummy\n";

						evidence->operator[]("query.51D_deviceId")
							= deviceId_dummy;

						std::unique_ptr<DeviceDetection::Hash::ResultsHash>
							results(engine->process(evidence.get()));
						printResults(results.get());
						cout << "  [control platform ID: " << deviceId_hintedHub << " -- MediaHub (hinted, no-deviceId)]\n";
					};
					{
						// Carries out a match for a mobile User-Agent with hinted MediaHub DeviceID.

						std::unique_ptr<EvidenceDeviceDetection> const evidence2(
							new EvidenceDeviceDetection());

						cout << "\n[---]\n";
						cout << "Mobile User-Agent: " <<
							mobileUserAgent << "\n";
						cout << "DeviceID: " << deviceId_hintedHub << " -- MediaHub (hinted)\n";

						evidence2->operator[]("header.user-agent")
							= mobileUserAgent;
						// case-insensitive
						evidence2->operator[]("query.51d_dEVIcEiD")
							= deviceId_hintedHub.c_str();

						std::unique_ptr<DeviceDetection::Hash::ResultsHash>
							results(engine->process(evidence2.get()));
						printResults(results.get());

						cout << "  [control platform ID: " << deviceId_mobile << " -- Mobile (no-deviceId)]\n";
					};
					{
                        evidence->clear();
                        // Carries out a match for a base 64 encoded GetHighEntropyValue JSON result.
						cout << "\n[---]\n";
                        
						const char* const ghev_dummy =
							"eyJicmFuZHMiOlt7ImJyYW5kIjoiTm90L0EpQnJhbmQiLCJ2ZXJzaW9uIjoiOCJ9LHsiYnJh"
							"bmQiOiJDaHJvbWl1bSIsInZlcnNpb24iOiIxMjYifSx7ImJyYW5kIjoiR29vZ2xlIENocm9t"
							"ZSIsInZlcnNpb24iOiIxMjYifV0sImZ1bGxWZXJzaW9uTGlzdCI6W3siYnJhbmQiOiJOb3Qv"
							"QSlCcmFuZCIsInZlcnNpb24iOiI4LjAuMC4wIn0seyJicmFuZCI6IkNocm9taXVtIiwidmVy"
							"c2lvbiI6IjEyNi4wLjY0NzguMTI3In0seyJicmFuZCI6Ikdvb2dsZSBDaHJvbWUiLCJ2ZXJz"
							"aW9uIjoiMTI2LjAuNjQ3OC4xMjcifV0sIm1vYmlsZSI6ZmFsc2UsIm1vZGVsIjoiIiwicGxh"
							"dGZvcm0iOiJtYWNPUyIsInBsYXRmb3JtVmVyc2lvbiI6IjE0LjUuMCJ9";
						cout << "GetHighEntropyValues: " << ghev_dummy << " -- base64 encoded JSON\n";

						evidence->operator[]("query.51D_gethighentropyvalues")
							= ghev_dummy;

						std::unique_ptr<DeviceDetection::Hash::ResultsHash>
							results(engine->process(evidence.get()));
						printResults(results.get());
					};
                    {
                        evidence->clear();
                        cout <<" \n[---]\n";
                        const char * const sua = "{\"browsers\":[{\"brand\":\"Chromium\",\"version\":[\"124\",\"0\",\"6367\",\"91\"]},{\"brand\":\"Google Chrome\",\"version\":[\"124\",\"0\",\"6367\",\"91\"]},{\"brand\":\"Not-A.Brand\",\"version\":[\"99\",\"0\",\"0\",\"0\"]}],\"platform\":{\"brand\":\"Windows\",\"version\":[\"14\",\"0\",\"0\"]},\"mobile\":0,\"architecture\":\"x86\",\"source\":2}";
                        evidence->operator[]("query.51D_structureduseragent") = sua;
                        cout << "SUA:" << sua << std::endl;
                        std::unique_ptr<DeviceDetection::Hash::ResultsHash>
                            results(engine->process(evidence.get()));
                        printResults(results.get());
                    };

					// On the free Lite data file, say what the Enterprise data
					// file adds and where to ask for a copy.
					offerEnterprise(
						"https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-cpp-hash-gettingstarted.cpp&utm_term=lite-data-file");

					cout << "\n";
				}
			};
		}
	}
}

/**
 * Implementation of function fiftyoneDegreesExampleRunPtr.
 * Need to wrapped with 'extern "C"' as this will be called in C.
 */
extern "C" void fiftyoneDegreesExampleCPPGettingStartedRun(
	ExampleParameters *params) {
	// Call the actual function.
	fiftyoneDegreesConfigHash configHash = fiftyoneDegreesHashDefaultConfig;
	DeviceDetection::Hash::ConfigHash* cppConfig = 
		new DeviceDetection::Hash::ConfigHash(&configHash);

	// Ensure special evidence like deviceId and GetHighEntropyValues are 
	// enabled.
	cppConfig->setProcessSpecialEvidence(true);

	try {
		// The example, and the engine it holds, is freed when it goes out of
		// scope, including when an exception is thrown.
		GettingStarted gettingStarted(params->dataFilePath, cppConfig);
		gettingStarted.run();
	}
	catch (const StatusCodeException &e) {
		ExampleBase::reportStatus(e.getCode(), params->dataFilePath);
		exit(1);
	}
}

#ifndef TEST

/**
 * Main entry point.
 */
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
		fiftyoneDegreesExampleCPPGettingStartedRun);

	// End with where to find out more.
	fiftyoneDegreesExampleFindOutMore(stdout, FIFTYONE_DEGREES_EXAMPLE_FILE);

	// Wait for a character to be pressed.
	fgetc(stdin);

	return 0;
}

#endif
