/* *********************************************************************
 * This Original Work is copyright of 51 Degrees Mobile Experts Limited.
 * Copyright 2026 51 Degrees Mobile Experts Limited, Davidson House,
 * Forbury Square, Reading, Berkshire, United Kingdom RG1 3EU.
 *
 * This Original Work is the subject of the following patents and patent
 * applications, owned by 51 Degrees Mobile Experts Limited of 5 Charlotte
 * Close, Caversham, Reading, Berkshire, United Kingdom RG4 7BY:
 * European Patent No. 3438848; and
 * United States Patent No. 10,482,175.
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

#ifndef FIFTYONE_DEGREES_HASH_INCLUDED
#define FIFTYONE_DEGREES_HASH_INCLUDED

/**
 * @ingroup FiftyOneDegreesHash
 * @defgroup FiftyOneDegreesHashApi Hash
 *
 * All the functions specific to the Hash device detection API.
 * @{
 */

#if !defined(DEBUG) && !defined(_DEBUG) && !defined(NDEBUG)
#define NDEBUG
#endif

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <math.h>
#include <time.h>
#include <ctype.h>
#include <assert.h>
#ifdef _MSC_VER
#include <windows.h>
#endif
#include "../../common/common.h"
#include "../../common/data.h"
#include "../../common/exceptions.h"
#include "../../common/threading.h"
#include "../../common/file.h"
#include "../../common/collection.h"
#include "../../common/evidence.h"
#include "../../common/list.h"
#include "../../common/resource.h"
#include "../../common/properties.h"
#include "../../common/status.h"
#include "../../common/date.h"
#include "../../common/pool.h"
#include "../../common/component.h"
#include "../../common/property.h"
#include "../../common/value.h"
#include "../../common/profile.h"
#include "../../common/overrides.h"
#include "../../common/json.h"

#include "../config-dd.h"
#include "../dataset-dd.h"
#include "../results-dd.h"
#include "graph.h"

/**
 * Default value for the concurrency used in the default configurations, where
 * 0 is one operation for each processor the system has.
 */
#ifndef FIFTYONE_DEGREES_CACHE_CONCURRENCY
#ifndef FIFTYONE_DEGREES_NO_THREADING
#define FIFTYONE_DEGREES_CACHE_CONCURRENCY 0
#else
#define FIFTYONE_DEGREES_CACHE_CONCURRENCY 1
#endif
#endif

/**
 * Evidence key for GetHighEntropyValues base 64 encoded JSON data.
 */
#ifndef FIFTYONE_DEGREES_EVIDENCE_HIGH_ENTROPY_VALUES
#define FIFTYONE_DEGREES_EVIDENCE_HIGH_ENTROPY_VALUES \
	(FIFTYONE_DEGREES_COMMON_COOKIE_PREFIX \
	"gethighentropyvalues")
#endif

/**
 * Evidence key for Structured User Agents (SUA) JSON data.
 */
#ifndef FIFTYONE_DEGREES_EVIDENCE_STRUCTURED_USER_AGENT
#define FIFTYONE_DEGREES_EVIDENCE_STRUCTURED_USER_AGENT \
	(FIFTYONE_DEGREES_COMMON_COOKIE_PREFIX \
	"structureduseragent")
#endif

 /**
  * Evidence key for Structured User Agents (SUA) JSON data.
  */
#ifndef FIFTYONE_DEGREES_EVIDENCE_DEVICE_ID
#define FIFTYONE_DEGREES_EVIDENCE_DEVICE_ID \
	(FIFTYONE_DEGREES_COMMON_COOKIE_PREFIX \
	"deviceId")
#endif

/**
 * DATA STRUCTURES
 */

/**
 * Enum used to indicate which method was used to find a match for the evidence
 * provided.
 */
typedef enum e_fiftyone_degrees_hash_match_method {
	FIFTYONE_DEGREES_HASH_MATCH_METHOD_NONE,
	FIFTYONE_DEGREES_HASH_MATCH_METHOD_PERFORMANCE,
	FIFTYONE_DEGREES_HASH_MATCH_METHOD_COMBINED,
	FIFTYONE_DEGREES_HASH_MATCH_METHOD_PREDICTIVE,
	FIFTYONE_DEGREES_HASH_MATCH_METHODS_LENGTH /**< The length of the enum */
} fiftyoneDegreesHashMatchMethod;

/** Dataset header containing information about the dataset. */
#pragma pack(push, 1)
typedef struct fiftyoneDegrees_hash_dataset_header_t {
	const int32_t versionMajor; /**< Major version of the data file loaded */
	const int32_t versionMinor; /**< Minor version of the data file loaded */
	const int32_t versionBuild; /**< Build version of the data file loaded */
	const int32_t versionRevision; /**< Revision version of the data file 
								   loaded */
	const byte tag[16]; /**< Unique data file tag */
	const byte exportTag[16]; /**< Tag identifying the data file export */
	const int32_t copyrightOffset; /**< Offset of the copyright string in the 
								   strings collection */
	const int16_t age; /**< Age of the data set format */
	const int32_t minUserAgentCount; /**< Minimum count for a User-Agent to be 
									 included in the data file export */
	const int32_t nameOffset; /**< Offset of the data file name in the strings 
							  collection */
	const int32_t formatOffset; /**< Offset of the data file format in the 
								strings collection */
	const fiftyoneDegreesDate published; /**< Date when the data file was 
										 published */
	const fiftyoneDegreesDate nextUpdate; /**< Date when the next data file 
										  will be available */
	const fiftyoneDegreesCollectionHeader strings; /**< Size and location of
												   the strings collection */
	const fiftyoneDegreesCollectionHeader components; /**< Size and location of
													  the components collection */
	const fiftyoneDegreesCollectionHeader maps; /**< Size and location of the
												maps collection */
	const fiftyoneDegreesCollectionHeader properties; /**< Size and location of
													  the properties collection */
	const fiftyoneDegreesCollectionHeader values; /**< Size and location of the
												  values collection */
	const fiftyoneDegreesCollectionHeader profiles; /**< Size and location of
													the profiles collection */
	const fiftyoneDegreesCollectionHeader rootNodes; /**< Root nodes which
													 point to the start of each
													 graph used in detection */
	const fiftyoneDegreesCollectionHeader nodes; /**< Size and location of the
												 nodes collection */
	const fiftyoneDegreesCollectionHeader profileOffsets; /**< Size and
														  location of the
														  profile offsets
														  collection */
} fiftyoneDegreesDataSetHashHeader;
#pragma pack(pop)

/**
 * Hash specific configuration structure. This extends the
 * #fiftyoneDegreesConfigDeviceDetection structure by adding collection
 * configurations and options for the allowable drift and difference.
 */
typedef struct fiftyone_degrees_config_hash_t {
	fiftyoneDegreesConfigDeviceDetection b; /**< Base configuration */
	fiftyoneDegreesCollectionConfig strings; /**< Strings collection config */
	fiftyoneDegreesCollectionConfig components; /**< Components collection
												config */
	fiftyoneDegreesCollectionConfig maps; /**< Maps collection config */
	fiftyoneDegreesCollectionConfig properties; /**< Properties collection
												config */
	fiftyoneDegreesCollectionConfig values; /**< Values collection config */
	fiftyoneDegreesCollectionConfig profiles; /**< Profiles collection config */
	fiftyoneDegreesCollectionConfig rootNodes; /**< Root nodes collection
											   config */
	fiftyoneDegreesCollectionConfig nodes; /**< Nodes collection config */
	fiftyoneDegreesCollectionConfig profileOffsets; /**< Profile offsets
													collection config */
	int32_t difference; /**< The maximum difference to allow when matching
						hashes. If the difference is exceeded, the result is
						considered invalid and values will not be returned. By
						default this is 0. The search for a match with a
						difference or a drift ends without one after a fixed
						amount of work for each component. The component's
						headers are only matched exactly after that. */
	int32_t drift; /**< The maximum drift to allow when matching hashes. If the
				   drift is exceeded, the result is considered invalid and
				   values will not be returned. By default this is 0. The
				   search ends as it does for the difference. */
	bool usePerformanceGraph; /**< True if the performance optimized graph
							  should be used for processing. */
	bool usePredictiveGraph; /**< True if the predictive optimized graph should
							 be used for processing. */
    bool traceRoute; /**< True if the route through each graph should be traced
                     during processing. The trace can then be printed to debug
                     the matching after the fact. Note that this option is only
                     considered when compiled in debug mode. */
	/**
	 * When true, and the required properties are some but not all of the
	 * properties in the data file, only the data they read is loaded into
	 * memory. That is the values of the required properties and the strings
	 * those values use, in whole records, with the rest of the values and
	 * strings read from the file when needed with no cache. Other collections,
	 * including the profiles and nodes every lookup walks, follow their own
	 * settings. It has no effect when no property or every property is
	 * required, or when allInMemory is true. True in the HighPerformance
	 * configuration only.
	 *
	 * IP Intelligence also has defaultValuesInMemory. Device Detection does
	 * not, because a Hash lookup uses no default value, and a property that a
	 * profile has no value for returns no value.
	 */
	bool loadRequiredPropertiesOnly;
} fiftyoneDegreesConfigHash;

/**
 * Data structure containing the root nodes for the combination of an evidence
 * item and a component. It is packed as the data file holds it, so its
 * members can be read at any address.
 */
#pragma pack(push, 1)
typedef struct fiftyone_degrees_hash_rootnodes_t {
	uint32_t performanceNodeOffset; /**< Offset in the nodes collection of the
                                    root node for the performance graph. */
	uint32_t predictiveNodeOffset; /**< Offset in the nodes collection of the
                                   root node for the predictive graph. */
} fiftyoneDegreesHashRootNodes;
#pragma pack(pop)

/**
 * Index from each value of the properties named when the data set is
 * initialised to the profiles holding it, so those profiles are found without
 * reading every profile.
 *
 * Property i is the first in the properties collection named names[i]. Each
 * of its values has a key, from firstKeys[i] to firstKeys[i + 1] - 1, in the
 * order of the values collection from firstValueIndexes[i]. The profiles
 * holding the value with key k are profiles[starts[k]] to
 * profiles[starts[k + 1] - 1]. Each is a position in the profile offsets
 * collection, in ascending order, which is the order of the profiles in the
 * data file.
 */
typedef struct fiftyone_degrees_hash_value_profiles_t {
	uint32_t propertiesCount; /**< Number of properties named */
	uint32_t keysCount; /**< Number of values with a key */
	uint32_t profilesCount; /**< Number of entries in profiles */
	const char **names; /**< Copy of each name the caller gave, in the order
	                        given, without nulls or repeats */
	uint32_t *propertyIndexes; /**< Index in the properties collection of each
	                               property, or UINT32_MAX when the data file
	                               has no property of the name */
	uint32_t *firstValueIndexes; /**< Index in the values collection of the
	                                 first value of each property */
	uint32_t *firstKeys; /**< Key of the first value of each property, then
	                         keysCount */
	uint32_t *starts; /**< Position in profiles of the first profile of each
	                      key, then profilesCount */
	uint32_t *profiles; /**< Positions in the profile offsets collection */
} fiftyoneDegreesHashValueProfiles;

/**
 * Data set structure containing all the components used for detections.
 * This should predominantly be used through a #fiftyoneDegreesResourceManager
 * pointer to maintain a safe reference. If access the data set is needed then
 * a safe reference can be fetched and released with the
 * #fiftyoneDegreesDataSetHashGet and #fiftyoneDegreesDataSetHashRelease
 * methods. This extends the #fiftyoneDegreesDataSetDeviceDetection
 * structure to add Hash specific collections an create a complete data set.
 */
typedef struct fiftyone_degrees_dataset_hash_t {
	fiftyoneDegreesDataSetDeviceDetection b; /**< Base data set */
	const fiftyoneDegreesDataSetHashHeader header; /**< Dataset header */
	const fiftyoneDegreesConfigHash config; /**< Copy of the configuration */
	fiftyoneDegreesCollection *strings; /**< Collection of all strings */
	fiftyoneDegreesCollection *components; /**< Collection of all components */
	fiftyoneDegreesList componentsList; /**< List of component items from the
										components collection */
	fiftyoneDegreesHeaderPtrs** componentHeaders; /**< Array of headers for 
												  each component index */
	bool *componentsAvailable; /**< Array of flags indicating if there are
							   any properties available for the component with
							   the matching index in componentsList */
	uint32_t componentsAvailableCount; /**< Number of components with 
									   properties */
	fiftyoneDegreesCollection *maps; /**< Collection data file maps */
	fiftyoneDegreesCollection *properties; /**< Collection of all properties */
	fiftyoneDegreesCollection *values; /**< Collection of all values */
	fiftyoneDegreesCollection *profiles; /**< Collection of all profiles */
	fiftyoneDegreesCollection *rootNodes; /**< Collection of all root nodes */
	fiftyoneDegreesCollection *nodes; /**< Collection of all hash nodes */
	fiftyoneDegreesCollection *profileOffsets; /**< Collection of all offsets
											   to profiles in the profiles
											   collection */
	fiftyoneDegreesHashValueProfiles *valueProfiles; /**< Profiles holding each
	                                                 value of the properties
	                                                 named to index, or NULL
	                                                 when none were named */
} fiftyoneDegreesDataSetHash;

/** @cond FORWARD_DECLARATIONS */
typedef struct fiftyone_degrees_result_hash_t fiftyoneDegreesResultHash;
/** @endcond */

/**
 * Singular User-Agent result returned by a Hash process method. This
 * extends the #fiftyoneDegreesResultUserAgent structure by adding some Hash
 * specific metrics.
 */
typedef struct fiftyone_degrees_result_hash_t {
	fiftyoneDegreesResultUserAgent b; /**< Base User-Agent result */
	uint32_t *profileOffsets; /**< Array of profile offsets where the index is 
							  the component index */
	bool *profileIsOverriden; /**< Array of boolean flags indicating whether
							  the result profile offset at the same index is
							  one which has been overridden */
	fiftyoneDegreesHashMatchMethod method; /**< The method used to provide
											  the match result */ 
	int32_t iterations; /**< Number of iterations required to get the device
						offset */
	int32_t difference; /**< The total difference in hash code values between
						the matched substring and the actual substring */
	int32_t drift; /**< The maximum drift for a matched substring from the
				   character position where it was expected to be found */
	int32_t matchedNodes; /**< The number of hashes matched in the User-Agent */
	byte componentIndex; /**< Index of the component the result was taken for
						 when the results were populated, or UINT8_MAX if
						 none */
    fiftyoneDegreesGraphTraceNode* trace; /**< The graph trace constructed
                                          during processing if the option was
                                          enabled (and the executable was
                                          compiled in debug mode). This can be
                                          printed using the
                                          fiftyoneDegreesGraphTraceGet method */
} fiftyoneDegreesResultHash;

/**
 * Macro defining the common members of a Hash result.
 */
#define FIFTYONE_DEGREES_RESULTS_HASH_MEMBERS \
	fiftyoneDegreesResultsDeviceDetection b; /**< Base results */ \
	fiftyoneDegreesCollectionItem propertyItem; /**< Property for the current
												request */ \
	fiftyoneDegreesList values; /**< List of value items when results are
								fetched */ \
	fiftyoneDegreesEvidenceKeyValuePairArray *evidence; /**< Copy of the
														evidence the results
														were populated from,
														kept for the walks on
														first reads when no
														properties were named.
														Its pairs and the text
														of their keys and
														values follow the
														array in the same
														memory */ \
	size_t evidenceBytes; /**< Number of bytes allocated for evidence */ \
	int evidencePrefixes; /**< The walks' prefixes that some pair of the
						  evidence has, so that a walk can skip the others */ \
	bool profileIdsOverridden; /**< True if the evidence overrode the profile
							   of a component, so that a walk applies the
							   overrides again */

FIFTYONE_DEGREES_ARRAY_TYPE(
	fiftyoneDegreesResultHash,
	FIFTYONE_DEGREES_RESULTS_HASH_MEMBERS)

/**
 * Array of Hash results used to easily access and track the size of the
 * array.
 *
 * The results are used by one thread at a time, because reading a value
 * writes into the results, and when no properties were named the first read
 * of a property of a component walks the component's graph. Different results
 * can be used on different threads at once, and the resource manager can be
 * shared, unless the library is compiled with FIFTYONE_DEGREES_NO_THREADING.
 */
typedef fiftyoneDegreesResultHashArray fiftyoneDegreesResultsHash;

/**
 * DETECTION CONFIGURATIONS
 */

/**
 * Configuration to be used where the data set is being created using a buffer
 * in memory and concepts like caching are not required. The concurrency
 * setting is ignored as there are no critical sections with this configuration.
 * In this configuration, only the performance optimised graph is enabled for
 * processing to give the fastest operation.
 */
EXTERNAL_VAR fiftyoneDegreesConfigHash fiftyoneDegreesHashInMemoryConfig;

/**
 * Highest performance configuration. Loads all the data into memory and does
 * not maintain a connection to the source data file used to build the data
 * set. The concurrency setting is ignored as there are no critical sections
 * with this configuration.
 * In this configuration, only the performance optimised graph is enabled for
 * processing to give the fastest operation.
 *
 * It sets loadRequiredPropertiesOnly, so when the required properties name
 * some but not all of the properties in the data file, only the values they
 * read and the strings those values use are kept in memory, and the rest of
 * the values and strings read from the data file.
 */
EXTERNAL_VAR fiftyoneDegreesConfigHash fiftyoneDegreesHashHighPerformanceConfig;

/**
 * Low memory configuration. A connection is maintained to the source data file
 * used to build the data set and used to load data into memory when required.
 * No caching is used resulting in the lowest memory footprint at the expense
 * of performance. The concurrency of each collection must be set to the
 * maximum number of concurrent operations to optimize file reads.
 * In this configuration, both the performance and predictive graphs are
 * enabled, as performance is not as big of a concern in this configuration, so
 * falling back to the more predictive graph if nothing is found on the first
 * pass can be afforded.
 */
EXTERNAL_VAR fiftyoneDegreesConfigHash fiftyoneDegreesHashLowMemoryConfig;

/**
 * Uses caching to balance memory usage and performance. A connection is
 * maintained to the source data file to load data into caches when required.
 * As the cache is loaded, memory will increase until the cache capacity is
 * reached. The components, maps, properties and root nodes are held in memory.
 * The concurrency of each collection must be set to the maximum number of
 * concurrent operations to optimize file reads. This is the default
 * configuration.
 * In this configuration, both the performance and predictive graphs are
 * enabled, as performance is not as big of a concern in this configuration, so
 * falling back to the more predictive graph if nothing is found on the first
 * pass can be afforded.
 */
EXTERNAL_VAR fiftyoneDegreesConfigHash fiftyoneDegreesHashBalancedConfig;

/**
 * Balanced configuration modified to create a temporary file copy of the
 * source data file to avoid locking the source data file.
 * In this configuration, both the performance and predictive graphs are
 * enabled, as performance is not as big of a concern in this configuration, so
 * falling back to the more predictive graph if nothing is found on the first
 * pass can be afforded.
 */
EXTERNAL_VAR fiftyoneDegreesConfigHash fiftyoneDegreesHashBalancedTempConfig;

/**
 * Default detection configuration. This configures the data set to not create
 * a temp file, make no allowance for drift and difference and record the
 * matched User-Agent substrings.
 * In this configuration, both the performance and predictive graphs are
 * enabled, as performance is not as big of a concern in this configuration, so
 * falling back to the more predictive graph if nothing is found on the first
 * pass can be afforded.
 */
EXTERNAL_VAR fiftyoneDegreesConfigHash fiftyoneDegreesHashDefaultConfig;

/**
 * EXTERNAL METHODS
 */

/**
 * Gets the total size in bytes which will be allocated when intialising a
 * Hash resource and associated manager with the same parameters. If any of
 * the configuration options prevent the memory from being constant (i.e. more
 * memory may be allocated at process time) then zero is returned.
 * @param config configuration for the operation of the data set, or NULL if
 * default detection configuration is required
 * @param properties the properties that will be consumed from the data set, or
 * NULL if all available properties in the Hash data file should be available
 * for consumption
 * @param fileName the full path to a file with read permission that contains
 * the Hash data set
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return the total number of bytes needed to initialise a Hash resource
 * and associated manager with the configuration provided or zero
 */
EXTERNAL size_t fiftyoneDegreesHashSizeManagerFromFile(
	fiftyoneDegreesConfigHash *config,
	fiftyoneDegreesPropertiesRequired *properties,
	const char *fileName,
	fiftyoneDegreesException *exception);

/**
 * Initialises the resource manager with a Hash data set resource populated
 * from the Hash data file referred to by fileName. Configures the data set
 * to operate using the configuration set in detection, collection and
 * properties.
 * @param manager the resource manager to manager the share data set resource
 * @param config configuration for the operation of the data set, or NULL if
 * default detection configuration is required
 * @param properties the properties that will be consumed from the data set, or
 * NULL if all available properties in the Hash data file should be available
 * for consumption
 * @param fileName the full path to a file with read permission that contains
 * the Hash data set
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return the status associated with the data set resource assign to the
 * resource manager. Any value other than #FIFTYONE_DEGREES_STATUS_SUCCESS
 * means the data set was not created and the resource manager can not be used.
 */
EXTERNAL fiftyoneDegreesStatusCode
fiftyoneDegreesHashInitManagerFromFile(
	fiftyoneDegreesResourceManager *manager,
	fiftyoneDegreesConfigHash *config,
	fiftyoneDegreesPropertiesRequired *properties,
	const char *fileName,
	fiftyoneDegreesException *exception);

/**
 * Initialises the resource manager as #fiftyoneDegreesHashInitManagerFromFile
 * does, and indexes the profiles holding each value of the properties named,
 * so that #fiftyoneDegreesHashIterateProfilesForPropertyAndValue and
 * #fiftyoneDegreesHashGetProfileIdsForPropertyAndValue find them without
 * reading every profile. A property is indexed whether or not it is required,
 * and whatever the configuration. A reload indexes the same names again.
 * @param manager the resource manager to manage the shared data set resource
 * @param config configuration for the operation of the data set, or NULL if
 * default detection configuration is required
 * @param properties the properties that will be consumed from the data set, or
 * NULL if all available properties in the Hash data file should be available
 * for consumption
 * @param fileName the full path to a file with read permission that contains
 * the Hash data set
 * @param indexedProperties names of the properties to index, matched exactly,
 * or NULL to index none. Null names and repeats are ignored, and a name the
 * data file has no property of indexes nothing. The names are copied
 * @param indexedPropertiesCount number of names in indexedProperties
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return the status associated with the data set resource assigned to the
 * resource manager. Any value other than #FIFTYONE_DEGREES_STATUS_SUCCESS
 * means the data set was not created and the resource manager can not be used.
 */
EXTERNAL fiftyoneDegreesStatusCode
fiftyoneDegreesHashInitManagerFromFileWithIndexedProperties(
	fiftyoneDegreesResourceManager *manager,
	fiftyoneDegreesConfigHash *config,
	fiftyoneDegreesPropertiesRequired *properties,
	const char *fileName,
	const char **indexedProperties,
	int indexedPropertiesCount,
	fiftyoneDegreesException *exception);

/**
 * Gets the total size in bytes which will be allocated when intialising a
 * Hash resource and associated manager with the same parameters. If any of
 * the configuration options prevent the memory from being constant (i.e. more
 * memory may be allocated at process time) then zero is returned.
 * @param config configuration for the operation of the data set, or NULL if
 * default detection configuration is required
 * @param properties the properties that will be consumed from the data set, or
 * NULL if all available properties in the Hash data file should be available
 * for consumption
 * @param memory pointer to continuous memory containing the Hash data set,
 * which stays with the caller
 * @param size the number of bytes that make up the Hash data set
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h. Holds the status if the data set could
 * not be initialised, for example from memory that is short or rejected, and
 * the number returned then means nothing.
 * @return the total number of bytes needed to initialise a Hash resource
 * and associated manager with the configuration provided or zero
 */
EXTERNAL size_t fiftyoneDegreesHashSizeManagerFromMemory(
	fiftyoneDegreesConfigHash *config,
	fiftyoneDegreesPropertiesRequired *properties,
	void *memory,
	long size,
	fiftyoneDegreesException *exception);

/**
 * Initialises the resource manager with a Hash data set resource populated
 * from the Hash data set pointed to by the memory parameter. Configures the
 * data set to operate using the configuration set in detection and properties.
 * @param manager the resource manager to manager the share data set resource
 * @param config configuration for the operation of the data set, or NULL if
 * default detection configuration is required
 * @param properties the properties that will be consumed from the data set, or
 * NULL if all available properties in the Hash data file should be available
 * for consumption
 * @param memory pointer to continuous memory containing the Hash data set. If
 * the data set is not created the memory stays with the caller, even if the
 * configuration says to free it
 * @param size the number of bytes that make up the Hash data set
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return the status associated with the data set resource assign to the
 * resource manager. Any value other than #FIFTYONE_DEGREES_STATUS_SUCCESS
 * means the data set was not created and the resource manager can not be used.
 */
EXTERNAL fiftyoneDegreesStatusCode
fiftyoneDegreesHashInitManagerFromMemory(
	fiftyoneDegreesResourceManager *manager,
	fiftyoneDegreesConfigHash *config,
	fiftyoneDegreesPropertiesRequired *properties,
	void *memory,
	long size,
	fiftyoneDegreesException *exception);

/**
 * Initialises the resource manager as
 * #fiftyoneDegreesHashInitManagerFromMemory does, and indexes the profiles
 * holding each value of the properties named, as
 * #fiftyoneDegreesHashInitManagerFromFileWithIndexedProperties does.
 * @param manager the resource manager to manage the shared data set resource
 * @param config configuration for the operation of the data set, or NULL if
 * default detection configuration is required
 * @param properties the properties that will be consumed from the data set, or
 * NULL if all available properties in the Hash data file should be available
 * for consumption
 * @param memory pointer to continuous memory containing the Hash data set. If
 * the data set is not created the memory stays with the caller, even if the
 * configuration says to free it
 * @param size the number of bytes that make up the Hash data set
 * @param indexedProperties names of the properties to index, matched exactly,
 * or NULL to index none. Null names and repeats are ignored, and a name the
 * data file has no property of indexes nothing. The names are copied
 * @param indexedPropertiesCount number of names in indexedProperties
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return the status associated with the data set resource assigned to the
 * resource manager. Any value other than #FIFTYONE_DEGREES_STATUS_SUCCESS
 * means the data set was not created and the resource manager can not be used.
 */
EXTERNAL fiftyoneDegreesStatusCode
fiftyoneDegreesHashInitManagerFromMemoryWithIndexedProperties(
	fiftyoneDegreesResourceManager *manager,
	fiftyoneDegreesConfigHash *config,
	fiftyoneDegreesPropertiesRequired *properties,
	void *memory,
	long size,
	const char **indexedProperties,
	int indexedPropertiesCount,
	fiftyoneDegreesException *exception);

/**
 * Processes the evidence value pairs in the evidence collection and
 * populates the result in the results structure.
 *
 * The result shape is a deterministic function of the data set, not of how
 * many evidence pairs are supplied. One result item is produced per available
 * component (results->count == componentsAvailableCount when every available
 * component resolves from the evidence, as it does for a User-Agent). Adding a
 * redundant, lower-precedence pair that resolves to the same value (for
 * example both 'query.user-agent' and 'header.user-agent') therefore does not
 * change the number or layout of result items. This is the single detection
 * entry point; ResultsHashFromUserAgent is a thin wrapper over it.
 *
 * Each available component with evidence for one of its headers takes a
 * result, in component order. When the caller named the properties the data
 * set was created with, the graph of each of those components is walked here,
 * so no read walks a graph and the results keep no copy of the evidence.
 * Otherwise no graph is walked here. The evidence is copied into the results,
 * and a component's graph is walked the first time one of its properties is
 * read. A device id in the evidence sets every profile here, and profile
 * overrides and default profiles are applied as they are once every graph has
 * been walked, so the answers do not depend on what is read first. The
 * evidence can be freed once this returns. Code that reads the result items
 * directly, such as their match metrics, calls
 * #fiftyoneDegreesResultsEvaluateAll first.
 *
 * The 'query' and 'cookie' evidence key prefixes are used to get values which
 * dynamically override values returned from device detection. 'query' prefixes 
 * are also used in preference to 'header' for HTTP header values that are 
 * provided by the application rather than the calling device.
 * 'query.51D_deviceId' special evidence key has the highest priority and
 * allows to retrieve the designated device by its 'deviceId'.
 * 'deviceId' value is obtained as a property in the device detection results
 * and may be stored and used later to retrieve the same device.
 * In case provided 'query.51D_deviceId' value is invalid or does not match any
 * device the other provided evidence will be considered.
 * @param results preallocated results structure to populate containing a
 *                pointer to an initialised resource manager
 * @param evidence to process containing parsed or unparsed values
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 */
EXTERNAL void fiftyoneDegreesResultsHashFromEvidence(
	fiftyoneDegreesResultsHash *results,
	fiftyoneDegreesEvidenceKeyValuePairArray *evidence,
	fiftyoneDegreesException *exception);

/**
 * Process a single User-Agent and populate the device offsets in the results
 * structure.
 *
 * This is a thin convenience wrapper: the User-Agent is wrapped in a
 * single 'header.user-agent' evidence pair and passed to
 * #fiftyoneDegreesResultsHashFromEvidence, so the result shape is identical
 * to processing the same User-Agent as evidence (one item per available
 * component, not a single coalesced item). The User-Agent can be freed once
 * this returns, as the results either walk every graph they need with it here
 * or copy it.
 * @param results preallocated results structure to populate
 * @param userAgent string to process
 * @param userAgentLength of the User-Agent string
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 */
EXTERNAL void fiftyoneDegreesResultsHashFromUserAgent(
	fiftyoneDegreesResultsHash *results,
	const char* userAgent,
	size_t userAgentLength,
	fiftyoneDegreesException *exception);

/**
 * Process a single Device Id and populate the device offsets in the results
 * structure. Any component still to be walked from an earlier population of
 * the results is walked first, so the device id's profiles replace what the
 * walk sets.
 * @param results preallocated results structure to populate
 * @param deviceId string to process
 * @param deviceIdLength of the deviceId string
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return number of profiles that were valid in the device id provided.
 */
EXTERNAL int fiftyoneDegreesResultsHashFromDeviceId(
	fiftyoneDegreesResultsHash *results,
	const char* deviceId,
	size_t deviceIdLength,
	fiftyoneDegreesException *exception);

/**
 * Allocates a results structure containing a reference to the Hash data set
 * managed by the resource manager provided. The referenced data set will be
 * kept active until the results structure is freed. The number of results 
 * allocated might be bigger to hold additional values returned from internal
 * process. e.g. Client Hints support.
 * @param manager pointer to the resource manager which manages a Hash data
 * set
 * @param userAgentCapacity deprecated and ignored. Retained only so that
 * integrations built against the pre-4.5 API (e.g. the HAProxy 51degrees
 * addon, which still passes it) continue to compile unchanged. Results are
 * now sized by the number of components determined at initialisation.
 * @param overridesCapacity 0 to disable overrides, any other number to
 * enable them. The list is sized at one more than the number of properties
 * the data set allows evidence to override, which is as many as a set of
 * results can need with the value webbotauth.h sets, or at this number where
 * that is larger, so a caller processing evidence does not have to work the
 * size out for itself.
 * @return newly created results structure
 */
EXTERNAL fiftyoneDegreesResultsHash* fiftyoneDegreesResultsHashCreate(
	fiftyoneDegreesResourceManager *manager,
	uint32_t userAgentCapacity,
	uint32_t overridesCapacity);

/**
 * Frees the results structure created by the
 * #fiftyoneDegreesResultsHashCreate method. When freeing, the reference to
 * the Hash data set resource is released.
 * @param results pointer to the results structure to release
 */
EXTERNAL void fiftyoneDegreesResultsHashFree(
	fiftyoneDegreesResultsHash* results);

/**
 * Gets whether or not the results provided contain valid values for the
 * property index provided.
 * When no properties were named, the first read of a property of a component
 * walks the component's graph, unless the property has an override value or
 * the evidence overrides the component's profile. A failure to read the graph
 * from the data file is reported by that read, and the component is not walked
 * again until the results are next populated, so its properties then read as
 * if it had no profile.
 * @param results pointer to the results to check
 * @param requiredPropertyIndex index of the property in the names given
 * when the data set was created, which a reload does not change. With no
 * names given it is the index in the available properties, which a reload
 * can change, so look it up from the name for each data set
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return true if there are valid values in the results for the property index
 * provided
 */
EXTERNAL bool fiftyoneDegreesResultsHashGetHasValues(
	fiftyoneDegreesResultsHash* results,
	int requiredPropertyIndex,
	fiftyoneDegreesException *exception);

/**
 * Gets the reason why a results does not contain valid values for a given
 * property.
 * When no properties were named, the first read of a property of a component
 * walks the component's graph, unless the evidence overrides the component's
 * profile. Then, when unmatched results are not allowed, every graph still to
 * be walked is walked, as the reason depends on the results the walks of other
 * components set. A failure to read a graph from the data file is reported by
 * that read, and the component is not walked again until the results are next
 * populated, so its properties then read as if it had no profile.
 * @param results pointer to the results to check
 * @param requiredPropertyIndex index of the property in the names given
 * when the data set was created, which a reload does not change. With no
 * names given it is the index in the available properties, which a reload
 * can change, so look it up from the name for each data set
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return enum indicating why a valid value cannot be returned by the results
 */
EXTERNAL fiftyoneDegreesResultsNoValueReason
	fiftyoneDegreesResultsHashGetNoValueReason(
	fiftyoneDegreesResultsHash *results,
	int requiredPropertyIndex,
	fiftyoneDegreesException *exception);

/**
 * Gets a fuller description of the reason why a value is missing.
 * @param reason enum of the reason for the missing value
 * @return full description for the reason
 */
EXTERNAL const char* fiftyoneDegreesResultsHashGetNoValueReasonMessage(
	fiftyoneDegreesResultsNoValueReason reason);

 /**
  * Populates the list of values in the results instance with value structure
  * instances associated with the required property index. When the results 
  * are released then the value items will be released. There is no need for
  * the caller to release the collection item returned. The
  * fiftyoneDegreesResultsHashGetValueString method should be used to get
  * the string representation of the value.
  * When no properties were named, the first read of a property of a component
  * walks the component's graph, unless the property has an override value or
  * the evidence overrides the component's profile. A failure to read the graph
  * from the data file is reported by that read, and the component is not
  * walked again until the results are next populated, so its properties then
  * read as if it had no profile.
  * @param results pointer to the results structure to release
  * @param requiredPropertyIndex index of the property in the names given
  * when the data set was created, which a reload does not change. With no
  * names given it is the index in the available properties, which a reload
  * can change, so look it up from the name for each data set
  * @param exception pointer to an exception data structure to be used if an
  * exception occurs. See exceptions.h.
  * @return a pointer to the first value item 
  */
EXTERNAL fiftyoneDegreesCollectionItem* fiftyoneDegreesResultsHashGetValues(
	fiftyoneDegreesResultsHash* results,
	int requiredPropertyIndex,
	fiftyoneDegreesException *exception);

/**
 * Sets the buffer the values associated in the results for the property name.
 * @param results pointer to the results structure to release
 * @param propertyName name of the property to be used with the values
 * @param buffer character buffer allocated by the caller
 * @param length of the character buffer
 * @param separator string to be used to separate multiple values if available
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return the number of characters available for values. May be larger than
 * bufferLength if the buffer is not long enough to return the result.
 */
EXTERNAL size_t fiftyoneDegreesResultsHashGetValuesString(
	fiftyoneDegreesResultsHash* results,
	const char *propertyName,
	char* const buffer,
	size_t const length,
	char* const separator,
	fiftyoneDegreesException *exception);

/**
 * Writes the script the client runs for a value of the
 * JavascriptHardwareProfile property. The values the results give for that
 * property are the bodies of the script. A body pushes the ids of the
 * profiles it finds onto an array named profileIds, which it does not
 * declare, and sends them nowhere. The script declares the array, then runs
 * the body, then writes the ids, separated by '|', to the 51D_ProfileIds
 * cookie, which the engine reads as evidence that sets the profiles. An empty
 * or NULL body is written in the same way.
 * Call with a NULL buffer to find the length needed, then with a buffer one
 * longer than that.
 * @param body the value of the property, or NULL for an empty one
 * @param buffer to write the script to, or NULL to only find its length
 * @param length of the buffer, including room for the null terminator
 * @return the number of characters the script needs, not counting the null
 * terminator. When the buffer is shorter than that plus one, it holds as
 * many characters as fit followed by a null terminator, and a buffer of
 * length 0 is left as it is.
 */
EXTERNAL size_t fiftyoneDegreesHashGetHardwareProfileScript(
	const char *body,
	char *buffer,
	size_t length);

/**
 * Sets the buffer to a JSON string that represents all the available
 * properties and values in the results. Each property is read as
 * #fiftyoneDegreesResultsHashGetValues reads it, so when no properties were
 * named the graph of each component is walked by the first read of one of its
 * properties.
 * @param results pointer to the results structure to release
 * @param buffer character buffer allocated by the caller
 * @param length of the character buffer
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return the number of characters available for values. May be larger than
 * bufferLength if the buffer is not long enough to return the result.
 */
EXTERNAL size_t fiftyoneDegreesResultsHashGetValuesJson(
	fiftyoneDegreesResultsHash* results,
	char* const buffer,
	size_t const length,
	fiftyoneDegreesException* exception);

/**
 * Sets the buffer the values associated in the results for the property name.
 * @param results pointer to the results structure to release
 * @param requiredPropertyIndex index of the property in the names given
 * when the data set was created, which a reload does not change. With no
 * names given it is the index in the available properties, which a reload
 * can change, so look it up from the name for each data set
 * @param buffer character buffer allocated by the caller
 * @param length of the character buffer
 * @param separator string to be used to separate multiple values if available
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return the number of characters available for values. May be larger than
 * bufferLength if the buffer is not long enough to return the result.
 */
EXTERNAL size_t
fiftyoneDegreesResultsHashGetValuesStringByRequiredPropertyIndex(
	fiftyoneDegreesResultsHash* results,
	const int requiredPropertyIndex,
	char* const buffer,
	size_t const length,
	char* const separator,
	fiftyoneDegreesException *exception);

/**
 * Sets the buffer to the values in the results of every required property
 * index, one line for each index in order, so line i holds the values of the
 * property at required property index i. The line of a property the data set
 * does not have is empty.
 * @param results pointer to the results structure to release
 * @param buffer character buffer allocated by the caller
 * @param length of the character buffer
 * @param separator string to be used to separate multiple values if available
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return the number of characters available for values. May be larger than
 * length if the buffer is not long enough to return the result.
 */
EXTERNAL size_t fiftyoneDegreesResultsHashGetValuesStringAllProperties(
	fiftyoneDegreesResultsHash* results,
	char* const buffer,
	size_t const length,
	char* const separator,
	fiftyoneDegreesException* exception);

/**
 * Gets the match metrics of the results, taken across every result. The
 * results hold one result for each component that had evidence, and the walk
 * of a component's graph sets the metrics of its result, so every graph not
 * yet walked is walked first. The method is the highest any result used, and
 * the difference, drift, iterations and matched nodes are each the sum of
 * every result's. Each is zero, and the method none, when the results are
 * NULL, hold no result or a walk fails.
 * @param results pointer to the results to get the metrics of, or NULL
 * @param method set to the highest method any result used, or NULL if not
 * needed
 * @param difference set to the total difference in hash code values between
 * the matched substrings and those of the evidence, or NULL if not needed
 * @param drift set to the sum, over the results, of the largest number of
 * characters a matched substring was from where it was expected, or NULL if
 * not needed
 * @param iterations set to the total number of graph nodes visited, or NULL
 * if not needed
 * @param matchedNodes set to the total number of hash nodes matched in the
 * evidence, or NULL if not needed
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 */
EXTERNAL void fiftyoneDegreesResultsHashGetMatchMetrics(
	fiftyoneDegreesResultsHash *results,
	fiftyoneDegreesHashMatchMethod *method,
	int32_t *difference,
	int32_t *drift,
	int32_t *iterations,
	int32_t *matchedNodes,
	fiftyoneDegreesException *exception);

/**
 * Gets the match metrics of one result, being those
 * #fiftyoneDegreesResultsHashGetMatchMetrics takes across every result.
 * Every graph not yet walked is walked first, so the answer does not depend
 * on what was read before. Each is zero, and the method none, when the
 * results are NULL, the index is not that of a result or a walk fails.
 * @param results pointer to the results to get the metrics of, or NULL
 * @param resultIndex index of the result, less than the number of results
 * @param method set to the method the result used, or NULL if not needed
 * @param difference set to the result's difference, or NULL if not needed
 * @param drift set to the result's drift, or NULL if not needed
 * @param iterations set to the result's iterations, or NULL if not needed
 * @param matchedNodes set to the result's matched nodes, or NULL if not
 * needed
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return true if the metrics set are the result's, or false if they are the
 * zeros given when there is no such result or a walk fails
 */
EXTERNAL bool fiftyoneDegreesResultsHashGetMatchMetricsForResult(
	fiftyoneDegreesResultsHash *results,
	uint32_t resultIndex,
	fiftyoneDegreesHashMatchMethod *method,
	int32_t *difference,
	int32_t *drift,
	int32_t *iterations,
	int32_t *matchedNodes,
	fiftyoneDegreesException *exception);

/**
 * Gets the matched User-Agent of one result, being the evidence value its
 * component was matched from, with each character the match did not use
 * replaced by '_'. It is recorded only when the updateMatchedUserAgent option
 * is set, and holds at most maxMatchedUserAgentLength characters. Every graph
 * not yet walked is walked first, as the walk of a component's graph sets the
 * matched User-Agent of its result.
 * @param results pointer to the results to get the User-Agent from, or NULL
 * @param resultIndex index of the result, less than the number of results
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return the matched User-Agent, which stays valid until the results are
 * populated again or freed, or NULL when the results are NULL, the index is
 * not that of a result, a walk fails or none was recorded
 */
EXTERNAL const char* fiftyoneDegreesResultsHashGetMatchedUserAgent(
	fiftyoneDegreesResultsHash *results,
	uint32_t resultIndex,
	fiftyoneDegreesException *exception);

/**
 * Reload the data set being used by the resource manager using the data file
 * location which was used when the manager was created. When initialising the
 * data, the configuration that manager was first created with is used.
 *
 * If the new data file is successfully initialised, the current data set is
 * replaced The old data will remain in memory until the last
 * #fiftyoneDegreesResultsHash which contain a reference to it are released.
 *
 * This method is defined by the #FIFTYONE_DEGREES_DATASET_RELOAD macro.
 * @param manager pointer to the resource manager to reload the data set for
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return the status associated with the data set reload. Any value other than
 * #FIFTYONE_DEGREES_STATUS_SUCCESS means the data set was not reloaded and
 * the current one stays in use
 */
EXTERNAL fiftyoneDegreesStatusCode
fiftyoneDegreesHashReloadManagerFromOriginalFile(
	fiftyoneDegreesResourceManager *manager,
	fiftyoneDegreesException *exception);

/**
 * Reload the data set being used by the resource manager using the data file
 * location specified. When initialising the data, the configuration that
 * manager was first created with is used.
 *
 * If the new data file is successfully initialised, the current data set is
 * replaced The old data will remain in memory until the last
 * #fiftyoneDegreesResultsHash which contain a reference to it are released.
 *
 * This method is defined by the #FIFTYONE_DEGREES_DATASET_RELOAD macro.
 * @param manager pointer to the resource manager to reload the data set for
 * @param fileName path to the new data file
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return the status associated with the data set reload. Any value other than
 * #FIFTYONE_DEGREES_STATUS_SUCCESS means the data set was not reloaded and
 * the current one stays in use
 */
EXTERNAL fiftyoneDegreesStatusCode
fiftyoneDegreesHashReloadManagerFromFile(
	fiftyoneDegreesResourceManager* manager,
	const char *fileName,
	fiftyoneDegreesException *exception);

/**
 * Reload the data set being used by the resource manager using a data file
 * loaded into contiguous memory. When initialising the data, the configuration
 * that manager was first created with is used.
 *
 * If the configuration has freeData set, the memory is freed with the new data
 * set, or before this returns if the reload fails. Otherwise it stays with the
 * caller.
 *
 * If the data passed in is successfully initialised, the current data set is
 * replaced The old data will remain in memory until the last
 * #fiftyoneDegreesResultsHash which contain a reference to it are released.
 *
 * This method is defined by the #FIFTYONE_DEGREES_DATASET_RELOAD macro.
 * @param manager pointer to the resource manager to reload the data set for
 * @param source pointer to the memory location where the new data file is
 *               stored
 * @param length of the data in memory
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return the status associated with the data set reload. Any value other than
 * #FIFTYONE_DEGREES_STATUS_SUCCESS means the data set was not reloaded and
 * the current one stays in use
 */
EXTERNAL fiftyoneDegreesStatusCode
fiftyoneDegreesHashReloadManagerFromMemory(
	fiftyoneDegreesResourceManager *manager,
	void *source,
	long length,
	fiftyoneDegreesException *exception);

/**
 * Gets a safe reference to the Hash data set from the resource manager.
 * Fetching through this method ensures that the data set it not freed or moved
 * during the time it is in use.
 * The data set returned by this method should be released with the
 * #fiftyoneDegreesDataSetHashRelease method.
 * @param manager the resource manager containing a hash data set initialised
 * by one of the Hash data set init methods
 * @return a fixed pointer to the data set in manager
 */
EXTERNAL fiftyoneDegreesDataSetHash* fiftyoneDegreesDataSetHashGet(
	fiftyoneDegreesResourceManager *manager);

/**
 * Release the reference to a data set returned by the
 * #fiftyoneDegreesDataSetHashGet method. Doing so tell the resource manager
 * linked to the data set that it is no longer being used.
 * @param dataSet pointer to the data set to release
 */
EXTERNAL void fiftyoneDegreesDataSetHashRelease(
	fiftyoneDegreesDataSetHash *dataSet);

/**
 * Writes the evidence keys the data set accepts, each with its prefix, with
 * the separator between them. The keys are listed in this order.
 *
 * 1. For each unique header in the data set that is not a pseudo header, a
 *    key under `header.` and then one under `query.`, with `HTTP_` before
 *    the header name when the configuration's usesUpperPrefixedHeaders is
 *    true. The header name is as the data set holds it.
 * 2. For each property that can be overridden, a key under `cookie.` and
 *    then one under `query.`, with `51D_` before the property name when the
 *    overrides need that prefix.
 * 3. `query.51D_deviceId`, `query.51D_gethighentropyvalues`,
 *    `query.51D_structureduseragent`, `cookie.51D_gethighentropyvalues`,
 *    `cookie.51D_structureduseragent`, `query.51D_ProfileIds` and
 *    `cookie.51D_ProfileIds`.
 *
 * The keys in 2 and 3 are listed only when the configuration's
 * processSpecialEvidence is true, as the data set reads none of them
 * otherwise.
 *
 * A key that is listed more than once is written where it is first listed.
 * Call with a NULL buffer to find the length needed, then with a buffer one
 * longer than that.
 * @param dataSet the data set to list the keys of
 * @param buffer to write the keys to, or NULL to only find their length
 * @param length of the buffer, including room for the null terminator
 * @param separator written between keys. A comma suits, as no HTTP header
 * name holds one and property names are given as a comma separated list.
 * @return the number of characters the keys and separators need, not
 * counting the null terminator. When the buffer is shorter than that plus
 * one, it holds as many characters as fit followed by a null terminator.
 */
EXTERNAL size_t fiftyoneDegreesHashGetEvidenceKeys(
	fiftyoneDegreesDataSetHash *dataSet,
	char *buffer,
	size_t length,
	const char *separator);

/**
 * Gets the date the data file in use was published, from its header.
 * @param manager the resource manager containing a hash data set initialised
 * by one of the Hash data set init methods
 * @param date pointer to the date to set, to the header's date when that is
 * valid (see #fiftyoneDegreesDateIsValid), otherwise to a year, month and day
 * of zero
 * @return true if the header holds a valid date, otherwise false
 */
EXTERNAL bool fiftyoneDegreesHashGetPublished(
	fiftyoneDegreesResourceManager *manager,
	fiftyoneDegreesDate *date);

/**
 * Gets the date 51Degrees expect to publish the next data file, from the
 * header of the data file in use.
 * @param manager the resource manager containing a hash data set initialised
 * by one of the Hash data set init methods
 * @param date pointer to the date to set, to the header's date when that is
 * valid (see #fiftyoneDegreesDateIsValid), otherwise to a year, month and day
 * of zero
 * @return true if the header holds a valid date, otherwise false
 */
EXTERNAL bool fiftyoneDegreesHashGetNextUpdate(
	fiftyoneDegreesResourceManager *manager,
	fiftyoneDegreesDate *date);

/**
 * Gets the date a Hash data file was published from its header, reading the
 * header alone rather than loading the file, so that an update can tell
 * whether a new file is newer before loading it.
 * @param fileName path to the data file
 * @param date pointer to the date to set, to the published date in the
 * header when the file is a Hash data file of the version this library reads
 * and the date is valid (see #fiftyoneDegreesDateIsValid), otherwise to a
 * year, month and day of zero
 * @return #FIFTYONE_DEGREES_STATUS_SUCCESS when the date is set from the
 * header, the status of opening the file when it cannot be opened,
 * #FIFTYONE_DEGREES_STATUS_CORRUPT_DATA when the file is shorter than the
 * header or the date is not valid,
 * #FIFTYONE_DEGREES_STATUS_INCORRECT_VERSION when the file is not of the
 * version this library reads, and
 * #FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY when the header cannot be
 * allocated
 */
EXTERNAL fiftyoneDegreesStatusCode fiftyoneDegreesHashGetPublishedFromFile(
	const char *fileName,
	fiftyoneDegreesDate *date);

/**
 * Gets the product name of a Hash data file from its header, reading the
 * header and the name alone rather than loading the file, so that an update
 * at start-up can ask the Distributor for the product of the file it has.
 * The product name is "V4" followed by the tier the header names, for example
 * V4TAC, or the tier alone when it already starts with "V4" in any case.
 * Nothing is allocated.
 * @param fileName path to the data file
 * @param buffer to write the product name and a terminating null to, or NULL
 * when length is zero. It is set to an empty string when the name is not
 * written and length is not zero.
 * @param length of the buffer in bytes
 * @param needed set, when not NULL, to the bytes the product name and its
 * terminating null need when the status is
 * #FIFTYONE_DEGREES_STATUS_SUCCESS or
 * #FIFTYONE_DEGREES_STATUS_INSUFFICIENT_CAPACITY, otherwise to zero
 * @return #FIFTYONE_DEGREES_STATUS_SUCCESS when the product name is written,
 * #FIFTYONE_DEGREES_STATUS_INSUFFICIENT_CAPACITY when it does not fit in the
 * buffer, #FIFTYONE_DEGREES_STATUS_NULL_POINTER when the buffer is NULL and
 * length is not zero, the status of opening the file when it cannot be
 * opened, #FIFTYONE_DEGREES_STATUS_CORRUPT_DATA when the file ends before the
 * name does or the tier is empty, and
 * #FIFTYONE_DEGREES_STATUS_INCORRECT_VERSION when the file is not a Hash data
 * file of the version this library reads
 */
EXTERNAL fiftyoneDegreesStatusCode fiftyoneDegreesHashGetProductFromFile(
	const char *fileName,
	char *buffer,
	size_t length,
	size_t *needed);


/**
 * Iterates over the profiles in the data set calling the callback method for
 * any profiles that contain the property and value provided. The profiles are
 * iterated in the order of the data file, which is ascending profile id, and
 * each one is passed to the callback whatever the callback returns. Both names
 * are matched exactly.
 *
 * For a property named to index when the data set was initialised, with
 * #fiftyoneDegreesHashInitManagerFromFileWithIndexedProperties or
 * #fiftyoneDegreesHashInitManagerFromMemoryWithIndexedProperties, an index
 * finds the profiles. For any other property every profile is read. Both give
 * the same profiles.
 * @param manager the resource manager containing a hash data set initialised
 * by one of the Hash data set init methods
 * @param propertyName name of the property which the value relates to
 * @param valueName name of the property value which the profiles must contain
 * @param state pointer passed to the callback method
 * @param callback method called when a matching profile is found
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return the number of matching profiles iterated over
 */
EXTERNAL uint32_t fiftyoneDegreesHashIterateProfilesForPropertyAndValue(
	fiftyoneDegreesResourceManager *manager,
	const char *propertyName,
	const char *valueName,
	void *state,
	fiftyoneDegreesProfileIterateMethod callback,
	fiftyoneDegreesException *exception);

/**
 * Gets the ids of the profiles that contain the property and value provided.
 * They are the profiles #fiftyoneDegreesHashIterateProfilesForPropertyAndValue
 * iterates over, in the same order, found in the same way.
 * @param manager the resource manager containing a hash data set initialised
 * by one of the Hash data set init methods
 * @param propertyName name of the property which the value relates to
 * @param valueName name of the property value which the profiles must contain
 * @param profileIds array to set the profile ids in, or NULL to count them
 * @param length number of ids the array can hold
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return the number of profiles that contain the value. When this is more
 * than length only the first length ids are set, so a larger array is needed
 * for the rest.
 */
EXTERNAL uint32_t fiftyoneDegreesHashGetProfileIdsForPropertyAndValue(
	fiftyoneDegreesResourceManager *manager,
	const char *propertyName,
	const char *valueName,
	uint32_t *profileIds,
	uint32_t length,
	fiftyoneDegreesException *exception);

/**
 * Get the device id string from the single result provided. This contains
 * profile ids for all components, concatenated with the separator character
 * '-'. The result is read as it is, so call
 * #fiftyoneDegreesResultsEvaluateAll on the results it is from first.
 * @param dataSet pointer to the data set used to get the result
 * @param result pointer to the result to get the device id of
 * @param buffer pointer to the memory to write the characters to
 * @param length amount of memory allocated to buffer
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return the destination pointer
 */
EXTERNAL char* fiftyoneDegreesHashGetDeviceIdFromResult(
	fiftyoneDegreesDataSetHash *dataSet,
	fiftyoneDegreesResultHash *result,
	char* const buffer,
	size_t const length,
	fiftyoneDegreesException *exception);

/**
 * Get the device id string from the results provided. This contains profile
 * ids for all components, concatenated with the separator character '-', so
 * every graph not yet walked is walked first.
 * @param results pointer to the results to get the device id of
 * @param buffer pointer to the memory to write the characters to
 * @param length amount of memory allocated to buffer
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return the destination pointer
 */
EXTERNAL char* fiftyoneDegreesHashGetDeviceIdFromResults(
	fiftyoneDegreesResultsHash *results,
	char* const buffer,
	size_t const length,
	fiftyoneDegreesException *exception);

/**
 * @name Metadata
 *
 * The properties of the data file, with the answers the C++ property metadata
 * gives. Each function takes a data set from #fiftyoneDegreesDataSetHashGet,
 * which the caller holds while it reads so that every answer comes from the
 * same data file. A property is found by its index in the data file, which
 * counts every property the file defines, including those the data set was
 * not created with. A function that gives text writes it into the buffer
 * provided when it fits, and otherwise into memory the caller frees with
 * fiftyoneDegreesFree when the pointer returned is not the buffer, as
 * #fiftyoneDegreesStoredBinaryValueToText describes.
 * @{
 */

/**
 * Gets the number of properties the data file defines.
 * @param dataSet the data set to read
 * @return the number of properties
 */
EXTERNAL uint32_t fiftyoneDegreesHashGetPropertyCount(
	fiftyoneDegreesDataSetHash *dataSet);

/**
 * Gets the index of the property with the name provided, which must match
 * exactly.
 * @param dataSet the data set to read
 * @param propertyName name of the property to find
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return the index of the property, or -1 when the data file has no
 * property of that name or reading a property or a name sets the exception.
 * A property whose name the strings collection gives nothing for is taken as
 * the one named.
 */
EXTERNAL int fiftyoneDegreesHashGetPropertyIndex(
	fiftyoneDegreesDataSetHash *dataSet,
	const char *propertyName,
	fiftyoneDegreesException *exception);

/**
 * Gets the fields of the property that are not text. Any of the output
 * pointers can be NULL, and the property's name is read only when
 * `isAvailable` or `requiredPropertyIndex` is not.
 * @param dataSet the data set to read
 * @param propertyIndex index of the property
 * @param valueType set to the #fiftyoneDegreesPropertyValueType of the
 * property's values
 * @param componentId set to the id of the component the property belongs to
 * @param displayOrder set to the order to display the property in
 * @param isMandatory set to true when the property is mandatory
 * @param isList set to true when the property can have more than one value
 * @param isObsolete set to true when the property is obsolete
 * @param show set to true when the property should be shown
 * @param showValues set to true when the property's values should be shown
 * @param mapCount set to the number of maps the property is in, which
 * #fiftyoneDegreesHashGetPropertyMapText names
 * @param isAvailable set to true when the data set was created with the
 * property, so that results can hold its values
 * @param requiredPropertyIndex set to the index the results functions take
 * for the property, or -1 when it has none
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return true when the fields were read, otherwise false. False with no
 * exception set means the properties collection gave nothing at the index.
 */
EXTERNAL bool fiftyoneDegreesHashGetProperty(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t propertyIndex,
	uint8_t *valueType,
	uint8_t *componentId,
	uint8_t *displayOrder,
	bool *isMandatory,
	bool *isList,
	bool *isObsolete,
	bool *show,
	bool *showValues,
	uint32_t *mapCount,
	bool *isAvailable,
	int *requiredPropertyIndex,
	fiftyoneDegreesException *exception);

/**
 * Gets where the property's values are in the values collection, and which
 * of them is its default. Any of the output pointers can be NULL, and the
 * default value is found only when `defaultValueIndex` is not.
 * @param dataSet the data set to read
 * @param propertyIndex index of the property
 * @param firstValueIndex set to the index of the property's first value
 * @param valueCount set to the number of values the property has, as
 * #fiftyoneDegreesPropertyGetValueCount counts them
 * @param defaultValueIndex set to the index of the property's default value
 * as #fiftyoneDegreesValueGetDefaultIndex finds it, or -1 when it has none
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return true when the indexes were read, otherwise false. False with no
 * exception set means the properties collection gave nothing at the index.
 */
EXTERNAL bool fiftyoneDegreesHashGetPropertyValueIndexes(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t propertyIndex,
	uint32_t *firstValueIndex,
	uint32_t *valueCount,
	long *defaultValueIndex,
	fiftyoneDegreesException *exception);

/**
 * Gets a text of the property, as #fiftyoneDegreesPropertyGetText gives it.
 * @param dataSet the data set to read
 * @param propertyIndex index of the property
 * @param text which text of the property to get
 * @param buffer memory the text is written into when it fits
 * @param bufferLength the bytes `buffer` holds
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return the null terminated text, or NULL when the property or the text
 * cannot be read or written
 */
EXTERNAL char* fiftyoneDegreesHashGetPropertyText(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t propertyIndex,
	fiftyoneDegreesPropertyText text,
	char *buffer,
	size_t bufferLength,
	fiftyoneDegreesException *exception);

/**
 * Gets the name of one of the maps the property is in, as
 * #fiftyoneDegreesPropertyGetMapText gives it.
 * @param dataSet the data set to read
 * @param propertyIndex index of the property
 * @param mapIndex the place of the map among the property's maps, less than
 * the `mapCount` #fiftyoneDegreesHashGetProperty gives
 * @param buffer memory the name is written into when it fits
 * @param bufferLength the bytes `buffer` holds
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return the null terminated name, or NULL. NULL with no exception set means
 * the strings collection gives nothing at the map's offset, and the metadata
 * then leaves the map out.
 */
EXTERNAL char* fiftyoneDegreesHashGetPropertyMapText(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t propertyIndex,
	uint32_t mapIndex,
	char *buffer,
	size_t bufferLength,
	fiftyoneDegreesException *exception);

/**
 * Gets the index of the property the value belongs to and each of the
 * value's texts, from one read of the value. The method is called with the
 * name, the description and then the URL, each as
 * #fiftyoneDegreesHashGetValueText gives it.
 * @param dataSet the data set to read
 * @param valueIndex index of the value in the values collection
 * @param propertyIndex set to the index of the value's property, or NULL
 * @param state pointer passed to the method
 * @param method called with each text of the value, or NULL when only the
 * property index is wanted
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return true when the value was read and each text given, otherwise
 * false. False with no exception set means the values collection gave
 * nothing at the index.
 */
EXTERNAL bool fiftyoneDegreesHashGetValue(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t valueIndex,
	uint32_t *propertyIndex,
	void *state,
	fiftyoneDegreesValueTextMethod method,
	fiftyoneDegreesException *exception);

/**
 * Gets the index of the property's value with the name provided, which must
 * match exactly. The search is a binary search, which reads few of the
 * property's values and relies on the data file holding them in the byte
 * order of their names. Where a data file does not keep that order, the
 * search can miss a value.
 * @param dataSet the data set to read
 * @param propertyIndex index of the property
 * @param valueName name of the value to find
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return the index of the value in the values collection, or -1 when the
 * search finds no value of that name or a value cannot be read
 */
EXTERNAL long fiftyoneDegreesHashGetValueIndex(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t propertyIndex,
	const char *valueName,
	fiftyoneDegreesException *exception);

/**
 * Gets a text of the value, as #fiftyoneDegreesValueGetMetaDataText gives it.
 * Every Hash value is stored as a string.
 * @param dataSet the data set to read
 * @param valueIndex index of the value in the values collection
 * @param text which text of the value to get
 * @param buffer memory the text is written into when it fits
 * @param bufferLength the bytes `buffer` holds
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return the null terminated text, or NULL when the value or the text
 * cannot be read or written
 */
EXTERNAL char* fiftyoneDegreesHashGetValueText(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t valueIndex,
	fiftyoneDegreesValueText text,
	char *buffer,
	size_t bufferLength,
	fiftyoneDegreesException *exception);

/**
 * Gets the number of components the data file defines.
 * @param dataSet the data set to read
 * @return the number of components
 */
EXTERNAL uint32_t fiftyoneDegreesHashGetComponentCount(
	fiftyoneDegreesDataSetHash *dataSet);

/**
 * Gets the id of the component and the profile id of its default profile.
 * Either output pointer can be NULL, and the default profile is read only
 * when `defaultProfileId` is not.
 * @param dataSet the data set to read
 * @param componentIndex index of the component, less than
 * #fiftyoneDegreesHashGetComponentCount
 * @param componentId set to the id of the component
 * @param defaultProfileId set to the profile id of the component's default
 * profile
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return true when the component was read, otherwise false. False with no
 * exception set means the index is not less than the number of components,
 * or the profiles collection gave nothing for the default profile, and the
 * metadata then has no such component.
 */
EXTERNAL bool fiftyoneDegreesHashGetComponent(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t componentIndex,
	uint8_t *componentId,
	uint32_t *defaultProfileId,
	fiftyoneDegreesException *exception);

/**
 * Gets the name of the component, such as "HardwarePlatform". A name the
 * strings collection gives nothing for is an empty text.
 * @param dataSet the data set to read
 * @param componentIndex index of the component
 * @param buffer memory the name is written into when it fits
 * @param bufferLength the bytes `buffer` holds
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return the null terminated name, or NULL when the index is not less than
 * the number of components or the name cannot be read or written
 */
EXTERNAL char* fiftyoneDegreesHashGetComponentName(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t componentIndex,
	char *buffer,
	size_t bufferLength,
	fiftyoneDegreesException *exception);

/**
 * Gets the number of profiles the data file holds.
 * @param dataSet the data set to read
 * @return the number of profiles
 */
EXTERNAL uint32_t fiftyoneDegreesHashGetProfileCount(
	fiftyoneDegreesDataSetHash *dataSet);

/**
 * Gets the id of the profile at the index among the data file's profiles,
 * which are in order of profile id, and the id of the component it belongs
 * to. Either output pointer can be NULL.
 * @param dataSet the data set to read
 * @param profileIndex index of the profile, less than
 * #fiftyoneDegreesHashGetProfileCount
 * @param profileId set to the id of the profile
 * @param componentId set to the id of the profile's component
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return true when the profile was read, otherwise false. False with no
 * exception set means the profiles collection gave nothing for the profile.
 */
EXTERNAL bool fiftyoneDegreesHashGetProfile(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t profileIndex,
	uint32_t *profileId,
	uint8_t *componentId,
	fiftyoneDegreesException *exception);

/**
 * Gets the id of the component the profile with the id provided belongs to.
 * @param dataSet the data set to read
 * @param profileId id of the profile
 * @param componentId set to the id of the profile's component, or NULL
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h
 * @return true when the data file holds the profile and it was read,
 * otherwise false. False with no exception set means the data file holds no
 * profile with that id.
 */
EXTERNAL bool fiftyoneDegreesHashGetProfileById(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t profileId,
	uint8_t *componentId,
	fiftyoneDegreesException *exception);

/**
 * @}
 */

/**
 * @}
 */

#endif
