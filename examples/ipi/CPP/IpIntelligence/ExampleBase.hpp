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

#include <iostream>
#include <string>
#include <atomic>
#include <thread>

#include "../../../../src/common/textfile.h"
#include "../../../../src/ipi/EngineIpi.hpp"

#define THREAD_COUNT 4

static const char * const dataDir = "data/ip-intelligence";

static const char * const dataFileName = "51Degrees-LiteV41.ipi";

// The free ASN data file, far smaller than the Lite file, for the examples
// that any data file will do for.
static const char * const asnDataFileName = "51Degrees-IPIV4AsnIpiV41.ipi";

static const char * const ipAddressFileName = "evidence.yml";

using std::thread;
using namespace FiftyoneDegrees::Common;
using namespace FiftyoneDegrees::IpIntelligence;

namespace FiftyoneDegrees {
	namespace Examples {
		/**
		 * C++ IP Intelligence engine examples.
		 */
		namespace IpIntelligence {
			/**
			 * Base class extended by all IP Intelligence examples.
			 */
			class ExampleBase {
			public:
				/**
				 * Construct a new instance of the example to be run using the
				 * data pointer provided.
				 * @param data pointer to the data set in memory
				 * @param length of the data in bytes
				 * @param config to configure the engine with
				 * @param example the example's own source file, which the link in the
				 * warning about an old data file carries as its utm_content, or
				 * nullptr to leave the link out
				 * @param output stream to report the data file to, which is
				 * standard error for an example whose results go to standard
				 * output
				 */
				ExampleBase(
					::byte *data,
					fiftyoneDegreesFileOffset length,
					const std::shared_ptr<ConfigIpi> &config,
					const char *example = nullptr,
					FILE *output = stdout);
				
				/**
				 * Construct a new instance of the example to be run using the
				 * data file provided.
				 * @param dataFilePath path to the data file to use
				 * @param example the example's own source file, which the link in the
				 * warning about an old data file carries as its utm_content, or
				 * nullptr to leave the link out
				 * @param output stream to report the data file to, which is
				 * standard error for an example whose results go to standard
				 * output
				 */
				ExampleBase(
					const string& dataFilePath,
					const char *example = nullptr,
					FILE *output = stdout);
				
				/**
				 * Construct a new instance of the example to be run using the
				 * data file and configuration provided.
				 * @param dataFilePath path to the data file to use
				 * @param config to configure the engine with
				 * @param example the example's own source file, which the link in the
				 * warning about an old data file carries as its utm_content, or
				 * nullptr to leave the link out
				 * @param output stream to report the data file to, which is
				 * standard error for an example whose results go to standard
				 * output
				 */
				ExampleBase(
					const string& dataFilePath,
					const std::shared_ptr<ConfigIpi> &config,
					const char *example = nullptr,
					FILE *output = stdout);
				
				/**
				 * Dispose of anything created with the example.
				 */
				virtual ~ExampleBase();
				
				/**
				 * Run the example.
				 */
				virtual void run() = 0;
				
				/** Example mobile Ipv4 Address string */
				static const char *ipv4Address;
				
				/** Example desktop Ipv6 Address string */
				static const char *ipv6Address;

				/**
				 * Shown in place of a value for a property that the data file
				 * in use does not have. Every property the examples ask for is
				 * in the Enterprise data file.
				 */
				static const char *needsEnterprise;
				
				/**
				 * Reports the status of the data file initialization.
				 * @param status associated with the initialisation
				 * @param fileName used for initialisation
				 */
				static void reportStatus(fiftyoneDegreesStatusCode status,
										const char *fileName);

				/**
				 * Finds a file in the data folder, and downloads it first
				 * when it is missing and the data repository links to it.
				 * @param dataFolderName name of the folder to look in
				 * @param fileName name of the file to find
				 * @param destination memory to write the path of the file to
				 * @param size of the destination in bytes
				 * @return the status of the last search
				 */
				static fiftyoneDegreesStatusCode getFilePath(
					const char *dataFolderName,
					const char *fileName,
					char *destination,
					size_t size);

				/**
				 * The data file path set in the _51DEGREES_IPI_PATH
				 * environment variable.
				 * @return the path, or NULL when the variable is unset or
				 * empty
				 */
				static const char *getDataFilePathFromEnvironment();

				/**
				 * Copies a path, such as a command line argument, to the
				 * destination. A path too long for the destination is not
				 * copied, and a message saying so is written to standard
				 * error.
				 * @param source path to copy
				 * @param destination memory to copy the path to
				 * @param size of the destination in bytes
				 * @return the status of the copy
				 */
				static fiftyoneDegreesStatusCode copyPath(
					const char *source,
					char *destination,
					size_t size);

				/**
				 * Prints the "Find out more" section that every example
				 * ends with.
				 * @param example the example's own source file, which
				 * every link it prints carries as its utm_content
				 */
				static void findOutMore(const char *example);
			
			protected:
				/**
				 * True when the data file has the property. The free data
				 * files leave out the properties only the Enterprise data file
				 * has. The data file's own list is read, so the answer does not
				 * depend on the required properties.
				 * @param name of the property as the data file writes it
				 * @return true when the data file has the property
				 */
				bool hasProperty(const char *name) const;

				/**
				 * Says of each property the engine was asked for that the data
				 * file does not have that it needs the Enterprise data file, one
				 * line each, leaving out the properties the free data files hold.
				 */
				void reportEnterpriseProperties() const;

				/**
				 * On a free data file, says what the Enterprise data file adds
				 * and where to ask for a copy.
				 * @param contactUs link to the contact page, tagged with the
				 * example
				 */
				void offerEnterprise(const char *contactUs) const;

				/**
				 * Reports the data file the engine was created with, in the
				 * same words as the C examples, and warns when it is more than
				 * 28 days old. Called when the example is constructed, so that
				 * every example starts with it.
				 * @param example as given to the constructor
				 * @param output as given to the constructor
				 */
				void reportDataFile(const char *example, FILE *output) const;

				/**
				 * State containing the states for all threads running in a
				 * multi-threaded example .
				 */
				class SharedState {
				public:
					/**
					 * Construct a new shared state instance.
					 * @param engine pointer to the engine the threads should
					 * use
					 * @param ipAddressFilePath path to the YAML evidence file
					 */
					SharedState(EngineIpi *engine, const string &ipAddressFilePath);
				
					/**
					 * Starts threads that run the #processIpAddressesMulti
					 * method.
					 */
					void startThreads();
				
					/**
					 * Joins the threads and frees the memory occupied by the
					 * threads.
					 */
					void joinThreads();
				
					/**
					 * Processes all the IP Addresses in the file named in the
					 * shared state using the engine in the state using a single
					 * thread, and outputs the hash of the results.
					 */
					void processIpAddressesSingle();
				
					/**
					 * Calls the #processIpAddressesSingle method with the state,
					 * then increments the number of threads finished counter.
					 * @param state pointer to a ExampleBase::SharedState to use
					 */
					static void processIpAddressesMulti(void *state);
				
					EngineIpi *engine;            /**< Pointer to the engine */
					/** Number of threads that have finished their processing,
					counted atomically as the threads finish at the same time */
					std::atomic<long> threadsFinished{0};
					string ipAddressFilePath;      /**< Path to the IP Addresses to
																		process */
					thread threads[THREAD_COUNT];  /**< Pointers to the running
																			threads */
				};
				
				/**
				 * State for a single thread carrying out processing in order
				 * to store a hash of the results.
				 */
				class ThreadState {
				public:
					/**
					 * Construct a new thread state instance.
					 * @param engine pointer to the engine the thread should
					 * use
					 */
					ThreadState(EngineIpi *engine);
					EngineIpi *engine; /**< Pointer to the engine */
					int hashCode;       /**< Running hash code for the processing
													being carried out. This is used to verify the
													work carried out */
				};
				
				/**
				 * Get the hash code for all the values stored in the results
				 * instance.
				 * @param results instance to hash
				 * @return hash code for the results values
				 */
				static unsigned long getHashCode(ResultsIpi *results);
				
				/**
				 * Processes a IP Addresses string and hashes the results, adding
				 * to the hash in the thread state provided.
				 * @param ipAddress the IP Address to hash
				 * @param state pointer to a ExampleBase::ThreadState
				 */
				static void processIpAddress(const char *ipAddress, void *state);
				
				/** Configuration for the Engine */
				std::shared_ptr<ConfigIpi> config;
				/** Properties to initialise the Engine with */
				std::unique_ptr<RequiredPropertiesConfig> properties;
				/** The same properties, separated by commas */
				std::string propertyNames;
				/** IP Intelligence Engine used for the example */
				std::unique_ptr<EngineIpi> engine;
			
			private:
				/**
				 * Get the hash code for a string of characters.
				 * @param value the string to hash
				 * @return hash code for the string
				 */
				static unsigned long generateHash(unsigned char *value);
			};
		}  // namespace IpIntelligence
	}  // namespace Examples
}  // namespace FiftyoneDegrees
