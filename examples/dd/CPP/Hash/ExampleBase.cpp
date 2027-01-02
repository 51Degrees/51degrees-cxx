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

using namespace FiftyoneDegrees::Examples::Hash;

// HardwareVendor, HardwareName and DeviceType are only in the Enterprise data
// file. The examples ask for them to show what it adds.
const char *RequiredProperties =
	"ScreenPixelsWidth,IsMobile,BrowserName,PlatformName,PlatformVersion,"
	"HardwareVendor,HardwareName,DeviceType";

const char *ExampleBase::mobileUserAgent = (
	"Mozilla/5.0 (iPhone; CPU iPhone OS 7_1 like Mac OS X) "
	"AppleWebKit/537.51.2 (KHTML, like Gecko) Version/7.0 Mobile/11D167 "
	"Safari/9537.53");

const char *ExampleBase::desktopUserAgent = (
	"Mozilla/5.0 (Windows NT 6.3; WOW64; rv:41.0) "
	"Gecko/20100101 Firefox/41.0");

const char *ExampleBase::mediaHubUserAgent = (
	"Mozilla/5.0 (Linux; Android 4.4.2; X7 Quad Core "
	"Build/KOT49H) AppleWebKit/537.36 (KHTML, like Gecko) Version/4.0 "
	"Chrome/30.0.0.0 Safari/537.36");

const char* ExampleBase::uachPlatform = ("\"Windows\"");

const char* ExampleBase::uachPlatformVersion = ("\"14.0.0\"");

// The members own what they point to, so if the engine cannot be created the
// configuration and properties are still freed.
ExampleBase::ExampleBase(
	byte *data,
	long length,
	DeviceDetection::Hash::ConfigHash *config,
	const char *example) : config(config) {

	// Set the properties to be returned for each User-Agent.
	properties.reset(new RequiredPropertiesConfig(RequiredProperties));

	// Initialise the engine for device detection.
	engine.reset(new EngineHash(
		data,
		length,
		config,
		properties.get()));

	// Start with the data file in use and how old it is.
	reportDataFile(example);
}

ExampleBase::ExampleBase(
	string dataFilePath,
	DeviceDetection::Hash::ConfigHash *config,
	const char *example) : config(config) {

	// Set the properties to be returned for each User-Agent.
	properties.reset(new RequiredPropertiesConfig(RequiredProperties));

	// Initialise the engine for device detection.
	engine.reset(new EngineHash(
		dataFilePath,
		config,
		properties.get()));

	// Start with the data file in use and how old it is.
	reportDataFile(example);
}

ExampleBase::ExampleBase(string dataFilePath)
	: ExampleBase(dataFilePath, new DeviceDetection::Hash::ConfigHash()) { }

ExampleBase::~ExampleBase() = default;

void ExampleBase::reportStatus(
	fiftyoneDegreesStatusCode status,
	const char* fileName) {
	const char *message = fiftyoneDegreesStatusGetMessage(status, fileName);
	cout << message << "\n";
	fiftyoneDegreesFree((void*)message);
}

fiftyoneDegreesStatusCode ExampleBase::getFilePath(
	const char* dataFolderName,
	const char* fileName,
	char* destination,
	size_t size) {
	return fiftyoneDegreesExampleGetFilePath(
		dataFolderName,
		fileName,
		destination,
		size);
}

bool ExampleBase::hasProperty(const char *name) const {
	Collection<string, PropertyMetaData> *fileProperties =
		engine->getMetaData()->getProperties();
	PropertyMetaData *property = fileProperties->getByKey(name);
	bool found = property != nullptr;
	delete property;
	delete fileProperties;
	return found;
}

void ExampleBase::reportEnterpriseProperties() const {
	const std::string names = RequiredProperties;
	size_t start = 0;
	while (start <= names.size()) {
		size_t end = names.find(',', start);
		if (end == std::string::npos) {
			end = names.size();
		}
		size_t first = names.find_first_not_of(' ', start);
		size_t last = names.find_last_not_of(' ', end - 1);
		if (first != std::string::npos && first < end &&
			last != std::string::npos && last >= first) {
			const std::string name = names.substr(first, last - first + 1);
			if (!hasProperty(name.c_str())) {
				cout << name << " " <<
					FIFTYONE_DEGREES_EXAMPLE_NEEDS_ENTERPRISE << ".\n";
			}
		}
		start = end + 1;
	}
}

void ExampleBase::offerEnterprise(const char *contactUs) const {
	if (engine->getProduct().rfind("Lite", 0) == 0) {
		cout << "\nThis example is using the free Lite data file. The "
			"Enterprise data file adds many more properties, such as "
			"HardwareVendor, HardwareName and DeviceType. Contact us for a "
			"copy at " << contactUs << "\n";
	}
}

void ExampleBase::reportDataFile(const char *example) const {
	const Date published = engine->getPublishedTime();
	const fiftyoneDegreesDate date = {
		(int16_t)published.getYear(),
		(byte)published.getMonth(),
		(byte)published.getDay() };
	cout.flush();
	fiftyoneDegreesExampleReportDataFile(
		stdout,
		engine->getProduct().c_str(),
		date,
		engine->getDataFilePath().c_str(),
		example);
}

unsigned long ExampleBase::generateHash(unsigned char *value) {
	unsigned long hashCode = 5381;
	int i = *value++;
	while (i != 0) {
		hashCode = ((hashCode << 5) + hashCode) + i;
		i = *value++;
	}
	return hashCode;
}

void ExampleBase::processUserAgent(
	const char *userAgent,
	void *state) {
	ThreadState *thread = (ThreadState*)state;

	std::unique_ptr<DeviceDetection::Hash::ResultsHash> results(
		thread->engine->process(userAgent));

	thread->hashCode ^= getHashCode(results.get());
}

void ExampleBase::SharedState::processUserAgentsSingle() {
	char userAgent[500] = "";
	ThreadState thread(engine);
	fiftyoneDegreesExampleUserAgentsIterate(
		userAgentFilePath.c_str(),
		userAgent,
		sizeof(userAgent),
		&thread,
		processUserAgent);
	printf("Finished with hash code '%i'\r\n", thread.hashCode);
}

void ExampleBase::SharedState::processUserAgentsMulti(void *state) {
	SharedState *shared = (SharedState*)state;
	shared->processUserAgentsSingle();
	shared->threadsFinished++;
}

void ExampleBase::SharedState::startThreads() {
	int i;
	for (i = 0; i < THREAD_COUNT; i++) {
		threads[i] = thread(processUserAgentsMulti, this);
	}
}

void ExampleBase::SharedState::joinThreads() {
	int i;
	for (i = 0; i < THREAD_COUNT; i++) {
		threads[i].join();
	}
}

ExampleBase::SharedState::SharedState(
	DeviceDetection::Hash::EngineHash *engine,
	string userAgentFilePath) {
	this->engine = engine;
	this->userAgentFilePath = userAgentFilePath;
}

ExampleBase::ThreadState::ThreadState(
	DeviceDetection::Hash::EngineHash *engine) {
	this->engine = engine;
	this->hashCode = 0;
}