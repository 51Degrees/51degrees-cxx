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

#include "hash.h"
#include "fiftyone.h"
#include "../../common/collectionKeyTypes.h"
#include "../../common/threading.h"

// The available index of a required property index. In a data set without
// IsCrawler, the index Web Bot Auth gives for it, and its own index where the
// caller named it, are the index one past the last available property, at which
// that value is held.
static int availableIndexOfRequired(
	fiftyoneDegreesDataSetHash *dataSet,
	int requiredPropertyIndex) {
	const int availableIndex = fiftyoneDegreesPropertiesGetAvailableIndex(
		dataSet->b.b.available,
		requiredPropertyIndex);
	const fiftyoneDegreesString *name;
	if (availableIndex >= 0) {
		return availableIndex;
	}
	if (requiredPropertyIndex != FIFTYONE_DEGREES_WEB_BOT_AUTH_REQUIRED_INDEX) {
		name = fiftyoneDegreesPropertiesGetNameFromRequiredIndex(
			dataSet->b.b.available,
			requiredPropertyIndex);
		if (name == NULL || fiftyoneDegreesStringCompare(
			FIFTYONE_DEGREES_STRING(name),
			FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY) != 0) {
			return -1;
		}
	}
	return (int)dataSet->b.b.available->count;
}

MAP_TYPE(Collection)

/**
 * GENERAL MACROS TO IMPROVE READABILITY
 */

/** Offset used for a null profile. */
#define NULL_PROFILE_OFFSET UINT32_MAX

#ifndef MAX
#ifdef max
#define MAX(a,b) max(a,b)
#else
#define MAX(a,b) (((a) > (b)) ? (a) : (b))
#endif
#endif

#define NODE(s) ((GraphNode*)((s)->node.data.ptr))

/**
 * Returns the Component from the data set for the index if in the valid range.
 */
#define COMPONENT(d, i) ((Component*)(i < d->componentsList.count ? \
d->componentsList.items[i].data.ptr : NULL))

/**
 * Gets the first hash pointer for the current match node.
 */
#define HASHES(s) (GraphNodeHash*)(NODE(s) + 1)

/**
 * The prime number used by the Rabin-Karp rolling hash method.
 * https://en.wikipedia.org/wiki/Rabin%E2%80%93Karp_algorithm
 */
#define RK_PRIME 997

/**
 * The prime to the powers of two, three and four, modulo 2^32, as in POWERS.
 */
#define RK_PRIME_2 UINT32_C(994009)
#define RK_PRIME_3 UINT32_C(991026973)
#define RK_PRIME_4 UINT32_C(211414001)

/**
 * Forces inlining of what a scan calls at every position, because the rolling
 * hash only stays in registers when those functions are inlined.
 */
#if defined(_MSC_VER)
#define SCAN_INLINE static __forceinline
#elif defined(__GNUC__)
#define SCAN_INLINE static inline __attribute__((always_inline))
#else
#define SCAN_INLINE static inline
#endif

/**
 * Each hash code sets one bit of a table scan's miss filter. Creating the filter
 * reads every record, so it is only done for tables up to this size with at
 * least this many positions left.
 */
#define FILTER_BIT(h) (UINT64_C(1) << ((h) & 63))
#define FILTER_MAX_RECORDS 128
#define FILTER_MIN_POSITIONS 32

/**
 * The miss filter of an exact table scan that uses prefix hashes. Each of the
 * four bytes of a hash code sets one bit in that byte's own set of 256 bits. A
 * hash can only be in the table if all four of its bits are set, so the filter
 * never rejects a hash that the table holds. With a single set of 64 bits most
 * positions passed the filter of a table with more than a few records, and
 * each went on to a table lookup whose branches the processor can't predict.
 * Creating the filter reads every record, so the limits below keep it to
 * smaller tables with enough positions left to compare. A build can change each
 * of them with -D.
 */
#ifndef FIFTYONE_DEGREES_SCAN_FILTER_MAX_RECORDS
#define FIFTYONE_DEGREES_SCAN_FILTER_MAX_RECORDS 1024
#endif
#ifndef FIFTYONE_DEGREES_SCAN_FILTER_MIN_POSITIONS
#define FIFTYONE_DEGREES_SCAN_FILTER_MIN_POSITIONS 8
#endif
#ifndef FIFTYONE_DEGREES_SCAN_FILTER_RECORDS_PER_POSITION
#define FIFTYONE_DEGREES_SCAN_FILTER_RECORDS_PER_POSITION 16
#endif
typedef struct scan_filter_t {
	uint32_t bits[4][8]; /* A set of 256 bits for each byte of a hash code */
} scanFilter;

/**
 * The number of target characters the prefix hashes of an exact scan cover.
 * A scan that needs characters past this uses the rolling hash instead.
 */
#define PREFIX_CAPACITY 512

/**
 * The work that the searches with drift and difference can do for a component
 * in a detection. When it's used they end without a match, and the headers are
 * matched exactly from then on.
 */
#ifndef SEARCH_ALLOWANCE
#define SEARCH_ALLOWANCE 2000000
#endif

/** The work of moving to a node, and of looking for its hashes exactly. */
#define SEARCH_NODE_WORK 8

/** The number of records or slots of a hash table that are one unit of work. */
#define SEARCH_RECORDS_PER_UNIT 4

/**
 * A scan that needs more target characters than this uses the rolling hash. The
 * tests set it to compare the two on the same evidence.
 */
#ifndef PREFIX_LIMIT
#define PREFIX_LIMIT PREFIX_CAPACITY
#endif

/**
 * Exact scans on x64 and 32-bit x86 compare eight positions at once with AVX2
 * when the processor has it. Other processors, and builds for other
 * architectures, compare one position at a time.
 */
#if (defined(_M_X64) || defined(__x86_64__) || \
	defined(_M_IX86) || defined(__i386__)) && \
	(defined(_MSC_VER) || defined(__GNUC__) || defined(__clang__))
#define PREFIX_AVX2
#include <immintrin.h>
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#define TARGET_AVX2
#else
#include <cpuid.h>
#define TARGET_AVX2 __attribute__((target("avx2")))
#endif
#endif

/**
 * Finds a hash in a usable hash table node without dividing. The lookup in
 * graph.c finds the slot with hash % modulo, and that division is slow when
 * repeated at every position of a scan. The modulo does not change during a
 * scan, so the caller works out the reciprocal, floor(2^32 / modulo), once.
 * Multiplying a hash by the reciprocal and shifting right by 32 then estimates
 * hash / modulo. The reciprocal is rounded down, so the estimate is exact or one
 * too low. That makes hash - estimate * modulo less than twice the modulo, and
 * subtracting the modulo once if needed gives the slot. The reciprocal needs 64
 * bits because a modulo of 1 gives 2^32. A hash of zero never matches because
 * zero is a reserved marker in a table.
 * @return the matching record, or NULL if there is none
 */
SCAN_INLINE GraphNodeHash* getMatchingHashFromTablePrepared(
	GraphNode* node,
	uint32_t hash,
	uint64_t reciprocal) {
	if (hash == 0) {
		return NULL;
	}
	GraphNodeHash* hashes = (GraphNodeHash*)(node + 1);
	const uint32_t divisor = (uint32_t)node->modulo;
	const uint32_t quotient = (uint32_t)(((uint64_t)hash * reciprocal) >> 32);
	uint32_t remainder = hash - quotient * divisor;
	if (remainder >= divisor) {
		remainder -= divisor;
	}
	GraphNodeHash* h = hashes + remainder;
	if (h->hashCode == hash) {
		return h;
	}
	if (h->hashCode == 0 && h->nodeOffset > 0 &&
		h->nodeOffset < node->hashesCount) {
		GraphNodeHash* end = hashes + node->hashesCount;
		for (h = hashes + h->nodeOffset; h < end && h->hashCode != 0; ++h) {
			if (h->hashCode == hash) {
				return h;
			}
		}
	}
	return NULL;
}

/**
 * Array of powers for the RK_PRIME.
 */
#ifndef FIFTYONE_DEGREES_POWERS
#define FIFTYONE_DEGREES_POWERS
static unsigned int POWERS[129] = {
	0U,	997U, 994009U, 991026973U, 211414001U, 326361493U, 3259861321U,
	3086461261U, 2005293281U, 2117608517U, 2426749113U, 1402278013U,
	2206807761U, 1164082165U, 948748585U, 1009534125U, 1483175361U,
	1257085093U, 3478354585U, 1880913373U, 2664891825U,	2607360597U,
	1083301129U, 2014434317U, 2641286817U, 548004101U, 899242105U,
	3191181117U, 3331774609U, 1769565365U, 3320077545U, 2992494445U,
	2809658241U, 910589285U, 1619417689U, 3946699933U, 669790065U,
	2060763925U, 1587265737U, 1955974861U, 191784033U, 2230119877U,
	2931425337U, 2053299709U, 2735376977U, 4161580405U,	157255849U,
	2165258797U, 2689438017U, 1310110245U, 509856281U, 1520571229U,
	4181027121U, 2365762517U, 728183945U, 149920141U, 3441492513U,
	3784133253U, 1799567353U, 3167288509U, 985680913U, 3471326773U,
	3464119401U, 573336813U, 386152193U, 2741647077U, 1822935513U,
	695540253U,	1963897585U, 3795772565U, 519059529U, 2106274893U,
	4012027873U, 1377236805U, 3010527161U, 3608406909U,	2694061521U,
	1624776437U, 699437097U, 1554083757U, 3233279169U, 2353859493U,
	1745770905U, 1071837405U, 3470003377U, 2144693589U,	3660762121U,
	3352600333U, 1057975713U, 2534798341U, 1753175929U,	4159679037U,
	2556559249U, 1973964725U, 947809257U, 73024109U, 4085559937U,
	1674260581U, 2790488409U, 3273103261U, 3403773553U,	538068501U,
	3878350793U, 1245174221U, 193149793U, 3591782597U, 3299491641U,
	3943184637U, 1460007249U, 3928281205U, 3781154729U,	3124946221U,
	1720092737U, 1240507685U, 4130547993U, 3577679453U,	2123558961U,
	4064374485U, 2027201417U, 2485183629U, 3826915617U,	1503911301U,
	455980793U, 3641284541U, 1113322257U, 1880727861U, 2479936361U,
	2890356717U, 4057558529U
};
#endif

#define MAX_CONCURRENCY(t) if (config->t.concurrency > concurrency) { \
concurrency = config->t.concurrency; }

/* A concurrency of 0 is one operation for each processor. */
#define DEFAULT_CONCURRENCY(c,t) if ((c)->t.concurrency == 0) { \
(c)->t.concurrency = ThreadingGetProcessorCount(); }

#define COLLECTION_CREATE_MEMORY(t) \
dataSet->t = CollectionCreateFromMemory( \
reader, \
dataSet->header.t); \
if (dataSet->t == NULL) { \
	return CORRUPT_DATA; \
}

#define COLLECTION_CREATE_FILE_WITH_CONFIG(t,f,c) \
dataSet->t = CollectionCreateFromFile( \
	file, \
	&dataSet->b.b.filePool, \
	c, \
	dataSet->header.t, \
	f); \
if (dataSet->t == NULL) { \
	return CORRUPT_DATA; \
}

#define COLLECTION_CREATE_FILE(t,f) \
COLLECTION_CREATE_FILE_WITH_CONFIG(t,f,&dataSet->config.t)

/**
 * Returns true if either unmatched nodes are allowed, or the match method is
 * none
 */
#define ISUNMATCHED(d,r) (d->config.b.allowUnmatched == false && \
	r->matchedNodes == 0)

/**
 * Checks if the pair (p) have a key name that matches the target (t).
 * The last byte of t is null where as keyLength is the length of printable 
 * characters. Take 1 from the t to compare length.
 */
#define IS_HASH_HEADER_MATCH(t,p) \
	(sizeof(t) - 1 == p->item.keyLength && \
	StringCompareLength(p->item.key, t, sizeof(t) - 1) == 0)

/**
 * PRIVATE DATA STRUCTURES
 */

/**
 * Used to pass a data set pointer and an exception to methods that require a
 * callback method and a void pointer for state used by the callback method.
 */
typedef struct state_with_exception_t {
	void *state; /* Pointer to the data set or other state information */
	Exception *exception; /* Pointer to the exception structure */
} stateWithException;

typedef struct detection_state_t {
	ResultHash *result; /* The detection result structure to return */
	DataSetHash *dataSet; /* Data set used for the match operation */
	int allowedDifference; /* Max difference allowed in a hash value */
	int allowedDrift; /* Max drift allowed in a hash position */
	int difference; /* Total difference in the hashes found */
	int drift; /* Drift of the matched hash which has the largest drift */
	int iterations; /* The number of nodes evaluated before getting a result */
	Item node; /* Handle to the current node being inspected */
	uint32_t power; /* Current power being used */
	uint32_t hash; /* Current hash value */
	int currentIndex; /* Current index */
	int firstIndex; /* First index to consider */
	int lastIndex; /* Last index to consider */
	uint32_t profileOffset; /* The profile offset found as the result of 
							searching a graph */
	int currentDepth; /* The depth in the graph of the current node bwing
					  evaluated */
	int breakDepth; /* The depth at which to start applying drift and
					difference */
	bool complete; /* True if a leaf node has been found and a profile offset
				   set */
	bool failed; /* True once a graph can't be followed any further. Also set
				 when there is no exception to show it */
	int matchedNodes; /* Total number of nodes that matched in all graphs */
	int performanceMatches; /* Number of nodes that matched in the performance 
							   graph */
	int predictiveMatches; /* Number of nodes that matched in the predictive
						      graph */
	int searchAllowance; /* Work left for searches with drift and difference.
						 See SEARCH_ALLOWANCE */
	Exception *exception; /* Exception pointer */
	int prefixCount; /* Number of prefix hashes of the target worked out so
					 far. See prefixScanInit */
	uint32_t prefix[PREFIX_CAPACITY + 1]; /* prefix[k] is the hash of the
										  first k characters of the target */
} detectionState;

typedef struct deviceId_lookup_state_t {
	ResultsHash* results; /* The detection results to modify */
	int profilesFoundFromDeviceId; /* The number of deviceIds found */
	Exception* exception; /* Exception pointer */
} deviceIdLookupState;

/**
 * State structure used when performing device detection for a specific
 * component and header.
 */
typedef struct detection_component_state_t {
	DataSetHash* const dataSet; /* Hash data set for results and component */
	ResultsHash* const results; /* Results structure */
	ResultHash* lastResult; /* The last result in the iteration */
	EvidenceKeyValuePairArray* const evidence; /* Evidence structure */
	byte componentIndex; /* Current component index. See macro COMPONENT */
	HeaderID headerUniqueId; /* Unique id in the data set for the header */
	int headerIndex; /* Current header index. See macro HTTP_HEADER */
	Exception* exception; /* Pointer to the exception structure */
	EvidencePrefix specialPrefix; /* Prefix given to the headers that special
								  evidence such as GHEV or SUA is turned into.
								  See setSpecialHeaderPrefix */
	int searchAllowance; /* Work left for the component's searches with drift
						 and difference. See SEARCH_ALLOWANCE */
} detectionComponentState;

/**
 * The most headers kept while a special value is checked. There are fewer
 * header names than this, but a value can repeat one.
 */
#define SPECIAL_HEADERS_CAPACITY 16

/**
 * State for iterating the evidence that holds special values such as GHEV
 * or SUA, which records the value to turn into headers.
 */
typedef struct special_headers_state_t {
	detectionComponentState* state; /* Component state to add headers to */
	EvidenceKeyValuePair* pair; /* The value to use, or NULL if none gives a
								header */
	bool whole; /* True if all of the value can be used */
	bool gives; /* True if the value being checked gives a header */
	int count; /* Number of headers from the value being checked, which can be
			   more than are kept */
	KeyValuePair headers[SPECIAL_HEADERS_CAPACITY]; /* The headers kept */
} specialHeadersState;

/**
 * Used to find an existing evidence pair for the header.
 */
typedef struct set_special_headers_find_state_t {
	KeyValuePair* header;
	EvidenceKeyValuePair* pair;
} setSpecialHeadersFindState;

/**
 * Used to find whether any evidence pair is a header from the data set.
 */
typedef struct find_data_set_header_state_t {
	Headers* headers;
	bool found;
} findDataSetHeaderState;

/**
 * PRESET HASH CONFIGURATIONS
 */

/* The expected version of the data file */
#define FIFTYONE_DEGREES_HASH_TARGET_VERSION_MAJOR 4
#define FIFTYONE_DEGREES_HASH_TARGET_VERSION_MINOR 1

#undef FIFTYONE_DEGREES_CONFIG_ALL_IN_MEMORY
#define FIFTYONE_DEGREES_CONFIG_ALL_IN_MEMORY true
fiftyoneDegreesConfigHash fiftyoneDegreesHashInMemoryConfig = {
	{ FIFTYONE_DEGREES_DEVICE_DETECTION_CONFIG_DEFAULT_WITH_INDEX },
	{false,0,0}, // Strings
	{false,0,0}, // Components
	{false,0,0}, // Maps
	{false,0,0}, // Properties
	{false,0,0}, // Values
	{false,0,0}, // Profiles
	{false,0,0}, // Root Nodes
	{false,0,0}, // Nodes
	{false,0,0}, // ProfileOffsets
	0,
	0,
	false, // Performance graph
	true, // Predictive graph
	false, // Trace
	false // Load required properties only
};
#undef FIFTYONE_DEGREES_CONFIG_ALL_IN_MEMORY
#define FIFTYONE_DEGREES_CONFIG_ALL_IN_MEMORY \
FIFTYONE_DEGREES_CONFIG_ALL_IN_MEMORY_DEFAULT

fiftyoneDegreesConfigHash fiftyoneDegreesHashHighPerformanceConfig = {
	{ FIFTYONE_DEGREES_DEVICE_DETECTION_CONFIG_DEFAULT_WITH_INDEX },
	{ true, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Strings
	{ true, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Components
	{ true, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Maps
	{ true, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Properties
	{ true, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Values
	{ true, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Profiles
	{ true, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Root Nodes
	{ true, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Nodes
	{ true, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // ProfileOffsets
	0,
	0,
	false, // Performance graph
	true, // Predictive graph
	false, // Trace
	true // Load required properties only
};

fiftyoneDegreesConfigHash fiftyoneDegreesHashLowMemoryConfig = {
	{ FIFTYONE_DEGREES_DEVICE_DETECTION_CONFIG_DEFAULT_NO_INDEX },
	{ false, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Strings
	{ false, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Components
	{ false, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Maps
	{ false, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Properties
	{ false, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Values
	{ false, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Profiles
	{ false, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Root Nodes
	{ false, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // Nodes
	{ false, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, // ProfileOffsets
	0,
	0,
	false, // Performance graph
	true, // Predictive graph
	false, // Trace
	false // Load required properties only
};

#define FIFTYONE_DEGREES_HASH_CONFIG_BALANCED \
{ FIFTYONE_DEGREES_DEVICE_DETECTION_CONFIG_DEFAULT_NO_INDEX }, \
{ false, 10000, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, /* Strings */ \
{ true, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, /* Components */ \
{ true, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, /* Maps */ \
{ true, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, /* Properties */ \
{ false, 500, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, /* Values */ \
{ false, 10000, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, /* Profiles */ \
{ true, 0, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, /* Root Nodes */ \
{ false, 50000, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, /* Nodes */ \
{ false, 10000, FIFTYONE_DEGREES_CACHE_CONCURRENCY }, /* ProfileOffsets */ \
0, \
0, \
false, /* Performance graph */ \
true,  /* Predictive graph */ \
false, /* Trace */ \
false /* Load required properties only */

fiftyoneDegreesConfigHash fiftyoneDegreesHashBalancedConfig = {
	FIFTYONE_DEGREES_HASH_CONFIG_BALANCED
};

fiftyoneDegreesConfigHash fiftyoneDegreesHashDefaultConfig = {
	FIFTYONE_DEGREES_HASH_CONFIG_BALANCED
};

#undef FIFTYONE_DEGREES_CONFIG_USE_TEMP_FILE
#define FIFTYONE_DEGREES_CONFIG_USE_TEMP_FILE true
fiftyoneDegreesConfigHash fiftyoneDegreesHashBalancedTempConfig = {
	FIFTYONE_DEGREES_HASH_CONFIG_BALANCED
};
#undef FIFTYONE_DEGREES_CONFIG_USE_TEMP_FILE
#define FIFTYONE_DEGREES_CONFIG_USE_TEMP_FILE \
FIFTYONE_DEGREES_CONFIG_USE_TEMP_FILE_DEFAULT

#ifndef MIN
#ifdef min
#define MIN(a,b) min(a,b)
#else
#define MIN(a,b) (((a) < (b)) ? (a) : (b))
#endif
#endif

/**
 * HASH DEVICE DETECTION EVIDENCE PREFIX ORDER OF PRECEDENCE
 */

#define FIFTYONE_DEGREES_ORDER_OF_PRECEDENCE_SIZE 2
const EvidencePrefix 
prefixOrderOfPrecedence[FIFTYONE_DEGREES_ORDER_OF_PRECEDENCE_SIZE] = {
	FIFTYONE_DEGREES_EVIDENCE_QUERY,
	FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING
};

/**
 * HASH DEVICE DETECTION METHODS
 */

static void hashResultReset(const DataSetHash *dataSet, ResultHash *result) {
	uint32_t i;
	ResultsUserAgentReset(&dataSet->config.b, &result->b);
	result->difference = 0;
	result->drift = 0;
	result->method = FIFTYONE_DEGREES_HASH_MATCH_METHOD_NONE;
	result->iterations = 0;
	result->matchedNodes = 0;
	result->componentIndex = UINT8_MAX;
	for (i = 0; i < dataSet->componentsList.count; i++) {

		// Overridden profiles have to be set explicitly.
		result->profileIsOverriden[i] = false;

		// Set the profile offset to null to avoid any profile being returned
		// for the component and result unless explicitly set during device
		// detection.
		result->profileOffsets[i] = NULL_PROFILE_OFFSET;
	}

	if (result->b.matchedUserAgent != NULL) {
		result->b.matchedUserAgentLength = 
			dataSet->config.b.maxMatchedUserAgentLength;
	}
}

static void addProfile(
	ResultHash *result,
	byte componentIndex,
	uint32_t profileOffset,
	bool isOverride) {
	result->profileOffsets[componentIndex] = profileOffset;
	result->profileIsOverriden[componentIndex] = isOverride;
}

static const CollectionKeyType nodesKeyType = {
	FIFTYONE_DEGREES_COLLECTION_ENTRY_TYPE_CUSTOM,
	sizeof(HashRootNodes),
	NULL,
};

static HashRootNodes* getRootNodes(
	DataSetHash* dataSet,
	uint32_t index,
	Item *item,
	Exception *exception) {
	const CollectionKey nodeKey = {
		{index},
		&nodesKeyType,
	};
	return (HashRootNodes*)dataSet->rootNodes->get(
		dataSet->rootNodes,
		&nodeKey,
		item,
		exception);
}

static void detectionStateInit(
	detectionState *state,
	ResultHash *result,
	DataSetHash *dataSet,
	int searchAllowance,
	Exception *exception) {
	// Reset the data structure in the item.
	DataReset(&state->node.data);

	// Set the initial members of the detection state.
	state->exception = exception;
	state->dataSet = dataSet;
	state->result = result;
	state->allowedDifference = 0;
	state->allowedDrift = 0;
	state->currentDepth = 0;
	state->breakDepth = INT_MAX;
	state->failed = false;
	state->searchAllowance = searchAllowance;

	// Reset the metric values.
	state->difference = 0;
	state->drift = 0;
	state->matchedNodes = 0;
	state->iterations = 0;
	state->performanceMatches = 0;
	state->predictiveMatches = 0;

	// The prefix hashes of the target are worked out as scans need them.
	state->prefixCount = 1;
	state->prefix[0] = 0;
}

/**
 * @return true if the graph is being searched with drift or difference
 */
static bool isTolerantSearch(const detectionState *state) {
	return state->allowedDifference > 0 || state->allowedDrift > 0;
}

/**
 * Takes the work from what the search has left.
 * @return true if there is work left, otherwise false
 */
static bool useSearchAllowance(detectionState *state, int work) {
	state->searchAllowance = state->searchAllowance > work ?
		state->searchAllowance - work :
		0;
	return state->searchAllowance > 0;
}

/**
 * Sets the difference to that between the hash and the code if it is smaller.
 * Hash codes wrap, so the difference is the shorter way round. Where two codes
 * are as near as each other the one above the hash is used.
 */
static void setNearest(
	uint32_t hash,
	uint32_t code,
	uint32_t *difference,
	uint32_t *nearest) {
	const uint32_t above = code - hash;
	const uint32_t below = hash - code;
	const uint32_t shortest = MIN(above, below);
	if (shortest < *difference ||
		(shortest == *difference && above == shortest)) {
		*difference = shortest;
		*nearest = code;
	}
}

/**
 * Gets the record of a sorted list whose hash code is nearest to the hash.
 */
static GraphNodeHash* getNearestFromSortedList(
	GraphNode *node,
	uint32_t hash,
	uint32_t allowed,
	uint32_t *difference) {
	const GraphNodeHash * const hashes = (const GraphNodeHash*)(node + 1);
	const int32_t count = node->hashesCount;
	int32_t lower = 0, upper = count;
	uint32_t nearest = 0;
	if (count <= 0) {
		return NULL;
	}

	// Find the first record that is not below the hash. The nearest record is
	// that one or the one before, going round at either end of the list.
	while (lower < upper) {
		const int32_t middle = lower + (upper - lower) / 2;
		if (hashes[middle].hashCode < hash) {
			lower = middle + 1;
		}
		else {
			upper = middle;
		}
	}
	*difference = UINT32_MAX;
	setNearest(
		hash,
		hashes[lower < count ? lower : 0].hashCode,
		difference,
		&nearest);
	setNearest(
		hash,
		hashes[lower > 0 ? lower - 1 : count - 1].hashCode,
		difference,
		&nearest);
	return *difference <= allowed ?
		GraphGetMatchingHashFromListNode(node, nearest) :
		NULL;
}

/**
 * Gets the record of a hash table whose hash code is nearest to the hash. Each
 * hash code that is allowed is looked up, unless the table has fewer records
 * than that, in which case each record is compared.
 */
static GraphNodeHash* getNearestFromTable(
	detectionState *state,
	GraphNode *node,
	uint32_t hash,
	uint32_t allowed,
	uint32_t *difference) {
	const uint32_t count = (uint32_t)node->hashesCount;
	GraphNodeHash *nodeHash = NULL;
	if (allowed < count / 2) {
		for (*difference = 0; *difference <= allowed; (*difference)++) {
			nodeHash = GraphGetMatchingHashFromListNode(
				node,
				hash + *difference);
			if (nodeHash == NULL) {
				nodeHash = GraphGetMatchingHashFromListNode(
					node,
					hash - *difference);
			}
			if (nodeHash != NULL) {
				break;
			}
		}
		useSearchAllowance(
			state,
			(int)(MIN(*difference, allowed) * 2 / SEARCH_RECORDS_PER_UNIT));
	}
	else {
		const GraphNodeHash * const hashes = (const GraphNodeHash*)(node + 1);
		uint32_t nearest = 0;
		*difference = UINT32_MAX;
		for (uint32_t i = 0; i < count; i++) {
			// A code of zero marks a slot that holds no hash code.
			if (hashes[i].hashCode != 0) {
				setNearest(hash, hashes[i].hashCode, difference, &nearest);
			}
		}
		if (*difference <= allowed) {
			nodeHash = GraphGetMatchingHashFromListNode(node, nearest);
		}
		useSearchAllowance(state, (int)(count / SEARCH_RECORDS_PER_UNIT));
	}
	return nodeHash;
}

/**
 * Gets the hash record whose hash code is nearest to the current hash from a
 * node with multiple hash records, if it is within the difference allowed by
 * dataSet->difference.
 * @param match structure containing the hash code to search for, and the node
 *              to search for it in.
 * @return fiftyoneDegreesGraphNodeHash* data.ptr to a matching hash record,
 *                                        or null if none match.
 */
GraphNodeHash* getMatchingHashFromListNodeWithinDifference(
	detectionState *state) {
	uint32_t difference = 0;
	GraphNodeHash *nodeHash = NULL;
	GraphNode * const node = NODE(state);
	const uint32_t allowed = (uint32_t)state->allowedDifference;
	if (node->modulo == 0) {
		nodeHash = getNearestFromSortedList(
			node,
			state->hash,
			allowed,
			&difference);
	}
	else if (GRAPH_NODE_IS_HASH_TABLE(node)) {
		nodeHash = getNearestFromTable(
			state,
			node,
			state->hash,
			allowed,
			&difference);
	}
	if (nodeHash != NULL) {
		state->difference += (int)difference;
	}
	return nodeHash;
}

static int advanceHash(detectionState *state);

/**
 * Moves to the next position of a search with drift or difference.
 * @return true if there is a position to look at, or false if there are no
 * more or the search has used the work it is allowed
 */
static bool advanceSearch(detectionState *state) {
	return useSearchAllowance(state, 1) && advanceHash(state);
}

/**
 * Copies the characters from the User-Agent that the node encapsulates to the
 * matched User-Agent so that developers can understand the character positions
 * that influenced the result. Checks that the matchedUserAgent field is set
 * before copying as this could be an easy way of improving performance where
 * the matched User-Agent is not needed.
 * @param match
 */
static void updateMatchedUserAgent(detectionState *state) {
	size_t i, nodeLength, end;
	if (state->result->b.matchedUserAgent != NULL) {
		nodeLength = state->currentIndex + NODE(state)->length;
		end = nodeLength < state->result->b.matchedUserAgentLength ?
			nodeLength : state->result->b.matchedUserAgentLength;
		for (i = state->currentIndex; i < end; i++) {
			state->result->b.matchedUserAgent[i] = state->result->b.targetUserAgent[i];
		}
	}
}

#ifdef DEBUG
static void traceRoute(detectionState *state, GraphNodeHash* hash) {
	if (state->dataSet->config.traceRoute == true) {
		GraphTraceNode* node = GraphTraceCreate(NULL);
		node->index = MAX(state->currentIndex, state->firstIndex);
		node->firstIndex = state->firstIndex;
		node->lastIndex = state->lastIndex;
		node->length = NODE(state)->length;
		if (hash != NULL) {
			node->hashCode = hash->hashCode;
			node->matched = true;
		}
		GraphTraceAppend(state->result->trace, node);
	}
}
#endif

/**
 * Gets the node at the offset, and checks that there is a power for the number
 * of characters it hashes.
 * @return the node, or NULL with an exception set
 */
static GraphNode* getNode(detectionState *state, uint32_t offset) {
	Exception *exception = state->exception;
	GraphNode *node = GraphGetNode(
		state->dataSet->nodes,
		offset,
		&state->node,
		exception);
	if (node != NULL && node->length >= sizeof(POWERS) / sizeof(POWERS[0])) {
		COLLECTION_RELEASE(state->dataSet->nodes, &state->node);
		state->node.data.ptr = NULL;
		EXCEPTION_SET(CORRUPT_DATA);
		node = NULL;
	}
	return node;
}

/**
 * Checks to see if the offset represents a node or a device index.
 * If the offset is positive then it is a an offset from the root node in the
 * data array. If it's negative or zero then it's a device index.
 * @param match
 * @param offset
 */
static void setNextNode(detectionState *state, int32_t offset) {
	fiftyoneDegreesGraphNode *node;
	Exception *exception = state->exception;
	(void)exception; // Not used when exceptions are disabled.
	// Release the previous nodes resources if necessary.
	COLLECTION_RELEASE(state->dataSet->nodes, &state->node);

	if (offset > 0) {
		// There is another node to look at, so move on.
		node = getNode(state, (uint32_t)offset);

		// Set the first and last indexes.
		if (node == NULL) {
			state->failed = true;
		}
		else if (EXCEPTION_OKAY) {
			state->firstIndex += node->firstIndex;
			state->lastIndex += node->lastIndex;
		}
	}
	else if (offset <= 0) {
		// This is a leaf node, so set the device index.
		state->profileOffset = -offset;
		state->node.data.ptr = NULL;
		state->complete = true;
	}
}

/**
 * Works out the initial hash for the first index position and sets the
 * current index to the first index.
 *
 * The hash formula for a substring of characters 'c' of length 'L' is:
 *   h[0] = (c[0]*p^(L-1)) + (c[1]*p^(L-2)) ... + (c[L-1]*p^(0))
 * where p is a prime number.
 * The hash of a substring shifted one character to the right would
 * then be:
 *   h[1] = (c[1]*p^(L-1)) + (c[2]*p^(L-2)) ... + (c[L]*p^(0))
 * This can then be rearranged as follows:
 *   h[1] = p*((c[1]*p^(L-2)) + c[2]*p^(L-3)) ... + (c[L]*p^(-1))
 *        = p*(h[0] - (c[0]*p^(L-1)) + (c[L]*p^(-1)))
 *        = p*(h[0] - (c[0]*p^(L-1))) + (c[L]*p^(0))
 *        = p*(h[0] - (c[0]*p^(L-1))) + c[L]
 *        = p*h[0] - c[0]*p^(L) + c[L]
 * which for the nth hash of an initial hash position 'i' is:
 *   h[n] = p*h[n-1] - c[n-1]*p^(L) + c[i+L]
 *
 * The prime used should be sufficiently large that the prime powers
 * have a random distribution. However, it should also be small enough
 * that the largest singular operations (p^2 and p * ASCII.max) do not
 * cause an overflow. This gives the constraints:
 *   p*2 < uint.max
 *   p * ASCII.max < uint.max
 * @param match
 * @return true if the hash can be calculated as the first index is in the
 * target and there are characters remaining, otherwise false
 */
static bool setInitialHash(detectionState *state) {
	bool result = false;
	const GraphNode * const node = NODE(state);
	const size_t length = state->firstIndex + node->length;
	state->hash = 0;
	// Hash over the whole length using:
	// h[i] = (c[i]*p^(L-1)) + (c[i+1]*p^(L-2)) ... + (c[i+L]*p^(0))
	if (state->firstIndex >= 0 &&
		length <= state->result->b.targetUserAgentLength) {
		// Cache the loop-invariant base pointer and accumulate in a local so
		// the per-character work stays in registers rather than re-walking the
		// state->result->b.targetUserAgent pointer chain on every iteration.
		const char * const targetUserAgent = state->result->b.targetUserAgent;
		uint32_t hash = 0;
		state->power = POWERS[node->length];
		for (size_t i = state->firstIndex; i < length; i++) {
			// Increment the powers of the prime coefficients.
			hash *= RK_PRIME;
			// Add the next character to the right.
			hash += targetUserAgent[i];
		}
		state->hash = hash;
		state->currentIndex = state->firstIndex;
		result = true;
	}
	return result;
}

/**
 * Advances the hash value and index.
 *
 * The hash formula for a substring of characters 'c' of length 'L' is:
 *   h[0] = (c[0]*p^(L-1)) + (c[1]*p^(L-2)) ... + (c[L-1]*p^(0))
 * where p is a prime number.
 * The hash of a substring shifted one character to the right would
 * then be:
 *   h[1] = (c[1]*p^(L-1)) + (c[2]*p^(L-2)) ... + (c[L]*p^(0))
 * This can then be rearranged as follows:
 *   h[1] = p*((c[1]*p^(L-2)) + c[2]*p^(L-3)) ... + (c[L]*p^(-1))
 *        = p*(h[0] - (c[0]*p^(L-1)) + (c[L]*p^(-1)))
 *        = p*(h[0] - (c[0]*p^(L-1))) + (c[L]*p^(0))
 *        = p*(h[0] - (c[0]*p^(L-1))) + c[L]
 *        = p*h[0] - c[0]*p^(L) + c[L]
 * which for the nth hash of an initial hash position 'i' is:
 *   h[n] = p*h[n-1] - c[n-1]*p^(L) + c[i+L]
 *
 * The prime used should be sufficiently large that the prime powers
 * have a random distribution. However, it should also be small enough
 * that the largest singular operations (p^2 and p * ASCII.max) do not
 * cause an overflow. This gives the constraints:
 *   p*2 < uint.max
 *   p * ASCII.max < uint.max
 * @param match
 * @return true if the hash and index were advanced, otherwise false
 */
static int advanceHash(detectionState *state) {
	int result = 0;
	// Roll the hash on by one character using:
	// h[n] = p*h[n-1] - c[n-1]*p^(L) + c[i+L]
	if (state->currentIndex < state->lastIndex) {
		const size_t nextAddIndex = state->currentIndex + NODE(state)->length;
		if (nextAddIndex < state->result->b.targetUserAgentLength) {
			// Cache the base pointer so the two character reads below share a
			// single walk of the targetUserAgent pointer chain.
			const char * const targetUserAgent =
				state->result->b.targetUserAgent;
			// Increment the powers of the prime coefficients.
			// p*h[n-1]
			state->hash *= RK_PRIME;
			// Add the next character to the right.
			// + c[i+L]
			state->hash += targetUserAgent[nextAddIndex];
			// Remove the character that has dropped off the left.
			// - c[n-1]*p^(L)
			state->hash -= (state->power *
				targetUserAgent[state->currentIndex]);
			// Increment the current index to the start index of the hash
			// which was just calculated.
			state->currentIndex++;
			result = 1;
		}
	}
	return result;
}

/**
 * The rolling hash of an exact scan. A local copy lets the compiler hold these
 * values in registers rather than read and write the detection state at every
 * position. Tolerance scans use advanceHash and the state instead.
 */
typedef struct rolling_hash_t {
	const char *target; /* Evidence being scanned */
	uint32_t hash; /* Hash of the characters starting at index */
	uint32_t power; /* RK_PRIME to the power of length */
	int index; /* Position of the first character in the hash */
	int end; /* Last position which can be hashed */
	int length; /* Number of characters in the hash */
} rollingHash;

/**
 * Starts from the hash and position which setInitialHash set. As in advanceHash
 * the hash rolls while the position is below lastIndex and the next character
 * is within the evidence, so end is the lower of those two limits.
 */
SCAN_INLINE void rollingHashInit(
	rollingHash *rolling,
	const detectionState *state) {
	const int length = NODE(state)->length;
	const int64_t lastPosition =
		(int64_t)state->result->b.targetUserAgentLength - length;
	rolling->target = state->result->b.targetUserAgent;
	rolling->hash = state->hash;
	rolling->power = state->power;
	rolling->index = state->currentIndex;
	rolling->end = state->lastIndex < lastPosition ?
		state->lastIndex : (int)lastPosition;
	rolling->length = length;
}

/**
 * Rolls the hash on by one character using the formula in advanceHash.
 * @return true if the hash and position were advanced, otherwise false
 */
SCAN_INLINE bool rollingHashAdvance(rollingHash *rolling) {
	if (rolling->index >= rolling->end) {
		return false;
	}
	rolling->hash = rolling->hash * RK_PRIME +
		(uint32_t)rolling->target[rolling->index + rolling->length] -
		rolling->power * (uint32_t)rolling->target[rolling->index];
	rolling->index++;
	return true;
}

/**
 * Scans an ordered list of 2 or 3 records by comparing their codes, held in
 * registers, rather than calling the search at every position. Longer lists use
 * the search, as detections rarely meet them because the data file holds them
 * as hash tables. With 2 records the second record is also the last.
 * GraphDataFileTests checks that a list never repeats a code.
 * @return the matching record, or NULL if the scan found none
 */
SCAN_INLINE GraphNodeHash* scanSmallList(GraphNode *node, rollingHash *rolling) {
	GraphNodeHash *nodeHash;
	GraphNodeHash * const hashes = (GraphNodeHash*)(node + 1);
	GraphNodeHash * const last = hashes + node->hashesCount - 1;
	const uint32_t h0 = hashes[0].hashCode, h1 = hashes[1].hashCode,
		h2 = last->hashCode;
	do {
		nodeHash = rolling->hash == h2 ? last : NULL;
		nodeHash = rolling->hash == h1 ? hashes + 1 : nodeHash;
		nodeHash = rolling->hash == h0 ? hashes : nodeHash;
	} while (nodeHash == NULL && rollingHashAdvance(rolling));
	return nodeHash;
}

/**
 * Scans a usable hash table. Every record sets a bit in a filter, so a clear bit
 * proves that a hash is absent without reading the table. A filter with every
 * bit set lets every hash through, for scans which do not create one.
 * @return the matching record, or NULL if the scan found none
 */
SCAN_INLINE GraphNodeHash* scanTable(GraphNode *node, rollingHash *rolling) {
	GraphNodeHash *nodeHash = NULL;
	// One division here replaces one at every position which reaches the table.
	// See getMatchingHashFromTablePrepared.
	const uint64_t reciprocal = (UINT64_C(1) << 32) / (uint32_t)node->modulo;
	uint64_t filter = UINT64_MAX;
	if (node->hashesCount <= FILTER_MAX_RECORDS &&
		(int64_t)rolling->end - rolling->index >= FILTER_MIN_POSITIONS) {
		const GraphNodeHash * const hashes = (GraphNodeHash*)(node + 1);
		filter = 0;
		for (int i = 0; i < node->hashesCount; i++) {
			filter |= FILTER_BIT(hashes[i].hashCode);
		}
	}
	do {
		if ((filter & FILTER_BIT(rolling->hash)) != 0) {
			nodeHash = getMatchingHashFromTablePrepared(
				node, rolling->hash, reciprocal);
		}
	} while (nodeHash == NULL && rollingHashAdvance(rolling));
	return nodeHash;
}

/**
 * An exact scan that uses the prefix hashes of the target. With P[k] the hash
 * of the first k characters, the hash of the L characters at position n is
 *   P[n+L] - p^L * P[n]
 * because P[n+L] = p^L * P[n] + the hash of those L characters. The rolling
 * hash gives the same value, as both use unsigned arithmetic modulo 2^32. So
 * each position's hash takes one multiply and doesn't wait for the previous
 * position's, which lets a scan compare several positions at once. The prefix
 * hashes are worked out once for each detection state, as far as the scans
 * need them, and shared by every scan of the target.
 */
typedef struct prefix_scan_t {
	const uint32_t *prefix; /* P[n] for position n */
	const uint32_t *ahead; /* P[n+L] for position n */
	uint32_t power; /* RK_PRIME to the power of L */
	int first; /* First position to compare */
	int last; /* Last position to compare */
} prefixScan;

SCAN_INLINE uint32_t prefixScanHash(const prefixScan *scan, int n) {
	return scan->ahead[n] - scan->power * scan->prefix[n];
}

/**
 * Sets the scan for the current node, working out any prefix hashes it needs.
 * It compares the positions the rolling hash visits: firstIndex, then each
 * position up to lastIndex while the node's characters are within the target.
 * @return 1 if the scan is set; 0 if the node's characters from firstIndex
 * pass the end of the target, which is when setInitialHash returns false; or
 * -1 if the prefix hashes can't cover the scan, so it uses the rolling hash
 */
static int prefixScanInit(detectionState *state, prefixScan *scan) {
	const int length = NODE(state)->length;
	const int first = state->firstIndex;
	const int64_t lastPosition =
		(int64_t)state->result->b.targetUserAgentLength - length;
	// A node with no characters has no power in POWERS, and its rolling hash
	// isn't the hash of a substring, so it keeps the rolling hash.
	if (first < 0 ||
		length <= 0 ||
		length >= (int)(sizeof(POWERS) / sizeof(POWERS[0]))) {
		return -1;
	}
	if ((int64_t)first > lastPosition) {
		return 0;
	}
	int last = (int64_t)state->lastIndex < lastPosition ?
		state->lastIndex : (int)lastPosition;
	if (last < first) {
		last = first;
	}
	const int needed = last + length;
	if (needed > PREFIX_LIMIT) {
		return -1;
	}
	if (state->prefixCount <= needed) {
		const char * const target = state->result->b.targetUserAgent;
		uint32_t * const prefix = state->prefix;
		int k = state->prefixCount;
		uint32_t hash = prefix[k - 1];
		// Four characters at a time. Each of the four hashes is the hash
		// before them times a power of the prime, plus the hash of the
		// characters since, so the next four only wait for one multiply and
		// one add, not four of each.
		for (; k + 3 <= needed; k += 4) {
			const uint32_t one = (uint32_t)target[k - 1];
			const uint32_t two = one * RK_PRIME + (uint32_t)target[k];
			const uint32_t three = two * RK_PRIME + (uint32_t)target[k + 1];
			const uint32_t four = three * RK_PRIME + (uint32_t)target[k + 2];
			prefix[k] = hash * RK_PRIME + one;
			prefix[k + 1] = hash * RK_PRIME_2 + two;
			prefix[k + 2] = hash * RK_PRIME_3 + three;
			hash = hash * RK_PRIME_4 + four;
			prefix[k + 3] = hash;
		}
		for (; k <= needed; k++) {
			hash = hash * RK_PRIME + (uint32_t)target[k - 1];
			prefix[k] = hash;
		}
		state->prefixCount = k;
	}
	scan->prefix = state->prefix;
	scan->ahead = state->prefix + length;
	scan->power = POWERS[length];
	scan->first = first;
	scan->last = last;
	return 1;
}

/**
 * Leaves the state as the rolling hash would at position n.
 */
SCAN_INLINE void prefixScanFinish(
	detectionState *state,
	const prefixScan *scan,
	int n) {
	state->power = scan->power;
	state->hash = prefixScanHash(scan, n);
	state->currentIndex = n;
}

/**
 * @return the first position from n whose hash is c0, c1 or c2, or -1
 */
SCAN_INLINE int prefixScanFindScalar(
	const prefixScan *scan,
	int n,
	uint32_t c0,
	uint32_t c1,
	uint32_t c2) {
	for (; n <= scan->last; n++) {
		const uint32_t hash = prefixScanHash(scan, n);
		if (hash == c0 || hash == c1 || hash == c2) {
			return n;
		}
	}
	return -1;
}

/**
 * Sets the bits of the filter for every record of the node. The records that
 * mark empty slots and collision buckets have a hash code of zero, which is
 * never looked for, so the bits they set only let a few more hashes through.
 */
static void scanFilterSet(scanFilter *filter, const GraphNode *node) {
	const GraphNodeHash * const hashes = (const GraphNodeHash*)(node + 1);
	memset(filter, 0, sizeof(scanFilter));
	for (int i = 0; i < node->hashesCount; i++) {
		const uint32_t hash = hashes[i].hashCode;
		filter->bits[0][(hash >> 5) & 7] |= UINT32_C(1) << (hash & 31);
		filter->bits[1][(hash >> 13) & 7] |= UINT32_C(1) << ((hash >> 8) & 31);
		filter->bits[2][(hash >> 21) & 7] |= UINT32_C(1) << ((hash >> 16) & 31);
		filter->bits[3][hash >> 29] |= UINT32_C(1) << ((hash >> 24) & 31);
	}
}

/**
 * @return true if the table might hold the hash, false if it can't
 */
SCAN_INLINE bool scanFilterTest(const scanFilter *filter, uint32_t hash) {
	return ((filter->bits[0][(hash >> 5) & 7] >> (hash & 31)) &
		(filter->bits[1][(hash >> 13) & 7] >> ((hash >> 8) & 31)) &
		(filter->bits[2][(hash >> 21) & 7] >> ((hash >> 16) & 31)) &
		(filter->bits[3][hash >> 29] >> ((hash >> 24) & 31)) & 1) != 0;
}

/**
 * @param filter the miss filter of the table, or NULL to look up every hash
 * @return the first position from n with a hash in the table, or -1
 */
SCAN_INLINE int prefixScanTableScalar(
	GraphNode *node,
	const prefixScan *scan,
	int n,
	const scanFilter *filter,
	uint64_t reciprocal,
	GraphNodeHash **found) {
	for (; n <= scan->last; n++) {
		const uint32_t hash = prefixScanHash(scan, n);
		if (filter == NULL || scanFilterTest(filter, hash)) {
			*found = getMatchingHashFromTablePrepared(node, hash, reciprocal);
			if (*found != NULL) {
				return n;
			}
		}
	}
	return -1;
}

#ifdef PREFIX_AVX2

static inline int lowestBit(unsigned int mask) {
#if defined(_MSC_VER) && !defined(__clang__)
	unsigned long index;
	_BitScanForward(&index, mask);
	return (int)index;
#else
	return __builtin_ctz(mask);
#endif
}

/**
 * The 256 bit set with only the bit for one byte value, for every byte value.
 * The AVX2 scan creates each set of a filter by combining one of these for
 * each record, which keeps the sets in registers.
 */
#define ONE_HOT_WORD(b, w) (((b) >> 5) == (w) ? UINT32_C(1) << ((b) & 31) : 0)
#define ONE_HOT_1(b) { \
	ONE_HOT_WORD(b, 0), ONE_HOT_WORD(b, 1), ONE_HOT_WORD(b, 2), \
	ONE_HOT_WORD(b, 3), ONE_HOT_WORD(b, 4), ONE_HOT_WORD(b, 5), \
	ONE_HOT_WORD(b, 6), ONE_HOT_WORD(b, 7) }
#define ONE_HOT_4(b) \
	ONE_HOT_1(b), ONE_HOT_1((b) + 1), ONE_HOT_1((b) + 2), ONE_HOT_1((b) + 3)
#define ONE_HOT_16(b) \
	ONE_HOT_4(b), ONE_HOT_4((b) + 4), ONE_HOT_4((b) + 8), ONE_HOT_4((b) + 12)
#define ONE_HOT_64(b) \
	ONE_HOT_16(b), ONE_HOT_16((b) + 16), ONE_HOT_16((b) + 32), \
	ONE_HOT_16((b) + 48)
#if defined(_MSC_VER) && !defined(__clang__)
__declspec(align(32))
#else
__attribute__((aligned(32)))
#endif
static const uint32_t ONE_HOT[256][8] = {
	ONE_HOT_64(0), ONE_HOT_64(64), ONE_HOT_64(128), ONE_HOT_64(192) };

/**
 * Whether the processor and operating system support AVX2. Worked out on first
 * use. Threads that race to work it out all store the same value, so relaxed
 * order is enough. The read and the write are atomic so that neither is a data
 * race. Visual Studio reads and writes an aligned volatile int in one access.
 */
static volatile int avx2Supported = -1;
#if defined(_MSC_VER) && !defined(__clang__)
#define AVX2_READ() (avx2Supported)
#define AVX2_WRITE(v) (avx2Supported = (v))
#else
#define AVX2_READ() __atomic_load_n(&avx2Supported, __ATOMIC_RELAXED)
#define AVX2_WRITE(v) __atomic_store_n(&avx2Supported, (v), __ATOMIC_RELAXED)
#endif

/**
 * Asks the processor directly. __builtin_cpu_supports needs symbols from the
 * compiler's own runtime library, which Rust doesn't link on macOS.
 */
#if defined(_MSC_VER) && !defined(__clang__)
#define CPUID(r, leaf) __cpuidex(r, leaf, 0)
#define XCR0() ((unsigned int)_xgetbv(0))
#else
#define CPUID(r, leaf) __cpuid_count(leaf, 0, r[0], r[1], r[2], r[3])
#define XCR0() readXcr0()
static unsigned int readXcr0(void) {
	unsigned int low, high;
	__asm__ __volatile__("xgetbv" : "=a"(low), "=d"(high) : "c"(0));
	(void)high;
	return low;
}
#endif

static bool hasAvx2(void) {
	int supported = AVX2_READ();
	if (supported < 0) {
		int registers[4];
		const int osXSaveAndAvx = (1 << 27) | (1 << 28);
		supported = 0;
		CPUID(registers, 0);
		if (registers[0] >= 7) {
			CPUID(registers, 1);
			if ((registers[2] & osXSaveAndAvx) == osXSaveAndAvx &&
				(XCR0() & 6) == 6) {
				CPUID(registers, 7);
				supported = (registers[1] & (1 << 5)) != 0 ? 1 : 0;
			}
		}
		AVX2_WRITE(supported);
	}
	return supported == 1;
}

/**
 * The hashes of the eight positions from n.
 */
#define PREFIX_HASHES_AVX2(scan, n, power) _mm256_sub_epi32( \
	_mm256_loadu_si256((const __m256i*)((scan)->ahead + (n))), \
	_mm256_mullo_epi32( \
		_mm256_loadu_si256((const __m256i*)((scan)->prefix + (n))), \
		(power)))

/**
 * prefixScanFindScalar for eight positions at a time.
 */
TARGET_AVX2 static int prefixScanFindAvx2(
	const prefixScan *scan,
	uint32_t c0,
	uint32_t c1,
	uint32_t c2) {
	int n = scan->first;
	const __m256i power = _mm256_set1_epi32((int)scan->power);
	const __m256i v0 = _mm256_set1_epi32((int)c0);
	const __m256i v1 = _mm256_set1_epi32((int)c1);
	const __m256i v2 = _mm256_set1_epi32((int)c2);
	for (; n + 7 <= scan->last; n += 8) {
		const __m256i hash = PREFIX_HASHES_AVX2(scan, n, power);
		const __m256i equal = _mm256_or_si256(
			_mm256_or_si256(
				_mm256_cmpeq_epi32(hash, v0),
				_mm256_cmpeq_epi32(hash, v1)),
			_mm256_cmpeq_epi32(hash, v2));
		const int mask = _mm256_movemask_ps(_mm256_castsi256_ps(equal));
		if (mask != 0) {
			return n + lowestBit((unsigned int)mask);
		}
	}
	return prefixScanFindScalar(scan, n, c0, c1, c2);
}

/**
 * The top bit of each lane is set if the filter's set for one byte of a hash
 * has that byte's bit. The permute picks the 32 bits that hold the bit from
 * the low three bits of each lane of byte >> 5, and the shift moves bit
 * (byte & 31) to the top.
 */
#define SCAN_FILTER_AVX2(set, bytes, low5) _mm256_sllv_epi32( \
	_mm256_permutevar8x32_epi32((set), _mm256_srli_epi32((bytes), 5)), \
	_mm256_andnot_si256((bytes), (low5)))

/**
 * prefixScanTableScalar for eight positions at a time. The miss filter is
 * tested for all eight, and the table is only read for those that pass it, in
 * position order.
 */
TARGET_AVX2 static int prefixScanTableAvx2(
	GraphNode *node,
	const prefixScan *scan,
	uint64_t reciprocal,
	GraphNodeHash **found) {
	int n = scan->first;
	scanFilter filter;
	const __m256i power = _mm256_set1_epi32((int)scan->power);
	const __m256i low5 = _mm256_set1_epi32(31);
	// Create the filter as scanFilterSet does. A hash code's bytes are in
	// memory from the lowest, as this only builds for x64 and 32-bit x86.
	__m256i set0 = _mm256_setzero_si256();
	__m256i set1 = _mm256_setzero_si256();
	__m256i set2 = _mm256_setzero_si256();
	__m256i set3 = _mm256_setzero_si256();
	const byte *record = (const byte*)(node + 1);
	const byte * const end =
		record + (size_t)node->hashesCount * sizeof(GraphNodeHash);
	for (; record < end; record += sizeof(GraphNodeHash)) {
		set0 = _mm256_or_si256(
			set0, _mm256_load_si256((const __m256i*)ONE_HOT[record[0]]));
		set1 = _mm256_or_si256(
			set1, _mm256_load_si256((const __m256i*)ONE_HOT[record[1]]));
		set2 = _mm256_or_si256(
			set2, _mm256_load_si256((const __m256i*)ONE_HOT[record[2]]));
		set3 = _mm256_or_si256(
			set3, _mm256_load_si256((const __m256i*)ONE_HOT[record[3]]));
	}
	for (; n + 7 <= scan->last; n += 8) {
		const __m256i hash = PREFIX_HASHES_AVX2(scan, n, power);
		const __m256i pass = _mm256_and_si256(
			_mm256_and_si256(
				SCAN_FILTER_AVX2(set0, hash, low5),
				SCAN_FILTER_AVX2(set1, _mm256_srli_epi32(hash, 8), low5)),
			_mm256_and_si256(
				SCAN_FILTER_AVX2(set2, _mm256_srli_epi32(hash, 16), low5),
				SCAN_FILTER_AVX2(set3, _mm256_srli_epi32(hash, 24), low5)));
		unsigned int mask =
			(unsigned int)_mm256_movemask_ps(_mm256_castsi256_ps(pass));
		while (mask != 0) {
			const int position = n + lowestBit(mask);
			*found = getMatchingHashFromTablePrepared(
				node,
				prefixScanHash(scan, position),
				reciprocal);
			if (*found != NULL) {
				return position;
			}
			mask &= mask - 1;
		}
	}
	if (n > scan->last) {
		return -1;
	}
	// The last few positions use the scalar scan with the same filter.
	_mm256_storeu_si256((__m256i*)filter.bits[0], set0);
	_mm256_storeu_si256((__m256i*)filter.bits[1], set1);
	_mm256_storeu_si256((__m256i*)filter.bits[2], set2);
	_mm256_storeu_si256((__m256i*)filter.bits[3], set3);
	return prefixScanTableScalar(node, scan, n, &filter, reciprocal, found);
}

#endif

/**
 * @return the first position whose hash is c0, c1 or c2, or -1
 */
SCAN_INLINE int prefixScanFind(
	const prefixScan *scan,
	uint32_t c0,
	uint32_t c1,
	uint32_t c2) {
#ifdef PREFIX_AVX2
	if (scan->last - scan->first >= 7 && hasAvx2()) {
		return prefixScanFindAvx2(scan, c0, c1, c2);
	}
#endif
	return prefixScanFindScalar(scan, scan->first, c0, c1, c2);
}

/**
 * The prefix hash form of scanTable.
 * @return the first position with a hash in the table, or -1
 */
static int prefixScanTable(
	GraphNode *node,
	const prefixScan *scan,
	GraphNodeHash **found) {
	const uint64_t reciprocal = (UINT64_C(1) << 32) / (uint32_t)node->modulo;
	scanFilter filter;
	*found = NULL;
	const int positions = scan->last - scan->first + 1;
	if (node->hashesCount <= FIFTYONE_DEGREES_SCAN_FILTER_MAX_RECORDS &&
		positions >= FIFTYONE_DEGREES_SCAN_FILTER_MIN_POSITIONS &&
		node->hashesCount <=
		positions * FIFTYONE_DEGREES_SCAN_FILTER_RECORDS_PER_POSITION) {
#ifdef PREFIX_AVX2
		if (hasAvx2()) {
			return prefixScanTableAvx2(node, scan, reciprocal, found);
		}
#endif
		scanFilterSet(&filter, node);
		return prefixScanTableScalar(
			node,
			scan,
			scan->first,
			&filter,
			reciprocal,
			found);
	}
	return prefixScanTableScalar(
		node,
		scan,
		scan->first,
		NULL,
		reciprocal,
		found);
}

/**
 * The prefix hash form of the exact scan of a list node, which leaves the state
 * as the rolling hash scan would.
 * @return the matching record, or NULL if the scan found none
 */
static GraphNodeHash* prefixScanList(
	detectionState *state,
	GraphNode *node,
	const prefixScan *scan) {
	GraphNodeHash *nodeHash = NULL;
	GraphNodeHash * const hashes = (GraphNodeHash*)(node + 1);
	int position = scan->first;
	if (node->modulo == 0) {
		if (node->hashesCount == 2 || node->hashesCount == 3) {
			GraphNodeHash * const last = hashes + node->hashesCount - 1;
			const int n = prefixScanFind(
				scan,
				hashes[0].hashCode,
				hashes[1].hashCode,
				last->hashCode);
			if (n >= 0) {
				const uint32_t hash = prefixScanHash(scan, n);
				nodeHash = hash == hashes[0].hashCode ? hashes :
					hash == hashes[1].hashCode ? hashes + 1 : last;
				position = n;
			}
			else {
				position = scan->last;
			}
		}
		else {
			for (position = scan->first; position <= scan->last; position++) {
				nodeHash = GraphGetMatchingHashFromListNodeSearch(
					node,
					prefixScanHash(scan, position));
				if (nodeHash != NULL) {
					break;
				}
			}
			if (nodeHash == NULL) {
				position = scan->last;
			}
		}
	}
	else if (GRAPH_NODE_IS_HASH_TABLE(node)) {
		const int n = prefixScanTable(node, scan, &nodeHash);
		position = n >= 0 ? n : scan->last;
	}
	// Any other modulo cannot index the records of the node safely, so no hash
	// is looked for, and the state stays at the first position.
	prefixScanFinish(state, scan, position);
	return nodeHash;
}

/**
 * Extend the search range by the size defined by the drift parameter.
 * @param match to extend the range in.
 */
static void applyDrift(detectionState *state) {
	state->firstIndex =
		state->firstIndex >= state->allowedDrift ?
		state->firstIndex - state->allowedDrift :
		0;
	state->lastIndex =
		state->lastIndex + state->allowedDrift < 
			(int)state->result->b.targetUserAgentLength ?
		state->lastIndex + state->allowedDrift :
		(int)state->result->b.targetUserAgentLength - 1;
}

/**
 * Get the next node to evaluate from a node with multiple hash records, or
 * the device index if a leaf node has been reached. The current node and
 * device index are updated in the match structure.
 * @param match
 */
static void evaluateListNode(detectionState *state) {
	GraphNodeHash *nodeHash = NULL;
	int initialFirstIndex = state->firstIndex;
	int initialLastIndex = state->lastIndex;

	if (state->currentDepth >= state->breakDepth &&
		state->allowedDifference > 0 &&
		state->allowedDrift > 0) {
		// DIFFERENCE + DRIFT
		// A match was still not found, and both the drift and difference
		// features are enabled, so search again with both tolerances.
		// Note the drift has already been applied to the match structure.
		if (setInitialHash(state)) {
			do {
				nodeHash =
					getMatchingHashFromListNodeWithinDifference(state);
			} while (nodeHash == NULL && advanceSearch(state));
			if (nodeHash != NULL) {
				// A match was found within the difference and drift
				// tolerances, so update the drift. The difference has been
				// updated in the call to get the node, so there is no need
				// to update again here.
				state->drift = MAX(
					state->drift,
					state->currentIndex < initialFirstIndex ?
					initialFirstIndex - state->currentIndex :
					state->currentIndex - initialLastIndex);
			}
		}
	}
	else if (state->currentDepth >= state->breakDepth &&
		state->allowedDifference > 0) {
		// DIFFERENCE
		// A match was not found, and the difference feature is enabled, so
		// search again allowing for the difference tolerance.
		if (setInitialHash(state)) {
			do {
				nodeHash =
					getMatchingHashFromListNodeWithinDifference(state);
			} while (nodeHash == NULL && advanceSearch(state));
		}
	}
	else if (state->currentDepth >= state->breakDepth &&
		state->allowedDrift > 0) {
		// DRIFT
		// A match was not found, and the drift feature is enabled, so
		// search again in the extended range defined by the drift.
		applyDrift(state);
		if (setInitialHash(state)) {
			do {
				nodeHash = GraphGetMatchingHashFromListNode(
					NODE(state),
					state->hash);
			} while (nodeHash == NULL && advanceSearch(state));
			if (nodeHash != NULL) {
				// A match was found within the drift tolerance, so update
				// the drift.
				state->drift = MAX(
					state->drift,
					state->currentIndex < initialFirstIndex ?
					initialFirstIndex - state->currentIndex :
					state->currentIndex - initialLastIndex);
			}
		}
	}
	else {
		// Use the prefix hashes of the target where they cover the scan, and
		// otherwise set the match structure with the initial hash value.
		prefixScan scan;
		if (prefixScanInit(state, &scan) > 0) {
			nodeHash = prefixScanList(state, NODE(state), &scan);
		}
		else if (setInitialHash(state)) {
			GraphNode * const node = NODE(state);
			rollingHash rolling;
			rollingHashInit(&rolling, state);
			// The table vs binary-search decision depends only on the node's
			// modulo, which is constant for the duration of this scan. Resolve
			// it once here rather than re-testing it for every rolled hash.
			if (node->modulo == 0) {
				if (node->hashesCount == 2 || node->hashesCount == 3) {
					nodeHash = scanSmallList(node, &rolling);
				}
				else {
					// Loop between the first and last indexes checking the
					// hash values.
					do {
						nodeHash = GraphGetMatchingHashFromListNodeSearch(
							node,
							rolling.hash);
					} while (nodeHash == NULL && rollingHashAdvance(&rolling));
				}
			}
			else if (GRAPH_NODE_IS_HASH_TABLE(node)) {
				nodeHash = scanTable(node, &rolling);
			}
			// Any other modulo cannot index the records of the node safely, so
			// no hash is looked for and the unmatched branch is taken.
			state->hash = rolling.hash;
			state->currentIndex = rolling.index;
		}
	}
	
	// Reset the first and last indexes as they may have been changed by the
	// drift option.
	state->firstIndex = initialFirstIndex;
	state->lastIndex = initialLastIndex;

	if (nodeHash != NULL) {
		// A match occurred and the hash value was found. Use the offset
		// to either find another node to evaluate or the device index.
		updateMatchedUserAgent(state);
#ifdef DEBUG
		traceRoute(state, nodeHash);
#endif
		setNextNode(state, nodeHash->nodeOffset);
		state->matchedNodes++;
	}
	else {
		// No matching hash value was found. Use the unmatched node offset
		// to find another node to evaluate or the device index.
#ifdef DEBUG
		traceRoute(state, NULL);
#endif
		setNextNode(state, NODE(state)->unmatchedNodeOffset);
	}
}

/**
 * Get the next node to evaluate from a node with a single hash record, or
 * the device index if a leaf node has been reached. The current node and
 * device index are updated in the match structure.
 * @param match
 */
static void evaluateBinaryNode(detectionState *state) {
	uint32_t difference, currentDifference;
	GraphNodeHash *hashes = HASHES(state);
	int initialFirstIndex = state->firstIndex;
	int initialLastIndex = state->lastIndex;
	bool found = false;
	if (state->currentDepth >= state->breakDepth &&
		state->allowedDrift > 0 &&
		state->allowedDifference > 0) {
		// DIFFERENCE + DRIFT
		// A match was still not found, and both the drift and difference
		// features are enabled, so search again with both tolerances.
		// Note the drift has already been applied to the match structure.
		if (setInitialHash(state)) {
			difference = abs((int)(state->hash - hashes->hashCode));
			while (advanceSearch(state)) {
				currentDifference = abs((int)(state->hash - hashes->hashCode));
				if (currentDifference < difference) {
					difference = currentDifference;
				}
			}
			if ((int)difference <= state->allowedDifference) {
				// A match was found within the difference and drift
				// tolerances, so update the difference and drift, and set the
				// found flag.
				state->difference += difference;
				if (state->currentIndex < initialFirstIndex) {
					state->drift = MAX(
						state->drift,
						initialFirstIndex - state->currentIndex);
				}
				else if (state->currentIndex > initialLastIndex) {
					state->drift = MAX(
						state->drift,
						state->currentIndex - initialLastIndex);
				}
				found = true;
			}
		}
	}
	else if (state->currentDepth >= state->breakDepth &&
		state->allowedDifference > 0) {
		// DIFFERENCE
		// A match was not found, and the difference feature is enabled, so
		// search again allowing for the difference tolerance.
		if (setInitialHash(state)) {
			difference = abs((int)(state->hash - hashes->hashCode));
			while (advanceSearch(state)) {
				currentDifference = abs((int)(state->hash - hashes->hashCode));
				if (currentDifference < difference) {
					difference = currentDifference;
				}
			}
			if ((int)difference <= state->allowedDifference) {
				// A match was found within the difference tolerance, so update
				// the difference and set the found flag. 
				state->difference += difference;
				found = true;
			}
		}
	}
	else if (state->currentDepth >= state->breakDepth &&
		state->allowedDrift > 0) {
		// DRIFT
		// A match was not found, and the drift feature is enabled, so
		// search again in the extended range defined by the drift.
		applyDrift(state);
		if (setInitialHash(state)) {
			while (state->hash != hashes->hashCode && advanceSearch(state)) {
			}
			if (state->hash == hashes->hashCode) {
				// A match was found within the drift tolerance, so update the
				// drift and set the found flag.
				state->drift = MAX(
					state->drift,
					state->currentIndex < initialFirstIndex ?
					initialFirstIndex - state->currentIndex :
					state->currentIndex - initialLastIndex);
				found = true;
			}
		}
	}
	else {
		// Use the prefix hashes of the target where they cover the scan, and
		// otherwise roll the hash.
		prefixScan scan;
		if (prefixScanInit(state, &scan) > 0) {
			const uint32_t code = hashes->hashCode;
			const int n = prefixScanFind(&scan, code, code, code);
			prefixScanFinish(state, &scan, n >= 0 ? n : scan.last);
			found = n >= 0;
		}
		else if (setInitialHash(state)) {
			rollingHash rolling;
			rollingHashInit(&rolling, state);
			// Keep rolling the hash until the hash is found or the last index is
			// reached and there is no possibility of finding the hash value.
			while (rolling.hash != hashes->hashCode &&
				rollingHashAdvance(&rolling)) {
			}
			state->hash = rolling.hash;
			state->currentIndex = rolling.index;
			found = rolling.hash == hashes->hashCode;
		}
		// Otherwise the node's characters pass the end of the target. No hash
		// was worked out, so nothing is found.
	}
	
	

	// Reset the first and last indexes as they may have been changed by the
	// drift option.
	state->firstIndex = initialFirstIndex;
	state->lastIndex = initialLastIndex;

	if (found == true) {
		// A match occurred and the hash value was found. Use the offset
		// to either find another node to evaluate or the device index.
		updateMatchedUserAgent(state);
#ifdef DEBUG
		traceRoute(state, hashes);
#endif
		setNextNode(state, hashes->nodeOffset);
		state->matchedNodes++;
	}
	else {
		// No matching hash value was found. Use the unmatched node offset
		// to find another node to evaluate or the device index.
#ifdef DEBUG
		traceRoute(state, NULL);
#endif
		setNextNode(state, NODE(state)->unmatchedNodeOffset);
	}
}

static bool processFromRoot(
	DataSetHash *dataSet,
	uint32_t rootNodeOffset,
	detectionState *state) {
	Exception *exception = state->exception;
	(void)exception; // Not used when exceptions are disabled.
	int previouslyMatchedNodes = state->matchedNodes;
	state->currentDepth = 0;
	// Set the state to the current root node.
	if (getNode(state, rootNodeOffset) == NULL) {
		if (EXCEPTION_OKAY) {
			// Only set the exception if a more precise one was not
			// set by the get method.
			EXCEPTION_SET(COLLECTION_FAILURE);
		}
		// Return false as we cannot continue with a null node. The caller
		// will check that the walk failed.
		state->failed = true;
		return false;
	}
	else {
		// Set the default flags and indexes.
		state->firstIndex = NODE(state)->firstIndex;
		state->lastIndex = NODE(state)->lastIndex;
		state->complete = false;
	}

	// A route through a valid graph visits each node at most once, so it is
	// never longer than the number of nodes in the graph. A route that is
	// longer has met a cycle, which only a corrupt node can make. A streaming
	// profile reads nodes on demand, and where its file handles are shared,
	// as they are with processes forked after the data set was created, a
	// node can be read from the wrong place. Report corrupt data rather than
	// follow the cycle forever.
	const uint32_t maxSteps = dataSet->header.nodes.count;
	uint32_t steps = 0;
	do {
		if (steps++ >= maxSteps) {
			COLLECTION_RELEASE(dataSet->nodes, &state->node);
			state->node.data.ptr = NULL;
			EXCEPTION_SET(CORRUPT_DATA);
			state->failed = true;
			return false;
		}
		if (isTolerantSearch(state)) {
			useSearchAllowance(state, SEARCH_NODE_WORK);
		}
		if (NODE(state)->hashesCount == 1) {
			// If there is only 1 hash then it's a binary node.
			evaluateBinaryNode(state);
		}
		else {
			// More than 1 hash indicates a list node with multiple children.
			evaluateListNode(state);
		}
		if (state->failed) {
			// There is no node to evaluate next.
			return false;
		}
		state->iterations++;
		state->currentDepth++;
		if (isTolerantSearch(state) && state->searchAllowance == 0) {
			// The search has used the work it is allowed, so it ends here. The
			// caller removes anything it matched.
			if (state->complete == false) {
				COLLECTION_RELEASE(dataSet->nodes, &state->node);
				state->node.data.ptr = NULL;
			}
			return false;
		}
	} while (state->complete == false && EXCEPTION_OKAY);
	if (EXCEPTION_FAILED) {
		return false;
	}
	return state->matchedNodes > previouslyMatchedNodes;
}

#ifdef DEBUG
static void addTraceRootName(
	detectionState *state,
	const char *key,
	Component *component,
	Header *header) {
	Exception* exception = state->exception;
	Item componentNameItem;
	GraphTraceNode *node;
	DataReset(&componentNameItem.data);
	String* componentName = StringGet(
		state->dataSet->strings, 
		component->nameOffset, 
		&componentNameItem, 
		exception);
	if (EXCEPTION_FAILED) {
		return;
	}
	node = GraphTraceCreate(
		"%s %s %s", 
		STRING(componentName),
		header->name,
		key);
	COLLECTION_RELEASE(state->dataSet->strings, &componentNameItem);
	GraphTraceAppend(state->result->trace, node);
}
#endif

/**
 * Puts the state and the result back to how they are when nothing has matched.
 * A search with drift or difference that ends early can leave what it matched
 * so far.
 */
static void resetMatch(detectionState *state) {
	ResultUserAgent * const result = &state->result->b;
	state->matchedNodes = 0;
	state->difference = 0;
	state->drift = 0;
	if (result->matchedUserAgent != NULL) {
		memset(
			result->matchedUserAgent,
			'_',
			state->dataSet->config.b.maxMatchedUserAgentLength);
	}
}

/**
 * Searches the graph with the drift and difference in the state, starting from
 * the deepest node the exact search evaluated and then from each node before
 * it, until there is a match or the work allowed is used.
 */
static bool processRootTolerant(
	detectionState *state,
	DataSetHash *dataSet,
	uint32_t rootNodeOffset,
	int depth) {
	Exception *exception = state->exception;
	bool matched = false;
	(void)exception; // Not used when exceptions are disabled.
	state->breakDepth = depth;
	while (matched == false &&
		state->breakDepth > 0 &&
		state->searchAllowance > 0 &&
		state->failed == false &&
		EXCEPTION_OKAY) {
		matched = processFromRoot(dataSet, rootNodeOffset, state);
		state->breakDepth--;
	}
	if (state->searchAllowance == 0) {
		resetMatch(state);
	}
	return matched;
}

static bool processRoot(
	detectionState* state,
	DataSetHash* dataSet,
	uint32_t rootNodeOffset) {
	Exception *exception = state->exception;
	(void)exception; // Not used when exceptions are disabled.

	// Initial result without drift or difference being applied.
	bool matched = processFromRoot(dataSet, rootNodeOffset, state);
	if (matched) return true;

	// A walk that failed, for example on a corrupt node, fails again from
	// the same root, so do not repeat it with drift or difference.
	if (state->failed || EXCEPTION_FAILED) return false;

	// Record the depth in case more attempts are needed.
	int depth = state->currentDepth;

	// Apply difference if configured.
	if (dataSet->config.difference > 0) {
		state->allowedDifference = dataSet->config.difference;
		matched = processRootTolerant(
			state,
			dataSet,
			rootNodeOffset,
			depth);
		state->allowedDifference = 0;
		if (matched) return true;
	}

	// Apply drift if configured.
	if (dataSet->config.drift > 0) {
		state->allowedDrift = dataSet->config.drift;
		matched = processRootTolerant(
			state,
			dataSet,
			rootNodeOffset,
			depth);
		state->allowedDrift = 0;
		if (matched) return true;
	}

	// Apply both drift and difference if configured.
	if (dataSet->config.difference > 0 &&
		dataSet->config.drift > 0) {
		state->allowedDifference = dataSet->config.difference;
		state->allowedDrift = dataSet->config.drift;
		matched = processRootTolerant(
			state,
			dataSet,
			rootNodeOffset,
			depth);
		state->allowedDifference = 0;
		state->allowedDrift = 0;
	}
	return matched;
}

static bool processRoots(
	detectionState *state,
	DataSetHash *dataSet,
	uint32_t componentIndex,
	Component *component,
	HashRootNodes *rootNodes) {
	Exception *exception = state->exception;
	bool matched = false;
	(void)exception; // Not used when exceptions are disabled.

	// First try searching in the performance graph if it is enabled.
	if (dataSet->config.usePerformanceGraph == true) {
#ifdef DEBUG
		if (dataSet->config.traceRoute == true) {
			// Add the start point to the trace if it is enabled (and we are in
			// a debug build).
			addTraceRootName(
				state,
				"Performance",
				component,
				&dataSet->b.b.uniqueHeaders->items[
					state->result->b.uniqueHttpHeaderIndex]);
		}
#endif
		// Find a match from the performance graph, starting from the performance
		// graph root defined by the root nodes structure.
		matched = processRoot(state, dataSet, rootNodes->performanceNodeOffset);
		if (matched) {
			// Increment the performance matches used to track which method has
			// been used to get the result.
			state->performanceMatches++;
		}
	}

	// Now try searching in the predictive graph if it is enabled and there was
	// no match found in the performance graph.
	if (matched == false &&
		state->failed == false &&
		EXCEPTION_OKAY &&
		dataSet->config.usePredictiveGraph == true) {
#ifdef DEBUG
		if (dataSet->config.traceRoute == true) {
			// Add the start point to the trace if it is enabled (and we are in
			// a debug build).
			addTraceRootName(
				state,
				"Predictive",
				component,
				&dataSet->b.b.uniqueHeaders->items[
					state->result->b.uniqueHttpHeaderIndex]);
		}
#endif
		// Find a match from the predictive graph, starting from the predictive
		// graph root defined by the root nodes structure.
		matched = processRoot(state, dataSet, rootNodes->predictiveNodeOffset);
		if (matched) {
			// Increment the predictive matches used to track which method has
			// been used to get the result.
			state->predictiveMatches++;
		}
	}

	// If there is still no matched node and the unmatched (or default) not and
	// profile should be returned then set the profile offset for the component
	// to the default.
	if (matched == false && dataSet->config.b.allowUnmatched) {
		state->result->profileOffsets[componentIndex] =
			component->defaultProfileOffset;
	}

	return matched;
}

/**
 * INDEX OF PROFILES BY VALUE
 */

/**
 * The values of one indexed property, used while the index of profiles by
 * value is built.
 */
typedef struct value_profiles_range_t {
	uint32_t firstValueIndex; /* Index of the property's first value */
	uint32_t valuesCount; /* Number of values the property has */
	uint32_t firstKey; /* Key of the property's first value */
} valueProfilesRange;

/**
 * Holds the ids of the profiles found when every profile is read.
 */
typedef struct value_profiles_ids_t {
	uint32_t *profileIds; /* Array to set the ids in, or NULL */
	uint32_t length; /* Number of ids the array can hold */
	uint32_t count; /* Number of profiles found */
} valueProfilesIds;

static int valueProfilesCompareRanges(const void *a, const void *b) {
	const uint32_t x = ((const valueProfilesRange*)a)->firstValueIndex;
	const uint32_t y = ((const valueProfilesRange*)b)->firstValueIndex;
	return x < y ? -1 : (x > y ? 1 : 0);
}

/**
 * Frees an index of profiles by value. The names and the arrays for each
 * property are in the memory of the index itself.
 */
static void valueProfilesFree(HashValueProfiles *index) {
	if (index->profiles != NULL) {
		Free(index->profiles);
	}
	if (index->starts != NULL) {
		Free(index->starts);
	}
	Free(index);
}

/**
 * Allocates the bytes, or returns NULL when a size_t cannot hold them, which
 * on a 32 bit build it might not.
 */
static void* valueProfilesMalloc(uint64_t bytes) {
	return (uint64_t)(size_t)bytes == bytes ? Malloc((size_t)bytes) : NULL;
}

/**
 * True when the name at the index is not null and does not repeat a name
 * before it in the list.
 */
static bool valueProfilesIsNewName(const char **names, uint32_t index) {
	if (names[index] == NULL) {
		return false;
	}
	for (uint32_t i = 0; i < index; i++) {
		if (names[i] != NULL && strcmp(names[i], names[index]) == 0) {
			return false;
		}
	}
	return true;
}

/**
 * Creates an index holding a copy of each name in the list, in the order of
 * the list without nulls or repeats, with no property found for any of them.
 */
static HashValueProfiles* valueProfilesCreateNames(
	const char **names,
	uint32_t namesCount,
	Exception *exception) {
	uint32_t i, count = 0;
	uint64_t chars = 0;
	size_t length;
	char *copy;
	HashValueProfiles *index;
	(void)exception; // Not used when exceptions are disabled.
	for (i = 0; i < namesCount; i++) {
		if (valueProfilesIsNewName(names, i)) {
			chars += strlen(names[i]) + 1;
			count++;
		}
	}

	// The arrays for each property follow the index, and then the names,
	// which need no alignment.
	index = (HashValueProfiles*)valueProfilesMalloc(
		sizeof(HashValueProfiles) +
		(uint64_t)count * (sizeof(const char*) + sizeof(uint32_t) * 3) +
		sizeof(uint32_t) +
		chars);
	if (index == NULL) {
		EXCEPTION_SET(INSUFFICIENT_MEMORY);
		return NULL;
	}
	index->propertiesCount = count;
	index->keysCount = 0;
	index->profilesCount = 0;
	index->names = (const char**)(index + 1);
	index->propertyIndexes = (uint32_t*)(index->names + count);
	index->firstValueIndexes = index->propertyIndexes + count;
	index->firstKeys = index->firstValueIndexes + count;
	index->starts = NULL;
	index->profiles = NULL;
	copy = (char*)(index->firstKeys + count + 1);
	count = 0;
	for (i = 0; i < namesCount; i++) {
		if (valueProfilesIsNewName(names, i)) {
			length = strlen(names[i]) + 1;
			memcpy(copy, names[i], length);
			index->names[count] = copy;
			index->propertyIndexes[count] = UINT32_MAX;
			index->firstValueIndexes[count] = 0;
			index->firstKeys[count] = 0;
			copy += length;
			count++;
		}
	}
	index->firstKeys[count] = 0;
	return index;
}

/**
 * Finds the property of each name, being the first in the properties
 * collection with exactly that name as reading every profile finds it, and
 * gives its values the keys after those of the property before it in the
 * index.
 */
static StatusCode valueProfilesFindProperties(
	DataSetHash *dataSet,
	HashValueProfiles *index,
	Exception *exception) {
	Item propertyItem, nameItem;
	Property *property;
	const String *name;
	uint32_t i, p, valuesCount, found = 0;
	uint64_t keys = 0;
	const uint32_t propertiesCount = CollectionGetCount(dataSet->properties);
	const uint32_t allValuesCount = CollectionGetCount(dataSet->values);
	DataReset(&propertyItem.data);
	DataReset(&nameItem.data);
	for (p = 0; p < propertiesCount && found < index->propertiesCount; p++) {
		property = PropertyGet(
			dataSet->properties,
			p,
			&propertyItem,
			exception);
		if (property == NULL || EXCEPTION_FAILED) {
			if (property != NULL) {
				COLLECTION_RELEASE(dataSet->properties, &propertyItem);
			}
			return COLLECTION_FAILURE;
		}
		name = PropertyGetName(
			dataSet->strings,
			property,
			&nameItem,
			exception);
		if (name == NULL || EXCEPTION_FAILED) {
			if (name != NULL) {
				COLLECTION_RELEASE(dataSet->strings, &nameItem);
			}
			COLLECTION_RELEASE(dataSet->properties, &propertyItem);
			return COLLECTION_FAILURE;
		}
		for (i = 0; i < index->propertiesCount; i++) {
			if (index->propertyIndexes[i] == UINT32_MAX &&
				strcmp(&name->value, index->names[i]) == 0) {

				// A property whose values are not all in the values
				// collection is given none, so that no key reaches past the
				// collection. Its number of values is kept in its first key
				// until every property is found.
				index->propertyIndexes[i] = p;
				index->firstValueIndexes[i] = property->firstValueIndex;
				index->firstKeys[i] =
					property->firstValueIndex <= property->lastValueIndex &&
					property->lastValueIndex < allValuesCount ?
					property->lastValueIndex - property->firstValueIndex + 1 :
					0;
				found++;
				break;
			}
		}
		COLLECTION_RELEASE(dataSet->strings, &nameItem);
		COLLECTION_RELEASE(dataSet->properties, &propertyItem);
	}

	// The starts of the keys need one more entry than there are keys.
	for (i = 0; i < index->propertiesCount; i++) {
		valuesCount = index->firstKeys[i];
		index->firstKeys[i] = (uint32_t)keys;
		keys += valuesCount;
		if (keys >= UINT32_MAX) {
			EXCEPTION_SET(CORRUPT_DATA);
			return CORRUPT_DATA;
		}
	}
	index->firstKeys[index->propertiesCount] = (uint32_t)keys;
	index->keysCount = (uint32_t)keys;
	return SUCCESS;
}

/**
 * Reads every profile and, for each of its values that has a key, counts the
 * profile for the key or, once the index is sized, puts the profile in front
 * of those already placed for the key. Filling reads from the last profile to
 * the first, so the profiles of each key end up in the order of the data file.
 */
static StatusCode valueProfilesRead(
	DataSetHash *dataSet,
	HashValueProfiles *index,
	const valueProfilesRange *ranges,
	uint32_t rangesCount,
	bool fill,
	uint64_t *found,
	Exception *exception) {
	Item item;
	Profile *profile;
	const byte *values;
	uint32_t i, position, key, r, v, value;
	const uint32_t count = CollectionGetCount(dataSet->profileOffsets);
	DataReset(&item.data);
	for (i = 0; i < count; i++) {
		position = fill ? count - 1 - i : i;
		profile = ProfileGetByIndex(
			dataSet->profileOffsets,
			dataSet->profiles,
			position,
			&item,
			exception);
		if (profile == NULL || EXCEPTION_FAILED) {
			if (profile != NULL) {
				COLLECTION_RELEASE(dataSet->profiles, &item);
			}
			return COLLECTION_FAILURE;
		}

		// The values of a profile and the ranges are both in ascending order
		// of value index, so one walk along both finds each value with a key.
		// The value indexes follow the packed profile, so they can start at
		// any byte.
		values = (const byte*)(profile + 1);
		r = 0;
		v = 0;
		while (v < profile->valueCount && r < rangesCount) {
			value = UnalignedReadUint32(values + (size_t)v * sizeof(uint32_t));
			if (value < ranges[r].firstValueIndex) {
				v++;
			}
			else if (value - ranges[r].firstValueIndex >=
				ranges[r].valuesCount) {
				r++;
			}
			else {
				key = ranges[r].firstKey +
					(value - ranges[r].firstValueIndex);
				if (fill == false) {
					index->starts[key]++;
				}
				else if (index->starts[key] > 0) {
					index->profiles[--index->starts[key]] = position;
				}
				(*found)++;
				v++;
			}
		}
		COLLECTION_RELEASE(dataSet->profiles, &item);
	}
	return SUCCESS;
}

/**
 * Creates the index of the profiles holding each value of the properties
 * named. The profiles are read twice, first to count the profiles of each key
 * so that the index is allocated at its final size, and then to fill it.
 */
static StatusCode valueProfilesCreate(
	DataSetHash *dataSet,
	const char **names,
	uint32_t namesCount,
	Exception *exception) {
	StatusCode status;
	valueProfilesRange *ranges = NULL;
	uint32_t i, rangesCount = 0;
	uint64_t total = 0, counted = 0, filled = 0;
	HashValueProfiles *index = valueProfilesCreateNames(
		names,
		namesCount,
		exception);
	if (index == NULL) {
		return INSUFFICIENT_MEMORY;
	}
	status = valueProfilesFindProperties(dataSet, index, exception);

	// The starts of the keys are allocated once the properties are found and
	// the number of keys is known. The ranges have room for one more than the
	// properties, so that no memory is the only reason for a null result.
	if (status == SUCCESS) {
		index->starts = (uint32_t*)valueProfilesMalloc(
			((uint64_t)index->keysCount + 1) * sizeof(uint32_t));
		ranges = (valueProfilesRange*)valueProfilesMalloc(
			(uint64_t)index->propertiesCount * sizeof(valueProfilesRange) +
			sizeof(valueProfilesRange));
		if (index->starts == NULL || ranges == NULL) {
			EXCEPTION_SET(INSUFFICIENT_MEMORY);
			status = INSUFFICIENT_MEMORY;
		}
	}
	if (status == SUCCESS) {
		for (i = 0; i < index->propertiesCount; i++) {
			if (index->firstKeys[i + 1] > index->firstKeys[i]) {
				ranges[rangesCount].firstValueIndex =
					index->firstValueIndexes[i];
				ranges[rangesCount].valuesCount =
					index->firstKeys[i + 1] - index->firstKeys[i];
				ranges[rangesCount].firstKey = index->firstKeys[i];
				rangesCount++;
			}
		}
		memset(
			index->starts,
			0,
			sizeof(uint32_t) * ((size_t)index->keysCount + 1));
		qsort(
			ranges,
			rangesCount,
			sizeof(valueProfilesRange),
			valueProfilesCompareRanges);

		// The profiles are only read when there are values to find in them.
		if (rangesCount > 0) {
			status = valueProfilesRead(
				dataSet,
				index,
				ranges,
				rangesCount,
				false,
				&counted,
				exception);
		}
	}

	// Each key's count becomes the end of its profiles, which filling then
	// moves back to their start.
	if (status == SUCCESS) {
		if (counted > UINT32_MAX) {
			EXCEPTION_SET(CORRUPT_DATA);
			status = CORRUPT_DATA;
		}
		else {
			for (i = 0; i < index->keysCount; i++) {
				total += index->starts[i];
				index->starts[i] = (uint32_t)total;
			}
			index->starts[index->keysCount] = (uint32_t)counted;
			index->profilesCount = (uint32_t)counted;
		}
	}
	if (status == SUCCESS && counted > 0) {
		index->profiles = (uint32_t*)valueProfilesMalloc(
			counted * sizeof(uint32_t));
		if (index->profiles == NULL) {
			EXCEPTION_SET(INSUFFICIENT_MEMORY);
			status = INSUFFICIENT_MEMORY;
		}
		else {
			status = valueProfilesRead(
				dataSet,
				index,
				ranges,
				rangesCount,
				true,
				&filled,
				exception);
		}
	}

	// The profiles of each key must lie between the start of the key and the
	// start of the next, which a second read finding other values breaks.
	if (status == SUCCESS) {
		for (i = 0; i < index->keysCount && filled == counted; i++) {
			if (index->starts[i] > index->starts[i + 1]) {
				filled = 0;
			}
		}
		if (filled != counted) {
			EXCEPTION_SET(CORRUPT_DATA);
			status = CORRUPT_DATA;
		}
	}

	if (ranges != NULL) {
		Free(ranges);
	}
	if (status == SUCCESS) {
		dataSet->valueProfiles = index;
	}
	else {
		valueProfilesFree(index);
	}
	return status;
}

/**
 * Creates the index of profiles by value for the properties named. Nothing is
 * indexed when there are no names, or only nulls.
 */
static StatusCode valueProfilesInit(
	DataSetHash *dataSet,
	const char **names,
	int namesCount,
	Exception *exception) {
	for (int i = 0; names != NULL && i < namesCount; i++) {
		if (names[i] != NULL) {
			return valueProfilesCreate(
				dataSet,
				names,
				(uint32_t)namesCount,
				exception);
		}
	}
	return SUCCESS;
}

/**
 * Gets the index of the data set a reload replaces. A reload initialises the
 * new data set with the configuration of the one in use, which is the copy
 * held in that data set, so the data set is found from where that copy is.
 */
static const HashValueProfiles* valueProfilesGetReplaced(const void *config) {
	return ((const DataSetHash*)(
		(const byte*)config - offsetof(DataSetHash, config)))->valueProfiles;
}

/**
 * Finds, from the index of profiles by value, the positions in the profile
 * offsets collection of the profiles holding the value. Returns false when the
 * index cannot answer, being when there is no index or the property is not
 * one of those indexed, so that every profile has to be read instead.
 */
static bool valueProfilesGet(
	DataSetHash *dataSet,
	const char *propertyName,
	const char *valueName,
	const uint32_t **profiles,
	uint32_t *count,
	Exception *exception) {
	Item item;
	Property *property;
	long valueIndex;
	uint32_t i, first, key;
	const HashValueProfiles *index = dataSet->valueProfiles;
	*profiles = NULL;
	*count = 0;
	if (index == NULL) {
		return false;
	}

	// The name is matched exactly, as reading every profile matches it.
	for (i = 0; i < index->propertiesCount; i++) {
		if (strcmp(index->names[i], propertyName) == 0) {
			break;
		}
	}
	if (i == index->propertiesCount) {
		return false;
	}

	// No profile holds a value of a property the data file does not have.
	if (index->propertyIndexes[i] == UINT32_MAX) {
		return true;
	}

	// The value is found as reading every profile finds it.
	DataReset(&item.data);
	property = PropertyGet(
		dataSet->properties,
		index->propertyIndexes[i],
		&item,
		exception);
	if (property != NULL) {
		if (EXCEPTION_OKAY) {
			valueIndex = ValueGetIndexByNameAndType(
				dataSet->values,
				dataSet->strings,
				property,
				FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
				valueName,
				exception);
			first = index->firstValueIndexes[i];
			if (valueIndex >= 0 &&
				EXCEPTION_OKAY &&
				(uint32_t)valueIndex >= first &&
				(uint32_t)valueIndex - first <
				index->firstKeys[i + 1] - index->firstKeys[i]) {
				key = index->firstKeys[i] + ((uint32_t)valueIndex - first);
				*count = index->starts[key + 1] - index->starts[key];
				if (*count > 0) {
					*profiles = index->profiles + index->starts[key];
				}
			}
		}
		COLLECTION_RELEASE(dataSet->properties, &item);
	}
	return true;
}

/**
 * Passes each profile at the positions to the callback, whatever it returns,
 * as reading every profile does for the profiles it finds.
 */
static uint32_t valueProfilesIterate(
	DataSetHash *dataSet,
	const uint32_t *profiles,
	uint32_t count,
	void *state,
	ProfileIterateMethod callback,
	Exception *exception) {
	Item item;
	uint32_t i, iterated = 0;
	DataReset(&item.data);
	for (i = 0; i < count && EXCEPTION_OKAY; i++) {
		if (ProfileGetByIndex(
			dataSet->profileOffsets,
			dataSet->profiles,
			profiles[i],
			&item,
			exception) != NULL) {
			if (EXCEPTION_OKAY) {
				callback(state, &item);
				iterated++;
			}
			COLLECTION_RELEASE(dataSet->profiles, &item);
		}
	}
	return iterated;
}

static bool valueProfilesAddId(void *state, Item *item) {
	valueProfilesIds *ids = (valueProfilesIds*)state;
	if (ids->profileIds != NULL && ids->count < ids->length) {
		ids->profileIds[ids->count] = ((Profile*)item->data.ptr)->profileId;
	}
	ids->count++;
	return true;
}

/**
 * DATA INITIALISE AND RESET METHODS
 */

static void resetDataSet(DataSetHash *dataSet) {
	DataSetDeviceDetectionReset(&dataSet->b);
	ListReset(&dataSet->componentsList);
	dataSet->componentsAvailable = NULL;
	dataSet->componentHeaders = NULL;
	dataSet->components = NULL;
	dataSet->maps = NULL;
	dataSet->rootNodes = NULL;
	dataSet->nodes = NULL;
	dataSet->profileOffsets = NULL;
	dataSet->profiles = NULL;
	dataSet->properties = NULL;
	dataSet->strings = NULL;
	dataSet->values = NULL;
	dataSet->valueProfiles = NULL;
}

static void freeDataSet(void *dataSetPtr) {
	DataSetHash *dataSet = (DataSetHash*)dataSetPtr;

	// Free the component headers.
	if (dataSet->componentHeaders != NULL) {
		for (uint32_t i = 0; i < dataSet->componentsList.count; i++) {
			Free(dataSet->componentHeaders[i]);
		}
		Free(dataSet->componentHeaders);
	}

	// Free the index of profiles by value.
	if (dataSet->valueProfiles != NULL) {
		valueProfilesFree(dataSet->valueProfiles);
		dataSet->valueProfiles = NULL;
	}

	// Free the common data set fields.
	DataSetDeviceDetectionFree(&dataSet->b);

	// Free the memory used for the lists and collections.
	ListFree(&dataSet->componentsList);
	if (dataSet->componentsAvailable != NULL) {
		Free(dataSet->componentsAvailable);
		dataSet->componentsAvailable = NULL;
	}
	FIFTYONE_DEGREES_COLLECTION_FREE(dataSet->strings);
	FIFTYONE_DEGREES_COLLECTION_FREE(dataSet->components);
	FIFTYONE_DEGREES_COLLECTION_FREE(dataSet->properties);
	FIFTYONE_DEGREES_COLLECTION_FREE(dataSet->maps);
	FIFTYONE_DEGREES_COLLECTION_FREE(dataSet->values);
	FIFTYONE_DEGREES_COLLECTION_FREE(dataSet->profiles);
	FIFTYONE_DEGREES_COLLECTION_FREE(dataSet->rootNodes);
	FIFTYONE_DEGREES_COLLECTION_FREE(dataSet->nodes);
	FIFTYONE_DEGREES_COLLECTION_FREE(dataSet->profileOffsets);

	// Finally free the memory used by the resource itself as this is always
	// allocated within the Hash init manager method.
	Free(dataSet);
}

static long initGetHttpHeaderString(
	void *state,
	uint32_t index,
	Item *nameItem) {
	DataSetHash *dataSet =
		(DataSetHash*)((stateWithException*)state)->state;
	Exception *exception = ((stateWithException*)state)->exception;
	uint32_t i = 0, c = 0;
	Component *component = COMPONENT(dataSet, c);
	c++;
	while (component != NULL) {
		if (index < i + component->keyValuesCount) {
			const ComponentKeyValuePair *keyValue =
				ComponentGetKeyValuePair(
					component,
					(uint16_t)(index - i),
					exception);
			nameItem->collection = NULL;
			const CollectionKey stringKey = {
				{keyValue->key},
				CollectionKeyType_String,
			};
			dataSet->strings->get(
				dataSet->strings,
				&stringKey,
				nameItem,
				exception);
			return keyValue->key;
		}
		i += component->keyValuesCount;
		component = COMPONENT(dataSet, c);
		c++;
	}
	return -1;
}

static const String* initGetPropertyString(
	void *state,
	uint32_t index,
	Item *item) {
	const String *name = NULL;
	Item propertyItem;
	Property *property;
	DataSetHash *dataSet = (DataSetHash*)((stateWithException*)state)->state;
	Exception *exception = ((stateWithException*)state)->exception;
	uint32_t propertiesCount = CollectionGetCount(dataSet->properties);
	DataReset(&item->data);
	if (index < propertiesCount) {
		DataReset(&propertyItem.data);
		item->collection = NULL;
		item->handle = NULL;
		const CollectionKey propertyKey = {
			{index},
			CollectionKeyType_Property,
		};
		property = (Property*)dataSet->properties->get(
			dataSet->properties,
			&propertyKey,
			&propertyItem,
			exception);
		if (property != NULL) {
			if (EXCEPTION_OKAY) {
				name = PropertyGetName(
					dataSet->strings,
					property,
					item,
					exception);
			}
			COLLECTION_RELEASE(dataSet->properties, &propertyItem);
		}
	}
	return name;
}

static bool initOverridesFilter(
	void *state, 
	uint32_t requiredPropertyIndex) {
	int overridingRequiredPropertyIndex;
	byte valueType = 0;
	DataSetHash *dataSet =
		(DataSetHash*)((stateWithException*)state)->state;
	Exception *exception = ((stateWithException*)state)->exception;
	if (requiredPropertyIndex < dataSet->b.b.available->count) {
		overridingRequiredPropertyIndex =
			OverridesGetOverridingRequiredPropertyIndex(
				dataSet->b.b.available,
				requiredPropertyIndex);
		if (overridingRequiredPropertyIndex >= 0 &&
			(uint32_t)overridingRequiredPropertyIndex <
			dataSet->b.b.available->count) {
			// There is a property which calculates the override value for this
			// property, so it is overridable.
			valueType = PropertyGetValueType(
				dataSet->properties,
				dataSet->b.b.available->items[overridingRequiredPropertyIndex]
					.propertyIndex,
				exception);
		}
		else {
			// This property itself calculates an override value for another,
			// so it should be overridable to remove it once it has been used.
			valueType = PropertyGetValueType(
				dataSet->properties,
				dataSet->b.b.available->items[requiredPropertyIndex]
					.propertyIndex,
				exception);
		}
		return valueType == FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_JAVASCRIPT;
	}
	return false;
}

static StatusCode initComponentsAvailable(
	DataSetHash *dataSet,
	Exception *exception) {
	uint32_t i;
	Property *property;
	Item item;
	DataReset(&item.data);

	// Set the componentsAvailable flag to avoid performing device detection
	// for components that have no required properties.
	for (i = 0; i < dataSet->b.b.available->count; i++) {
		property = PropertyGet(
			dataSet->properties,
			dataSet->b.b.available->items[i].propertyIndex,
			&item,
			exception);
		if (property == NULL || EXCEPTION_FAILED) {
			return COLLECTION_FAILURE;
		}
		if (property->componentIndex >= dataSet->componentsList.count) {
			COLLECTION_RELEASE(dataSet->properties, &item);
			EXCEPTION_SET(CORRUPT_DATA);
			return CORRUPT_DATA;
		}
		dataSet->componentsAvailable[property->componentIndex] = true;
		// Record the component, so that it is known without reading the
		// property again.
		dataSet->b.b.available->items[i].componentIndex =
			property->componentIndex;
		COLLECTION_RELEASE(dataSet->properties, &item);
	}

	// The device id is composed from the profile of every component, so all of
	// them must be resolved even where they have no available property.
	if (dataSet->b.b.available->allComponentsRequired) {
		for (i = 0; i < dataSet->componentsList.count; i++) {
			dataSet->componentsAvailable[i] = true;
		}
	}

	// Count the number of components with available properties. Needed when
	// creating results to allocate sufficient capacity for all the components.
	dataSet->componentsAvailableCount = 0;
	for (i = 0; i < dataSet->componentsList.count; i++) {
		if (dataSet->componentsAvailable[i]) {
			dataSet->componentsAvailableCount++;
		}
	}

	return SUCCESS;
}

static int findPropertyIndexByName(
	Collection *properties,
	Collection *strings,
	char *name,
	Exception *exception) {
	int index;
	int foundIndex = -1;
	Property *property;
	const String *propertyName;
	Item propertyItem, nameItem;
	int count = CollectionGetCount(properties);
	DataReset(&propertyItem.data);
	DataReset(&nameItem.data);
	for (index = 0; index < count && foundIndex == -1; index++) {
		property = PropertyGet(
			properties,
			index,
			&propertyItem,
			exception);
		if (property != NULL &&
			EXCEPTION_OKAY) {
			propertyName = PropertyGetName(
				strings,
				property,
				&nameItem,
				exception);
			if (propertyName != NULL && EXCEPTION_OKAY) {
				if (StringCompare(name, &propertyName->value) == 0) {
					foundIndex = index;
				}
				COLLECTION_RELEASE(strings, &nameItem);
			}
			COLLECTION_RELEASE(properties, &propertyItem);
		}
	}
	return foundIndex;
}

static void initGetEvidenceProperty(
	DataSetHash *dataSet,
	PropertyAvailable* availableProperty,
	EvidenceProperties* evidenceProperties,
	int* count,
	char* componentName,
	char* relatedPropertyName,
	Exception* exception) {
	int index;
	const Component* component;
	const Property* property;
	const String* name;
	Item propertyItem, nameItem;
	DataReset(&propertyItem.data);
	DataReset(&nameItem.data);

	// Get the property to check its component.
	property = PropertyGet(
		dataSet->properties,
		availableProperty->propertyIndex,
		&propertyItem,
		exception);
	if (property != NULL && EXCEPTION_OKAY) {

		// Get the name of the component which the property belongs to.
		component = COMPONENT(dataSet, property->componentIndex);
		if (component == NULL) {
			COLLECTION_RELEASE(dataSet->properties, &propertyItem);
			EXCEPTION_SET(CORRUPT_DATA);
			return;
		}
		name = StringGet(
			dataSet->strings,
			component->nameOffset,
			&nameItem,
			exception);

		// If the component name matches the component of interest, then
		// find the related property name, and if it's available then add
		// it to the array, if the array is provided.
		if (name != NULL && EXCEPTION_OKAY) {
			if (StringCompare(componentName, &name->value) == 0) {
				index = findPropertyIndexByName(
					dataSet->properties,
					dataSet->strings,
					relatedPropertyName,
					exception);
				if (index >= 0) {
					if (evidenceProperties != NULL) {
						evidenceProperties->items[*count] = index;
					}
					(*count)++;
				}
			}
			COLLECTION_RELEASE(dataSet->strings, &nameItem);
		}
		COLLECTION_RELEASE(dataSet->properties, &propertyItem);
	}
}

static void initGetEvidencePropertyRelated(
	DataSetHash* dataSet,
	PropertyAvailable* availableProperty,
	EvidenceProperties* evidenceProperties,
	int* count,
	char* suffix,
	Exception* exception) {
	const Property* property;
	const String* name;
	const String* const availableName = (String*)availableProperty->name.data.ptr;
	int requiredLength = ((int)strlen(suffix)) + availableName->size - 1;
	Item propertyItem, nameItem;
	DataReset(&propertyItem.data);
	DataReset(&nameItem.data);
	int propertiesCount = CollectionGetCount(dataSet->properties);
	for (int propertyIndex = 0; 
		propertyIndex < propertiesCount && EXCEPTION_OKAY; 
		propertyIndex++) {
		property = PropertyGet(
			dataSet->properties,
			propertyIndex,
			&propertyItem,
			exception);
		if (property != NULL && EXCEPTION_OKAY) {
			name = StringGet(
				dataSet->strings,
				property->nameOffset,
				&nameItem,
				exception);
			if (name != NULL && EXCEPTION_OKAY) {
				if (requiredLength == name->size -1 &&
					// Check that the available property matches the start of
					// the possible related property.
					StringCompareLength(
						&availableName->value,
						&name->value,
						(size_t)availableName->size - 1) == 0 && 
					// Check that the related property has a suffix that 
					// matches the one provided to the method.
					StringCompare(
						&name->value + availableName->size - 1, 
						suffix) == 0) {
					if (evidenceProperties != NULL) {
						evidenceProperties->items[*count] = propertyIndex;
					}
					(*count)++;
				}
				COLLECTION_RELEASE(dataSet->strings, &nameItem);
			}
			COLLECTION_RELEASE(dataSet->properties, &propertyItem);
		}
	}
}

uint32_t initGetEvidenceProperties(
	void* state,
	fiftyoneDegreesPropertyAvailable* availableProperty,
	fiftyoneDegreesEvidenceProperties* evidenceProperties) {
	int count = 0;
	DataSetHash* dataSet =
		(DataSetHash*)((stateWithException*)state)->state;
	Exception* exception = ((stateWithException*)state)->exception;

	// If the property is part of the HardwarePlatform component then add the
	// additional property JavaScriptHardwareProfile as this can be used to get
	// evidence from JavaScript.
	initGetEvidenceProperty(
		dataSet, 
		availableProperty,
		evidenceProperties,
		&count,
		"HardwarePlatform",
		"JavaScriptHardwareProfile", 
		exception);
	if (EXCEPTION_FAILED) {
		return 0;
	}

	// Any properties that have a suffix of JavaScript and are associated with
	// an available property should also be added. These are used to gather
	// evidence from JavaScript that might impact the value returned.
	initGetEvidencePropertyRelated(
		dataSet,
		availableProperty,
		evidenceProperties,
		&count,
		"JavaScript",
		exception);

	return (uint32_t)count;
}

static StatusCode initPropertiesAndHeaders(
	DataSetHash *dataSet,
	PropertiesRequired *properties,
	Exception *exception) {
	stateWithException state;
	state.state = (void*)dataSet;
	state.exception = exception;
	StatusCode status = DataSetDeviceDetectionInitPropertiesAndHeaders(
		&dataSet->b,
		properties,
		&state,
		initGetPropertyString,
		initGetHttpHeaderString,
		initOverridesFilter,
		initGetEvidenceProperties,
		exception);
	return status;
}

static StatusCode initIndicesPropertyProfile(
	DataSetHash* dataSet,
	Exception* exception) {
	StatusCode status = FIFTYONE_DEGREES_STATUS_NOT_SET;
	if (dataSet->config.b.b.propertyValueIndex == true) {
		dataSet->b.b.indexPropertyProfile = IndicesPropertyProfileCreate(
			dataSet->profiles,
			dataSet->profileOffsets,
			dataSet->b.b.available,
			dataSet->values,
			exception);
		if (dataSet->b.b.indexPropertyProfile != NULL && EXCEPTION_OKAY) {
			status = FIFTYONE_DEGREES_STATUS_SUCCESS;
		}
#ifndef FIFTYONE_DEGREES_EXCEPTIONS_DISABLED
		// The exception will only be available if not disabled.
		else if (exception != NULL) {
			status = exception->status;
		}
#endif
	}
	else {
		dataSet->b.b.indexPropertyProfile = NULL;
		status = FIFTYONE_DEGREES_STATUS_SUCCESS;
	}
	return status;
}

// True if every key of the component is the unique id of a header, which
// tells a component whose headers could not be found from one whose array
// could not be allocated, with or without an exception.
static bool hasHeaderForEveryKey(Component* component, Headers* headers) {
	for (uint16_t i = 0; i < component->keyValuesCount; i++) {
		const ComponentKeyValuePair* keyValue =
			(&component->firstKeyValuePair) + i;
		if (HeadersGetHeaderFromUniqueId(headers, keyValue->key) == NULL) {
			return false;
		}
	}
	return true;
}

static StatusCode initComponentHeaders(
	DataSetHash* dataSet,
	Exception* exception) {
	
	// Create the memory to store an array of pointers to headers in. They start
	// as null because freeing the data set frees them all, even if only some
	// are created.
	const size_t headersSize =
		sizeof(HeaderPtrs) * dataSet->componentsList.count;
	dataSet->componentHeaders = (HeaderPtrs**)Malloc(headersSize);
	if (dataSet->componentHeaders == NULL) {
		EXCEPTION_SET(INSUFFICIENT_MEMORY);
		return INSUFFICIENT_MEMORY;
	}
	memset(dataSet->componentHeaders, 0, headersSize);

	// For each component get the headers array.
	for (uint32_t i = 0; i < dataSet->componentsList.count; i++) {
		Component* component = COMPONENT(dataSet, i);
		dataSet->componentHeaders[i] = ComponentGetHeaders(
			component,
			dataSet->b.b.uniqueHeaders,
			exception);
		if (dataSet->componentHeaders[i] == NULL) {
			return hasHeaderForEveryKey(
				component,
				dataSet->b.b.uniqueHeaders) ?
				INSUFFICIENT_MEMORY : CORRUPT_DATA;
		}
	}
	return SUCCESS;
}

// Initialize the gethighentropyvalues check feature that prevents the GHEV
// javascript being returned as a value if all the required headers are already
// present.
static void initGetHighEntropyValues(
	DataSetHash* dataSet,
	Exception* exception) {
	
	// Initialise the get high entropy values data structure.
	GhevDeviceDetectionInit(
		&dataSet->b, 
		dataSet->properties, 
		dataSet->values, 
		dataSet->strings, 
		exception);

	// Clean up if an exception occurred, such as a failed allocation.
	if (EXCEPTION_FAILED) {
		if (dataSet->b.ghevHeaders != NULL) {
			Free(dataSet->b.ghevHeaders);
		}
		dataSet->b.ghevHeaders = NULL;
	}
}

static StatusCode readHeaderFromMemory(
	MemoryReader *reader,
	const DataSetHashHeader *header) {

	// MemoryAdvance below only reports an overrun once the copy has already
	// read past the end, so the space is checked here instead. The pointers
	// are compared before subtracting because a negative size puts lastByte
	// behind current.
	if (reader->current > reader->lastByte ||
		(size_t)(reader->lastByte - reader->current) <
		sizeof(DataSetHashHeader)) {
		return CORRUPT_DATA;
	}

	// Copy the bytes that make up the dataset header.
	if (memcpy(
		(void*)header,
		(const void*)reader->current,
		sizeof(DataSetHashHeader)) != header) {
		return CORRUPT_DATA;
	}

	// Move the current pointer to the next data structure.
	return MemoryAdvance(reader, sizeof(DataSetHashHeader)) == true ?
		SUCCESS : CORRUPT_DATA;
}

static StatusCode checkHeaderVersion(const DataSetHashHeader *header) {
	if (!(header->versionMajor ==
		FIFTYONE_DEGREES_HASH_TARGET_VERSION_MAJOR &&
		header->versionMinor ==
		FIFTYONE_DEGREES_HASH_TARGET_VERSION_MINOR)) {
		return INCORRECT_VERSION;
	}
	return SUCCESS;
}

static StatusCode checkVersion(DataSetHash *dataSet) {
	return checkHeaderVersion(&dataSet->header);
}

/**
 * Gets the status for a failure, which is the exception's if it holds one. An
 * exception holding success was not cleared before the call, which stops the
 * init methods in the same way.
 */
static StatusCode getFailureStatus(
	StatusCode status,
	Exception *exception) {
#ifdef FIFTYONE_DEGREES_EXCEPTIONS_DISABLED
	(void)exception;
#else
	if (EXCEPTION_FAILED) {
		return exception->status == SUCCESS ? INVALID_INPUT : exception->status;
	}
#endif
	return status;
}

static StatusCode initDataSetPost(
	DataSetHash *dataSet, 
	Exception *exception) {
	uint32_t i;

	// Initialise the components lists. A list short of the count fails, which
	// the status shows whether or not there is an exception to show it.
	ComponentInitList(
		dataSet->components,
		&dataSet->componentsList,
		dataSet->header.components.count,
		exception);
	if (EXCEPTION_FAILED ||
		dataSet->componentsList.count < dataSet->header.components.count) {
		return getFailureStatus(
			dataSet->componentsList.items == NULL ?
				INSUFFICIENT_MEMORY : CORRUPT_DATA,
			exception);
	}

	// Initialise the components which have required properties.
	dataSet->componentsAvailable = Malloc(
		sizeof(bool) * dataSet->componentsList.count);
	if (dataSet->componentsAvailable == NULL) {
		EXCEPTION_SET(INSUFFICIENT_MEMORY);
		return INSUFFICIENT_MEMORY;
	}

	for (i = 0; i < dataSet->componentsList.count; i++) {
		dataSet->componentsAvailable[i] = false;
	}
	return SUCCESS;
}

static StatusCode initWithMemory(
	DataSetHash *dataSet,
	MemoryReader *reader,
	Exception *exception) {
	StatusCode status = SUCCESS;

	// Indicate that the data is in memory and there is no connection to the
	// source data file.
	dataSet->b.b.isInMemory = true;

	// Check that the reader is configured correctly.
	if (reader->current == NULL) {
		return NULL_POINTER;
	}

	// Copy the bytes that form the header from the start of the memory
	// location to the data set data.ptr provided.
	status = readHeaderFromMemory(reader, &dataSet->header);
	if (status != SUCCESS) {
		return status;
	}

	// Check the version.
	status = checkVersion(dataSet);
	if (status != SUCCESS) {
		return status;
	}

	// Create each of the collections.
	uint32_t stringsCount = dataSet->header.strings.count;
	UnalignedWriteUint32((void*)&dataSet->header.strings.count, 0);
	COLLECTION_CREATE_MEMORY(strings)
	UnalignedWriteUint32((void*)&dataSet->header.strings.count, stringsCount);

	// Override the header count so that the variable collection can work.
	uint32_t componentCount = dataSet->header.components.count;
	UnalignedWriteUint32((void*)&dataSet->header.components.count, 0);
	COLLECTION_CREATE_MEMORY(components)
	UnalignedWriteUint32(
		(void*)&dataSet->header.components.count,
		componentCount);

	COLLECTION_CREATE_MEMORY(maps)
	COLLECTION_CREATE_MEMORY(properties)
	COLLECTION_CREATE_MEMORY(values)
		
	uint32_t profileCount = dataSet->header.profiles.count;
	UnalignedWriteUint32((void*)&dataSet->header.profiles.count, 0);
	COLLECTION_CREATE_MEMORY(profiles)
	UnalignedWriteUint32((void*)&dataSet->header.profiles.count, profileCount);
		
	COLLECTION_CREATE_MEMORY(rootNodes);

	uint32_t nodesCount = dataSet->header.nodes.count;
	UnalignedWriteUint32((void*)&dataSet->header.nodes.count, 0);
	COLLECTION_CREATE_MEMORY(nodes)
	UnalignedWriteUint32((void*)&dataSet->header.nodes.count, nodesCount);

	COLLECTION_CREATE_MEMORY(profileOffsets)

	/* Check that the current pointer equals the last byte */
	if (reader->lastByte != reader->current) {
		return POINTER_OUT_OF_BOUNDS;
	}

	return initDataSetPost(dataSet, exception);
}

static StatusCode initInMemory(
	DataSetHash *dataSet,
	Exception *exception) {
	MemoryReader reader;

	// Read the data from the source file into memory using the reader to
	// store the pointer to the first and last bytes.
	StatusCode status = DataSetInitInMemory(
		&dataSet->b.b, 
		&reader);
	if (status != SUCCESS) {
		return status;
	}

	// Use the memory reader to initialize the Hash data set.
	status = initWithMemory(dataSet, &reader, exception);

	return status;
}

static StatusCode initDataSet(DataSetHash *dataSet, ConfigHash **config) {
	// If no config has been provided then use the balanced configuration.
	if (*config == NULL) {
		*config = &HashBalancedConfig;
	}

	// Reset the data set so that if a partial initialise occurs some memory
	// can freed.
	resetDataSet(dataSet);

	// Copy the configuration into the data set to ensure it's always 
	// available in cases where the source configuration gets freed.
	memcpy((void*)&dataSet->config, *config, sizeof(ConfigHash));
	dataSet->b.b.config = &dataSet->config;
	ConfigHash *copy = (ConfigHash*)&dataSet->config;
	DEFAULT_CONCURRENCY(copy, strings);
	DEFAULT_CONCURRENCY(copy, components);
	DEFAULT_CONCURRENCY(copy, maps);
	DEFAULT_CONCURRENCY(copy, properties);
	DEFAULT_CONCURRENCY(copy, values);
	DEFAULT_CONCURRENCY(copy, profiles);
	DEFAULT_CONCURRENCY(copy, rootNodes);
	DEFAULT_CONCURRENCY(copy, nodes);
	DEFAULT_CONCURRENCY(copy, profileOffsets);

	// The names are copied as well, for the same reason.
	return DataSetCopyTempDirs(&dataSet->b.b);
}

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY

static StatusCode readHeaderFromFile(
	FILE *file,
	const DataSetHashHeader *header) {

	// Read the bytes that make up the dataset header.
	if (fread(
		(void*)header,
		sizeof(DataSetHashHeader),
		1,
		file) != 1) {
		return CORRUPT_DATA;
	}

	return SUCCESS;
}

/**
 * HOLDING WHAT THE REQUIRED PROPERTIES READ
 *
 * With loadRequiredPropertiesOnly, a caller that names some of the properties
 * only reads part of the values and the strings. Only the values of the
 * required properties, and the strings those values use, are held in memory,
 * in whole records, and the rest of both reads from the file with no cache.
 * The profiles, nodes and every other collection follow their own settings.
 *
 * The strings are created reading from the file, as the required properties
 * are not known yet. The values are created as configured, as creating the
 * property index reads the values of every profile, and are replaced once the
 * data set is created.
 */

/** What is worked out before anything is held. */
typedef struct held_plan_t {
	byte* buffer; /* Used to scan records */
	CollectionHeldStrings strings; /* The strings the required values use */
	CollectionHeldRange* values; /* The stretches of the values to hold */
	uint32_t valuesCount; /* Number of stretches of the values */
} heldPlan;

/** What creating a values collection needs. */
typedef struct held_create_t {
	DataSetHash* dataSet;
	FILE* file;
} heldCreateState;

static void heldPlanFree(heldPlan* plan) {
	if (plan->buffer != NULL) {
		Free(plan->buffer);
	}
	if (plan->values != NULL) {
		Free(plan->values);
	}
	CollectionHeldStringsFree(&plan->strings);
}

static void heldPlanScanValue(void* state, const byte* record) {
	heldPlan* const plan = (heldPlan*)state;
	CollectionHeldStringsAdd(
		&plan->strings,
		(uint32_t)((const Value*)record)->nameOffset,
		0);
}

/**
 * Gets the offset after the string at the offset provided.
 */
static uint32_t heldStringEnd(
	void* state,
	const uint32_t offset,
	const uint32_t tag,
	Exception* exception) {
	const DataSetHash* const dataSet = (const DataSetHash*)state;
	Item item;
	uint32_t end = offset;
	(void)tag;
	DataReset(&item.data);
	const String* const string = StringGet(
		dataSet->strings,
		offset,
		&item,
		exception);
	if (string != NULL) {
		if (EXCEPTION_OKAY) {
			end += (uint32_t)(sizeof(uint16_t) + string->size);
		}
		COLLECTION_RELEASE(dataSet->strings, &item);
	}
	return end;
}

/**
 * Plans to hold the values of each required property, and records the strings
 * they use.
 */
static StatusCode heldPlanProperties(
	DataSetHash* dataSet,
	FILE* file,
	heldPlan* plan,
	Exception* exception) {
	const PropertiesAvailable* const available = dataSet->b.b.available;
	const uint32_t valueCount = dataSet->values->count;
	const uint32_t valueBytes = dataSet->values->elementSize;
	if (valueBytes < sizeof(Value)) {
		return CORRUPT_DATA;
	}
	plan->values = (CollectionHeldRange*)Malloc(
		sizeof(CollectionHeldRange) * available->count);
	if (plan->values == NULL) {
		return INSUFFICIENT_MEMORY;
	}
	for (uint32_t i = 0; i < available->count; i++) {
		Item item;
		DataReset(&item.data);
		const Property* const property = PropertyGet(
			dataSet->properties,
			available->items[i].propertyIndex,
			&item,
			exception);
		if (property == NULL || EXCEPTION_FAILED) {
			if (property != NULL) {
				COLLECTION_RELEASE(dataSet->properties, &item);
			}
			return COLLECTION_FAILURE;
		}
		const uint32_t first = property->firstValueIndex;
		const uint32_t last = property->lastValueIndex;
		COLLECTION_RELEASE(dataSet->properties, &item);
		if (first <= last && last < valueCount) {
			CollectionHeldRangeAdd(
				plan->values,
				&plan->valuesCount,
				first,
				last + 1);
			const StatusCode status = CollectionHeldScan(
				file,
				plan->buffer,
				(uint64_t)dataSet->header.values.startPosition +
					(uint64_t)first * valueBytes,
				last - first + 1,
				valueBytes,
				heldPlanScanValue,
				plan);
			if (status != SUCCESS) {
				return status;
			}
		}
	}
	return SUCCESS;
}

/**
 * Creates a values collection from the file, reading it or loading it into
 * memory as the configuration says.
 */
static StatusCode heldCreateValues(
	void* state,
	const fiftyoneDegreesCollectionConfig* config,
	CollectionHeader header,
	Collection** collection) {
	const heldCreateState* const create = (const heldCreateState*)state;
	*collection = CollectionCreateFromFile(
		create->file,
		&create->dataSet->b.b.filePool,
		config,
		header,
		CollectionReadFileFixed);
	return *collection == NULL ? CORRUPT_DATA : SUCCESS;
}

/**
 * Holds what the plan says to hold. The strings stay, as the names of the
 * required properties are read from them while the data set is created and
 * released through them when it is freed. The values the data set was created
 * with are replaced by the held ones. Anything allocated is freed with the
 * data set if this fails.
 */
static StatusCode heldPlanApply(
	DataSetHash* dataSet,
	FILE* file,
	heldPlan* plan) {
	static const fiftyoneDegreesCollectionConfig readFromFile = { false, 0, 0 };
	heldCreateState create;
	Collection* source = NULL;
	StatusCode status = CollectionHeldApply(
		&dataSet->strings,
		file,
		dataSet->header.strings,
		0,
		false,
		plan->strings.ranges,
		plan->strings.count,
		NULL,
		NULL);
	if (status != SUCCESS) {
		return status;
	}
	create.dataSet = dataSet;
	create.file = file;
	status = heldCreateValues(
		&create,
		&readFromFile,
		dataSet->header.values,
		&source);
	if (status != SUCCESS) {
		return status;
	}
	Collection* const configured = dataSet->values;
	dataSet->values = source;
	status = CollectionHeldApply(
		&dataSet->values,
		file,
		dataSet->header.values,
		0,
		true,
		plan->values,
		plan->valuesCount,
		heldCreateValues,
		&create);
	FIFTYONE_DEGREES_COLLECTION_FREE(configured);
	return status;
}

/**
 * Holds in memory what the required properties read.
 */
static StatusCode heldInit(DataSetHash* dataSet, Exception* exception) {
	FILE* file;
	heldPlan plan;
	memset(&plan, 0, sizeof(plan));
	if (dataSet->b.b.available->count == 0) {
		return SUCCESS;
	}
	StatusCode status = FileOpen(dataSet->b.b.fileName, &file);
	if (status != SUCCESS) {
		return status;
	}
	plan.buffer = (byte*)Malloc(
		FIFTYONE_DEGREES_COLLECTION_HELD_SCAN_BUFFER_BYTES);
	status = CollectionHeldStringsInit(
		&plan.strings,
		dataSet->header.strings.length);
	if (plan.buffer == NULL || status != SUCCESS) {
		status = INSUFFICIENT_MEMORY;
	}
	else {
		status = heldPlanProperties(dataSet, file, &plan, exception);
	}
	if (status == SUCCESS && EXCEPTION_OKAY) {
		status = CollectionHeldStringsPlan(
			&plan.strings,
			heldStringEnd,
			dataSet,
			exception);
	}
	if (status == SUCCESS && EXCEPTION_OKAY) {
		// The memory used to work out the plan goes before anything is held.
		Free(plan.buffer);
		plan.buffer = NULL;
		CollectionHeldStringsFreeOffsets(&plan.strings);
		status = heldPlanApply(dataSet, file, &plan);
	}
	heldPlanFree(&plan);
	fclose(file);
	if (status == SUCCESS && EXCEPTION_FAILED) {
		status = COLLECTION_FAILURE;
	}
	return status;
}

/**
 * True when loadRequiredPropertiesOnly is set, the data set reads the file,
 * and the caller has named fewer properties than the data file has.
 */
static bool heldIsWanted(
	const DataSetHash* dataSet,
	const PropertiesRequired* properties) {
	if (dataSet->config.loadRequiredPropertiesOnly == false ||
		dataSet->config.b.b.allInMemory) {
		return false;
	}
	return PropertiesRequiredNamesFewerThan(
		properties,
		dataSet->header.properties.count);
}

/**
 * Gets the configuration to create the strings with, which reads from the file
 * when what the required properties read is to be held, as they are not known
 * yet.
 */
static const fiftyoneDegreesCollectionConfig* heldConfig(
	const fiftyoneDegreesCollectionConfig* config,
	const bool hold) {
	static const fiftyoneDegreesCollectionConfig readFromFile = { false, 0, 0 };
	return hold ? &readFromFile : config;
}

/**
 * Checks that the strings and values the hold reads from lie within the file,
 * as a collection loaded into memory is checked when it is loaded.
 */
static StatusCode heldFileStatus(const DataSetHash* dataSet) {
	const uint64_t stringsEnd =
		(uint64_t)dataSet->header.strings.startPosition +
		dataSet->header.strings.length;
	const uint64_t valuesEnd =
		(uint64_t)dataSet->header.values.startPosition +
		dataSet->header.values.length;
	const uint64_t length = (uint64_t)dataSet->b.b.filePool.length;
	return stringsEnd > length || valuesEnd > length ? CORRUPT_DATA : SUCCESS;
}

static StatusCode readDataSetFromFile(
	DataSetHash *dataSet,
	FILE *file,
	const PropertiesRequired *properties,
	bool *hold,
	Exception *exception) {
	StatusCode status = SUCCESS;

	// Copy the bytes that form the header from the start of the memory
	// location to the data set data.ptr provided.
	status = readHeaderFromFile(file, &dataSet->header);
	if (status != SUCCESS) {
		return status;
	}

	// Check the version.
	status = checkVersion(dataSet);
	if (status != SUCCESS) {
		return status;
	}

	// Create the strings collection. When only what the required properties
	// read will be held, the strings read from the file until the required
	// properties are known.
	*hold = heldIsWanted(dataSet, properties);
	if (*hold) {
		status = heldFileStatus(dataSet);
		if (status != SUCCESS) {
			return status;
		}
	}
	uint32_t stringsCount = dataSet->header.strings.count;
	UnalignedWriteUint32((void*)&dataSet->header.strings.count, 0);
	COLLECTION_CREATE_FILE_WITH_CONFIG(
		strings,
		fiftyoneDegreesStringRead,
		heldConfig(&dataSet->config.strings, *hold));
	UnalignedWriteUint32((void*)&dataSet->header.strings.count, stringsCount);

	// Override the header count so that the variable collection can work.
	uint32_t componentCount = dataSet->header.components.count;
	UnalignedWriteUint32((void*)&dataSet->header.components.count, 0);
	COLLECTION_CREATE_FILE(components, fiftyoneDegreesComponentReadFromFile);
	UnalignedWriteUint32(
		(void*)&dataSet->header.components.count,
		componentCount);
	dataSet->components->count = componentCount;

	COLLECTION_CREATE_FILE(maps, CollectionReadFileFixed);
	COLLECTION_CREATE_FILE(properties, CollectionReadFileFixed);
	COLLECTION_CREATE_FILE(values, CollectionReadFileFixed);

	// Override the header count so that the variable collection can work.
	uint32_t profileCount = dataSet->header.profiles.count;
	UnalignedWriteUint32((void*)&dataSet->header.profiles.count, 0);
	COLLECTION_CREATE_FILE(profiles, fiftyoneDegreesProfileReadFromFile);
	UnalignedWriteUint32((void*)&dataSet->header.profiles.count, profileCount);
	dataSet->profiles->count = profileCount;

	COLLECTION_CREATE_FILE(rootNodes, CollectionReadFileFixed);

	uint32_t nodesCount = dataSet->header.nodes.count;
	UnalignedWriteUint32((void*)&dataSet->header.nodes.count, 0);
	COLLECTION_CREATE_FILE(nodes, fiftyoneDegreesGraphNodeReadFromFile);
	UnalignedWriteUint32((void*)&dataSet->header.nodes.count, nodesCount);

	COLLECTION_CREATE_FILE(profileOffsets, CollectionReadFileFixed);

	return initDataSetPost(dataSet, exception);
}

#endif

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY

/**
 * Calculates the highest concurrency value to ensure sufficient file reader
 * handles are generated at initialisation to service the maximum number of
 * concurrent operations.
 * @param config being used for initialisation.
 * @return the highest concurrency value from the configuration, or 1 if no
 * concurrency values are available.
 */
static uint16_t getMaxConcurrency(const ConfigHash *config) {
	uint16_t concurrency = 1;
	MAX_CONCURRENCY(strings);
	MAX_CONCURRENCY(components);
	MAX_CONCURRENCY(maps);
	MAX_CONCURRENCY(properties);
	MAX_CONCURRENCY(values);
	MAX_CONCURRENCY(profiles);
	MAX_CONCURRENCY(nodes);
	MAX_CONCURRENCY(profileOffsets);
	return concurrency;
}

static StatusCode initWithFile(
	DataSetHash *dataSet,
	const PropertiesRequired *properties,
	bool *hold,
	Exception *exception) {
	StatusCode status;
	FileHandle handle;

	// Initialise the file read for the dataset. Create as many readers as
	// there will be concurrent operations.
	status = FilePoolInit(
		&dataSet->b.b.filePool,
		dataSet->b.b.fileName,
		getMaxConcurrency(&dataSet->config),
		exception);
	if (status != SUCCESS || EXCEPTION_FAILED) {
		return status;
	}

	// Create a new file handle for the read operation. The file handle can't
	// come from the pool of handles because there may only be one available
	// in the pool and it will be needed for some initialisation activities.
	status = FileOpen(dataSet->b.b.fileName, &handle.file);
	if (status != SUCCESS) {
		return status;
	}

	// Read the data set from the source.
	status = readDataSetFromFile(
		dataSet,
		handle.file,
		properties,
		hold,
		exception);
	if (status != SUCCESS || EXCEPTION_FAILED) {
		fclose(handle.file);
		return status;
	}

	// Before closing the file handle, clean up any other temp files which are
	// not in use.
#ifndef __APPLE__
	if (dataSet->config.b.b.useTempFile == true) {
		FileDeleteUnusedTempFiles(
			dataSet->b.b.masterFileName,
			dataSet->config.b.b.tempDirs,
			dataSet->config.b.b.tempDirCount,
			sizeof(DataSetHashHeader));
	}
#endif
	// Close the file handle.
	fclose(handle.file);

	return status;
}

#endif

static StatusCode initDataSetFromFileIndexing(
	void *dataSetBase,
	const void *configBase,
	PropertiesRequired *properties,
	const char **indexedProperties,
	int indexedPropertiesCount,
	const char *fileName,
	Exception *exception) {
	DataSetHash *dataSet = (DataSetHash*)dataSetBase;
	ConfigHash *config = (ConfigHash*)configBase;
	StatusCode status = NOT_SET;
#ifndef FIFTYONE_DEGREES_MEMORY_ONLY
	bool hold = false;
#endif

	// Common data set initialisation actions.
	status = initDataSet(dataSet, &config);
	if (status != SUCCESS) {
		return status;
	}

	// Initialise the super data set with the filename and configuration
	// provided.
	status = DataSetInitFromFile(
		&dataSet->b.b,
		fileName,
		sizeof(DataSetHashHeader));
	if (status != SUCCESS) {
		return status;
	}

	// If there is no collection configuration then the entire data file should
	// be loaded into memory. Otherwise use the collection configuration to
	// partially load data into memory and cache the rest.
	if (config->b.b.allInMemory == true) {
		status = initInMemory(dataSet, exception);
	}
	else {
#ifndef FIFTYONE_DEGREES_MEMORY_ONLY
		status = initWithFile(dataSet, properties, &hold, exception);
#else
		status = INVALID_CONFIG;
#endif
	}

	// Return the status code if something has gone wrong.
	if (status != SUCCESS || EXCEPTION_FAILED) {
		// Delete the temp file if one has been created.
		if (config->b.b.useTempFile == true) {
			FileDelete(dataSet->b.b.fileName);
		}
		return status;
	}

	// Initialise the required properties and headers and check the
	// initialisation was successful.
	status = initPropertiesAndHeaders(dataSet, properties, exception);
	if (status != SUCCESS || EXCEPTION_FAILED) {
		// Delete the temp file if one has been created.
		if (config->b.b.useTempFile == true) {
			FileDelete(dataSet->b.b.fileName);
		}
		return status;
	}

	// Initialise the components available to flag which components have
	// properties which are to be returned (i.e. available properties).
	status = initComponentsAvailable(dataSet, exception);
	if (status != SUCCESS || EXCEPTION_FAILED) {
		if (config->b.b.useTempFile == true) {
			FileDelete(dataSet->b.b.fileName);
		}
		return status;
	}

	// Initialise the index for properties and profiles to values.
	status = initIndicesPropertyProfile(dataSet, exception);
	if (status != SUCCESS || EXCEPTION_FAILED) {
		if (config->b.b.useTempFile == true) {
			FileDelete(dataSet->b.b.fileName);
		}
		return status;
	}

	// Initialise the headers for each component.
	status = initComponentHeaders(dataSet, exception);
	if (status != SUCCESS || EXCEPTION_FAILED) {
		if (config->b.b.useTempFile == true) {
			FileDelete(dataSet->b.b.fileName);
		}
		return status;
	}

	// Initialise the index of the profiles holding each value of the
	// properties to index.
	status = valueProfilesInit(
		dataSet,
		indexedProperties,
		indexedPropertiesCount,
		exception);
	if (status != SUCCESS || EXCEPTION_FAILED) {
		if (config->b.b.useTempFile == true) {
			FileDelete(dataSet->b.b.fileName);
		}
		return status;
	}

	initGetHighEntropyValues(dataSet, exception);

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY
	// Now the data set is created, hold what the required properties read.
	if (hold && EXCEPTION_OKAY) {
		status = heldInit(dataSet, exception);
		if (status != SUCCESS || EXCEPTION_FAILED) {
			if (config->b.b.useTempFile == true) {
				FileDelete(dataSet->b.b.fileName);
			}
			return status;
		}
	}
#endif

	return status;
}

/**
 * Initialises the data set a reload creates from a file. The reload methods
 * from FIFTYONE_DEGREES_DATASET_RELOAD call it, and it indexes the properties
 * the data set it replaces indexed.
 */
static StatusCode initDataSetFromFile(
	void *dataSetBase,
	const void *configBase,
	PropertiesRequired *properties,
	const char *fileName,
	Exception *exception) {
	const HashValueProfiles *index = valueProfilesGetReplaced(configBase);
	return initDataSetFromFileIndexing(
		dataSetBase,
		configBase,
		properties,
		index == NULL ? NULL : index->names,
		index == NULL ? 0 : (int)index->propertiesCount,
		fileName,
		exception);
}

fiftyoneDegreesStatusCode fiftyoneDegreesHashInitManagerFromFile(
	fiftyoneDegreesResourceManager *manager,
	fiftyoneDegreesConfigHash *config,
	fiftyoneDegreesPropertiesRequired *properties,
	const char *fileName,
	fiftyoneDegreesException *exception) {
	return HashInitManagerFromFileWithIndexedProperties(
		manager,
		config,
		properties,
		fileName,
		NULL,
		0,
		exception);
}

fiftyoneDegreesStatusCode
fiftyoneDegreesHashInitManagerFromFileWithIndexedProperties(
	fiftyoneDegreesResourceManager *manager,
	fiftyoneDegreesConfigHash *config,
	fiftyoneDegreesPropertiesRequired *properties,
	const char *fileName,
	const char **indexedProperties,
	int indexedPropertiesCount,
	fiftyoneDegreesException *exception) {

	// A null configuration means the balanced one, which uses a graph.
	if (config != NULL &&
		config->usePerformanceGraph == false &&
		config->usePredictiveGraph == false) {
		return INVALID_CONFIG;
	}

	// The init methods show some failures only in the exception, so they are
	// always given one, and the status returned carries those failures.
	Exception ownException;
	if (exception == NULL) {
		exception = &ownException;
		EXCEPTION_CLEAR;
	}

	DataSetHash *dataSet = (DataSetHash*)Malloc(sizeof(DataSetHash));
	if (dataSet == NULL) {
		EXCEPTION_SET(INSUFFICIENT_MEMORY);
		return INSUFFICIENT_MEMORY;
	}

	StatusCode status = initDataSetFromFileIndexing(
		dataSet,
		config,
		properties,
		indexedProperties,
		indexedPropertiesCount,
		fileName,
		exception);
	if (status == SUCCESS) {
		status = getFailureStatus(status, exception);
	}
	if (status != SUCCESS) {
		// Nothing below has taken ownership of the data set, so it is freed
		// here on every failure. Without this a failed initialisation leaks
		// it along with the file pool's open handles.
		freeDataSet(dataSet);
		return status;
	}
	ResourceManagerInit(manager, dataSet, &dataSet->b.b.handle, freeDataSet);
	if (dataSet->b.b.handle == NULL) {
		freeDataSet(dataSet);
		status = INSUFFICIENT_MEMORY;
	}
	return status;
}

size_t fiftyoneDegreesHashSizeManagerFromFile(
	fiftyoneDegreesConfigHash *config,
	fiftyoneDegreesPropertiesRequired *properties,
	const char *fileName,
	fiftyoneDegreesException *exception) {
	size_t allocated;
	ResourceManager manager;
	StatusCode status;

	// Count the memory this thread allocates, and no other thread's.
	MemoryTrackingStartMeasuring();

	// Initialise the manager with the tracking methods in use to determine
	// the amount of memory that is allocated. The init method has freed its
	// memory and not set up the manager unless it worked, so only then is
	// there a manager to free. Otherwise the caller needs the status.
	status = HashInitManagerFromFile(
		&manager,
		config,
		properties,
		fileName,
		exception);
	if (status != SUCCESS) {
		EXCEPTION_SET(status);
	}
	else if (EXCEPTION_OKAY) {
		ResourceManagerFree(&manager);
	}

	// Get the total maximum amount of allocated memory needed for the manager
	// and associated resources.
	allocated = MemoryTrackingGetMax();

	// Check that all the memory has been freed.
	assert(MemoryTrackingGetAllocated() == 0);

	// Return the malloc and free methods to standard operation.
	MemoryTrackingStopMeasuring();

	return allocated;
}

static StatusCode initDataSetFromMemoryIndexing(
	void *dataSetBase,
	const void *configBase,
	PropertiesRequired *properties,
	const char **indexedProperties,
	int indexedPropertiesCount,
	void *memory,
	long size,
	Exception *exception) {
	StatusCode status = SUCCESS;
	MemoryReader reader;
	DataSetHash *dataSet = (DataSetHash*)dataSetBase;
	ConfigHash *config = (ConfigHash*)configBase;

	// Common data set initialisation actions.
	status = initDataSet(dataSet, &config);

	// If memory is to be freed when the data set is freed then record the 
	// pointer to the memory location for future reference.
	if (dataSet->config.b.b.freeData == true) {
		dataSet->b.b.memoryToFree = memory;
	}
	if (status != SUCCESS) {
		return status;
	}

	// Missing memory cannot be read. Report it before the end of the memory
	// is worked out, as no offset may be added to a null pointer.
	if (memory == NULL) {
		return NULL_POINTER;
	}

	// Set up the reader.
	reader.startByte = reader.current = (byte*)memory;
	reader.length = size;
	reader.lastByte = reader.current + size;

	// Initialise the data set from the memory reader.
	status = initWithMemory(dataSet, &reader, exception);

	// Return the status code if something has gone wrong.
	if (status != SUCCESS || EXCEPTION_FAILED) {
		return status;
	}

	// Initialise the required properties and headers.
	status = initPropertiesAndHeaders(dataSet, properties, exception);
	if (status != SUCCESS || EXCEPTION_FAILED) {
		return status;
	}

	// Initialise the components available to flag which components have
	// properties which are to be returned (i.e. available properties).
	status = initComponentsAvailable(dataSet, exception);
	if (status != SUCCESS || EXCEPTION_FAILED) {
		return status;
	}

	// Initialise the index for properties and profiles to values.
	status = initIndicesPropertyProfile(dataSet, exception);
	if (status != SUCCESS || EXCEPTION_FAILED) {
		if (config->b.b.useTempFile == true) {
			FileDelete(dataSet->b.b.fileName);
		}
		return status;
	}

	// Initialise the headers for each component.
	status = initComponentHeaders(dataSet, exception);
	if (status != SUCCESS || EXCEPTION_FAILED) {
		if (config->b.b.useTempFile == true) {
			FileDelete(dataSet->b.b.fileName);
		}
		return status;
	}

	// Initialise the index of the profiles holding each value of the
	// properties to index.
	status = valueProfilesInit(
		dataSet,
		indexedProperties,
		indexedPropertiesCount,
		exception);
	if (status != SUCCESS || EXCEPTION_FAILED) {
		if (config->b.b.useTempFile == true) {
			FileDelete(dataSet->b.b.fileName);
		}
		return status;
	}

	initGetHighEntropyValues(dataSet, exception);

	return status;
}

/**
 * Initialises the data set a reload creates from memory. The reload methods
 * from FIFTYONE_DEGREES_DATASET_RELOAD call it, and it indexes the properties
 * the data set it replaces indexed.
 */
static StatusCode initDataSetFromMemory(
	void *dataSetBase,
	const void *configBase,
	PropertiesRequired *properties,
	void *memory,
	long size,
	Exception *exception) {
	const HashValueProfiles *index = valueProfilesGetReplaced(configBase);
	return initDataSetFromMemoryIndexing(
		dataSetBase,
		configBase,
		properties,
		index == NULL ? NULL : index->names,
		index == NULL ? 0 : (int)index->propertiesCount,
		memory,
		size,
		exception);
}

fiftyoneDegreesStatusCode fiftyoneDegreesHashInitManagerFromMemory(
	fiftyoneDegreesResourceManager *manager,
	fiftyoneDegreesConfigHash *config,
	fiftyoneDegreesPropertiesRequired *properties,
	void *memory,
	long size,
	fiftyoneDegreesException *exception) {
	return HashInitManagerFromMemoryWithIndexedProperties(
		manager,
		config,
		properties,
		memory,
		size,
		NULL,
		0,
		exception);
}

fiftyoneDegreesStatusCode
fiftyoneDegreesHashInitManagerFromMemoryWithIndexedProperties(
	fiftyoneDegreesResourceManager *manager,
	fiftyoneDegreesConfigHash *config,
	fiftyoneDegreesPropertiesRequired *properties,
	void *memory,
	long size,
	const char **indexedProperties,
	int indexedPropertiesCount,
	fiftyoneDegreesException *exception) {

	// A null configuration means the balanced one, which uses a graph.
	if (config != NULL &&
		config->usePerformanceGraph == false &&
		config->usePredictiveGraph == false) {
		return INVALID_CONFIG;
	}

	// The init methods show some failures only in the exception, so they are
	// always given one, and the status returned carries those failures.
	Exception ownException;
	if (exception == NULL) {
		exception = &ownException;
		EXCEPTION_CLEAR;
	}

	DataSetHash *dataSet = (DataSetHash*)Malloc(sizeof(DataSetHash));
	if (dataSet == NULL) {
		EXCEPTION_SET(INSUFFICIENT_MEMORY);
		return INSUFFICIENT_MEMORY;
	}

	StatusCode status = initDataSetFromMemoryIndexing(
		dataSet,
		config,
		properties,
		indexedProperties,
		indexedPropertiesCount,
		memory,
		size,
		exception);
	if (status == SUCCESS) {
		status = getFailureStatus(status, exception);
	}
	if (status != SUCCESS) {
		// The memory stays with the caller until the data set is set up, so
		// it is not freed with what the data set allocated.
		dataSet->b.b.memoryToFree = NULL;
		freeDataSet(dataSet);
		return status;
	}
	ResourceManagerInit(manager, dataSet, &dataSet->b.b.handle, freeDataSet);
	if (dataSet->b.b.handle == NULL)
	{
		dataSet->b.b.memoryToFree = NULL;
		freeDataSet(dataSet);
		status = INSUFFICIENT_MEMORY;
	}
	return status;
}

size_t fiftyoneDegreesHashSizeManagerFromMemory(
	fiftyoneDegreesConfigHash *config,
	fiftyoneDegreesPropertiesRequired *properties,
	void *memory,
	long size,
	fiftyoneDegreesException *exception) {
	size_t allocated;
	ResourceManager manager;
	StatusCode status;

	// Count the memory this thread allocates, and no other thread's.
	MemoryTrackingStartMeasuring();

	// Ensure that the memory used is not freed with the data set. A null
	// configuration means the balanced one, as it does in initDataSet.
	ConfigHash sizeConfig = config != NULL ? *config : HashBalancedConfig;
	sizeConfig.b.b.freeData = false;

	// Initialise the manager with the tracking methods in use to determine
	// the amount of memory that is allocated. The init method has freed its
	// memory and not set up the manager unless it worked, so only then is
	// there a manager to free. Otherwise the caller needs the status.
	status = HashInitManagerFromMemory(
		&manager,
		&sizeConfig,
		properties,
		memory,
		size,
		exception);
	if (status != SUCCESS) {
		EXCEPTION_SET(status);
	}
	else if (EXCEPTION_OKAY) {
		ResourceManagerFree(&manager);
	}

	// Get the total maximum amount of allocated memory needed for the manager
	// and associated resources.
	allocated = MemoryTrackingGetMax();

	// Check that all the memory has been freed.
	assert(MemoryTrackingGetAllocated() == 0);

	// Return the malloc and free methods to standard operation.
	MemoryTrackingStopMeasuring();

	return allocated;
}

// Adds the profile associated with the integer profile id provided to the 
// results. Returns true if the profile could be found, otherwise false.
static bool addProfileById(
	ResultsHash *results,
	const uint32_t profileId,
	bool isOverride,
	Exception *exception) {
	uint32_t profileOffset;
	Item profileItem;
	Profile *profile;
	ResultHash *result;
	DataSetHash *dataSet = (DataSetHash*)results->b.b.dataSet;
	uint32_t i;
	if (profileId != 0 &&
		ProfileGetOffsetForProfileId(
			dataSet->profileOffsets,
			profileId,
			&profileOffset,
			exception) != NULL && EXCEPTION_OKAY) {
		DataReset(&profileItem.data);
		const CollectionKey profileKey = {
			{profileOffset},
			CollectionKeyType_Profile,
		};
		profile = (Profile*)dataSet->profiles->get(
			dataSet->profiles,
			&profileKey,
			&profileItem,
			exception);
		if (profile != NULL && EXCEPTION_OKAY) {

			// The results have an offset for each component of the data set.
			if (profile->componentIndex >= dataSet->componentsList.count) {
				COLLECTION_RELEASE(dataSet->profiles, &profileItem);
				EXCEPTION_SET(CORRUPT_DATA);
				return false;
			}

			// Ensure the results structure has sufficient items to store the 
			// profile offsets.
			if (results->count == 0) {
				results->count = 1;
				result = results->items;
				hashResultReset(dataSet, result);
				result->b.uniqueHttpHeaderIndex = -1;
			}

			// For each of the results update them to use the profile offset
			// rather than their current profile for the component.
			for (i = 0; i < results->count; i++) {
				addProfile(
					&results->items[i], 
					profile->componentIndex, 
					profileOffset,
					isOverride);
			}
			COLLECTION_RELEASE(dataSet->profiles, &profileItem);

			// A profile was found and added.
			return true;
		}
	}

	// There is no corresponding profile for the profile id.
	return false;
}

// Returns the root nodes of the component's first key that holds the name of
// the header, in any case, if one exists.
static HashRootNodes* getRootNodesForComponentHeader(
	DataSetHash* dataSet,
	Component* component,
	Header* header,
	Item* item,
	Exception* exception) {
	ComponentKeyValuePair* graphKey;
	for (int i = 0; i < component->keyValuesCount; i++) {
		graphKey = (ComponentKeyValuePair*)&component->firstKeyValuePair + i;
		if (HeaderHasUniqueId(header, graphKey->key)) {
			return getRootNodes(
				dataSet,
				graphKey->value,
				item,
				exception);
		}
	}
	return NULL;
}


// Resets what a walk of the component sets in the result, and sets the value
// and header the walk uses. The profiles of other components in the result,
// such as a default profile or a profile override, are kept.
static ResultHash* hashResultSet(
	DataSetHash* dataSet,
	ResultHash* result,
	byte componentIndex,
	const char* value,
	size_t valueLength,
	int headerIndex) {
	ResultsUserAgentReset(&dataSet->config.b, &result->b);
	result->difference = 0;
	result->drift = 0;
	result->method = FIFTYONE_DEGREES_HASH_MATCH_METHOD_NONE;
	result->iterations = 0;
	result->matchedNodes = 0;
	result->profileIsOverriden[componentIndex] = false;
	result->profileOffsets[componentIndex] = NULL_PROFILE_OFFSET;
	if (result->b.matchedUserAgent != NULL) {
		result->b.matchedUserAgentLength =
			dataSet->config.b.maxMatchedUserAgentLength;
	}
	result->b.targetUserAgent = value;
	result->b.targetUserAgentLength = valueLength;
	result->b.uniqueHttpHeaderIndex = headerIndex;
	return result;
}

// The result the component took when the results were populated, or null if
// its evidence gave it none.
static ResultHash* getComponentResult(
	ResultsHash* results,
	byte componentIndex) {
	for (uint32_t i = 0; i < results->count; i++) {
		if (results->items[i].componentIndex == componentIndex) {
			return &results->items[i];
		}
	}
	return NULL;
}

static void completeResult(
	ResultHash* result, 
	detectionState* state, 
	byte componentIndex) {
	result->iterations = state->iterations;
	result->drift = state->drift;
	result->difference = state->difference;
	result->matchedNodes = state->matchedNodes;
	if (result->b.matchedUserAgent != NULL) {
		result->b.matchedUserAgent[
			MIN(state->result->b.targetUserAgentLength,
				state->result->b.matchedUserAgentLength)] = '\0';
	}
	if (state->matchedNodes == 0) {
		result->method = FIFTYONE_DEGREES_HASH_MATCH_METHOD_NONE;
	}
	else if (state->performanceMatches > 0 &&
		state->predictiveMatches > 0) {
		result->method = FIFTYONE_DEGREES_HASH_MATCH_METHOD_COMBINED;
	}
	else if (state->performanceMatches > 0) {
		result->method = FIFTYONE_DEGREES_HASH_MATCH_METHOD_PERFORMANCE;
	}
	else if (state->predictiveMatches > 0) {
		result->method = FIFTYONE_DEGREES_HASH_MATCH_METHOD_PREDICTIVE;
	}

	// Add the profile to the result for the component index. The profiles of
	// other components in the result, such as the default profile of a
	// component with no evidence, are kept.
	result->profileOffsets[componentIndex] = state->profileOffset;
}

// For the value, component, and header performs device detection using the 
// associated root nodes. Returns true if the process completed, otherwise
// false.
static bool setResultForComponentHeader(
	DataSetHash* dataSet,
	byte componentIndex,
	Header* header,
	ResultHash* result,
	int* searchAllowance,
	Exception* exception) {
	detectionState ddState;
	bool complete = false;
	Component* component = COMPONENT(dataSet, componentIndex);

	// Get the root nodes for the component and header.
	Item rootNodesItem;
	DataReset(&rootNodesItem.data);
	HashRootNodes* rootNodes = getRootNodesForComponentHeader(
		dataSet,
		component,
		header,
		&rootNodesItem,
		exception);
	if (rootNodes != NULL && EXCEPTION_OKAY) {

		// Initialise the device detection state.
		detectionStateInit(
			&ddState,
			result,
			dataSet,
			*searchAllowance,
			exception);

		// Perform the device detection using the root nodes.
		if (processRoots(
			&ddState,
			dataSet,
			componentIndex,
			component,
			rootNodes) == true) {

			// Complete the result copying the metrics from the device 
			// detection state.
			completeResult(result, &ddState, componentIndex);

			complete = true;
		}

		// What this header used isn't there for the component's next header.
		*searchAllowance = ddState.searchAllowance;

		COLLECTION_RELEASE(dataSet->rootNodes, &rootNodesItem);
	}

	return complete;
}

// Determines if there is a header index related to the component for the pair
// provided and if there is tries to complete device detection. Returns false
// if the pair resulted in a match or there are no results available to prevent
// further processing. Returns true if more headers should be checked.
static bool setResultFromEvidenceForComponentCallback(
	void* state, EvidenceKeyValuePair *pair) {
	ResultHash* result;
	bool complete = false;
	detectionComponentState* s = (detectionComponentState*)state;
	Exception* exception = s->exception;
	if (pair->header != NULL && pair->header->isDataSet) {

		// Use the result the component took when the results were
		// populated. A header tried after one that gave no matched nodes uses
		// the same result again.
		result = s->lastResult == NULL ?
			getComponentResult(s->results, s->componentIndex) :
			s->lastResult;
		if (result != NULL) {
			hashResultSet(
				s->dataSet,
				result,
				s->componentIndex,
				(const char*)pair->parsedValue,
				pair->parsedLength,
				pair->header->index);

			// Set the last result instance in case this iteration doesn't
			// produce and outcome that concludes the iterations.
			s->lastResult = result;

			// Perform the device detection and set the result.
			complete = setResultForComponentHeader(
				s->dataSet,
				s->componentIndex,
				pair->header,
				result,
				&s->searchAllowance,
				exception);
			if (EXCEPTION_FAILED) return false;
		}
		else {

			// There is no result instance available so stop iterating.
			complete = true;
		}
	}
	return !complete;
}

// If the pair matches the header being sought then stop and record the pair,
// otherwise continue iterating.
static bool setSpecialHeadersFindCallback(
	void* state,
	EvidenceKeyValuePair* pair) {
	setSpecialHeadersFindState* findState = (setSpecialHeadersFindState*)state;
	if (findState->header->keyLength == pair->item.keyLength &&
		StringCompareLength(
			findState->header->key,
			pair->item.key,
			pair->item.keyLength) == 0) {
		findState->pair = pair;
		return false;
	}
	return true;
}

// Adds the header to the evidence with the prefix in the state. If the header
// already exists with that prefix then the current value is replaced. A pair
// for the same header with any other prefix is left alone, because it belongs
// to evidence that is not the evidence detection will use. A header with a
// length but no value is one that the buffer has no room for. It's left out, so
// the evidence keeps any value it already has for that header.
static bool setSpecialHeadersCallback(void *state, KeyValuePair header) {
	int uniqueHeaderIndex;
	detectionComponentState* componentState = (detectionComponentState*)state;
	Exception* const exception = componentState->exception;
	(void)exception; // Not used when exceptions are disabled.
	if (header.value == NULL && header.valueLength > 0) {
		return true;
	}

	// Get the existing pair for the header with the same prefix.
	setSpecialHeadersFindState findState = { NULL, NULL };
	findState.header = &header;
	EvidenceIterate(
		componentState->evidence,
		componentState->specialPrefix,
		&findState,
		setSpecialHeadersFindCallback);

	if (findState.pair == NULL) {
		// No pair was found so add a new string.
		findState.pair = EvidenceAddPair(
			componentState->evidence,
			componentState->specialPrefix,
			header);
		if (findState.pair == NULL) {
			EXCEPTION_SET(INSUFFICIENT_MEMORY);
			return false;
		}
	}

	// Update the parsed value and length.
	findState.pair->parsedValue = header.value;
	findState.pair->parsedLength = header.valueLength;
	
	// Ensure a unique header is associated with the pair. Perhaps the original
	// pair was added without a known header.
	if (findState.pair->header == NULL) {

		// Get the unique header index for the header.
		uniqueHeaderIndex = HeaderGetIndex(
			componentState->dataSet->b.b.uniqueHeaders,
			header.key,
			header.keyLength);
		if (uniqueHeaderIndex >= 0) {
			findState.pair->header =
				&componentState->dataSet->b.b.uniqueHeaders->items[
					uniqueHeaderIndex];
		}
	}

	return true;
}

// If the pair is a header from the data set then records that one was found
// and stops, otherwise continues iterating.
static bool findDataSetHeaderCallback(
	void* state,
	EvidenceKeyValuePair* pair) {
	findDataSetHeaderState* s = (findDataSetHeaderState*)state;
	int index = HeaderGetIndex(
		s->headers,
		pair->item.key,
		pair->item.keyLength);
	if (index >= 0 && s->headers->items[index].isDataSet) {
		s->found = true;
		return false;
	}
	return true;
}

// Sets the prefix given to the headers that special evidence is turned into,
// so that they are read alongside the other headers detection will use.
// resultsHashFromEvidence_handleComponentEvidence uses the first prefix in
// prefixOrderOfPrecedence that yields evidence, and query comes before
// header. So if the query evidence holds any header from the data set, such
// as a User-Agent a server has passed on, the special headers are added as
// query evidence. Otherwise they are added as header evidence, as they
// always were, which keeps the case of a browser calling directly unchanged.
// This applies whether the special evidence came from the query or from a
// cookie. Cookie is not in prefixOrderOfPrecedence, so special headers
// given the cookie prefix would never be used.
static void setSpecialHeaderPrefix(detectionComponentState* state) {
	findDataSetHeaderState findState = {
		state->dataSet->b.b.uniqueHeaders,
		false };
	EvidenceIterate(
		state->evidence,
		FIFTYONE_DEGREES_EVIDENCE_QUERY,
		&findState,
		findDataSetHeaderCallback);
	state->specialPrefix = findState.found ?
		FIFTYONE_DEGREES_EVIDENCE_QUERY :
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING;
}

// Copies the characters to the text, with a null terminator, and returns the
// copy, or null if there were none to copy.
static const char* copyEvidenceText(
	char** next,
	const char* characters,
	size_t length) {
	char* copy = *next;
	if (characters == NULL) {
		return NULL;
	}
	memcpy(copy, characters, length);
	copy[length] = '\0';
	*next += length + 1;
	return copy;
}

// Turns the text into headers with the GHEV or SUA transform, and passes each
// to the callback. True if there was at least one header, all of them could be
// read, and there was room for them all. Otherwise false.
static bool transformSpecialText(
	ResultsHash* results,
	const char* text,
	bool isGhev,
	TransformCallback callback,
	void* state) {
	TransformIterateResult result;
	EXCEPTION_CREATE
	if (isGhev) {
		result = TransformIterateGhevFromBase64(
			text,
			results->b.bufferTransform,
			results->b.bufferTransformLength,
			callback,
			state,
			exception);
	}
	else {
		result = TransformIterateSua(
			text,
			results->b.bufferTransform,
			results->b.bufferTransformLength,
			callback,
			state,
			exception);
	}
	return result.iterations > 0 &&
		result.bufferTooSmall == false &&
		(EXCEPTION_OKAY || EXCEPTION_CHECK(SUCCESS));
}

// Turns the value of the pair into headers if it is GHEV or SUA, and passes
// each to the callback. The transforms take text that ends with a null, so they
// are given a copy that does. The headers point to the results' buffer and not
// to the copy. True as transformSpecialText, and otherwise false.
static bool transformSpecialHeaders(
	ResultsHash* results,
	EvidenceKeyValuePair* pair,
	TransformCallback callback,
	void* state,
	Exception* exception) {
	(void)exception; // Not used when exceptions are disabled.
	const bool isGhev = IS_HASH_HEADER_MATCH(
		FIFTYONE_DEGREES_EVIDENCE_HIGH_ENTROPY_VALUES,
		pair);
	if (pair->parsedValue == NULL || (isGhev == false &&
		IS_HASH_HEADER_MATCH(
			FIFTYONE_DEGREES_EVIDENCE_STRUCTURED_USER_AGENT,
			pair) == false)) {
		return false;
	}
	const size_t length = EvidenceTextLength(
		(const char*)pair->parsedValue,
		pair->parsedLength);
	char* const text = (char*)Malloc(length + 1);
	if (text == NULL) {
		EXCEPTION_SET(INSUFFICIENT_MEMORY);
		return false;
	}
	char* next = text;
	copyEvidenceText(&next, (const char*)pair->parsedValue, length);
	const bool whole = transformSpecialText(
		results,
		text,
		isGhev,
		callback,
		state);
	Free(text);
	return whole;
}

// Keeps the header from the value being checked, and records if there is room
// for its value.
static bool checkSpecialHeadersCallback(void* state, KeyValuePair header) {
	specialHeadersState* s = (specialHeadersState*)state;
	if (header.value != NULL || header.valueLength == 0) {
		s->gives = true;
	}
	if (s->count < SPECIAL_HEADERS_CAPACITY) {
		s->headers[s->count] = header;
	}
	s->count++;
	return true;
}

// Finds the special evidence to use. That's the first value that can be used
// whole, or if there is none, the first that gives any header. Sets no header,
// because headers point to the buffer and the next value checked overwrites it.
static bool findSpecialHeaders(
	void* state,
	EvidenceKeyValuePair* pair) {
	specialHeadersState* s = (specialHeadersState*)state;
	s->gives = false;
	s->count = 0;
	s->whole = transformSpecialHeaders(
		s->state->results,
		pair,
		checkSpecialHeadersCallback,
		s,
		s->state->exception);
	if (s->whole || (s->gives && s->pair == NULL)) {
		s->pair = pair;
	}
	return s->whole == false;
}

// If the device id is a valid string uses it to try and find profiles to add
// to the results in state. Returns true to keep iterating because there might
// always be another device id to be processed.
static bool setResultFromDeviceId(
	void* state,
	EvidenceKeyValuePair* pair) {

	// Only consider the device id header.
	if (!IS_HASH_HEADER_MATCH(FIFTYONE_DEGREES_EVIDENCE_DEVICE_ID, pair)) {
		return true; // not a match, skip
	}

	// Ignore null device id values.
	const char* const deviceId = (const char*)pair->parsedValue;
	if (deviceId == NULL) {
		return true; // unexpected nullptr value, skip
	}

	deviceIdLookupState* const lookupState = (deviceIdLookupState*)state;
	ResultsHash* const results = lookupState->results;
	Exception* const exception = lookupState->exception;

	// Increment the number of profiles found.
	lookupState->profilesFoundFromDeviceId += ResultsHashFromDeviceId(
		results,
		deviceId,
		EvidenceTextLength(deviceId, pair->parsedLength),
		exception);

	// Keep going if not exception.
	return EXCEPTION_OKAY;
}

// Sets all result in the results collection to the profile associated with the
// profile id if valid. Returns true if the profile id relates to a profile,
// otherwise false.
static void overrideProfileId(void *state, const uint32_t profileId) {
	detectionComponentState* s = (detectionComponentState*)state;
	Exception* exception = s->exception;
	ResultsHash *results = (ResultsHash*)s->results;
	if (profileId > 0 &&
		addProfileById(results, profileId, true, exception)) {
		results->profileIdsOverridden = true;
	}
}

/**
 * Where there are more than one result for the component identifies the result
 * to use for property value get, and device id operations.
 */
static ResultHash* getResultFromResults(
	ResultsHash* results,
	byte componentIndex) {
	uint32_t i;
	ResultHash* r;
	ResultHash* result = NULL;

	if (results->count == 1 &&
		results->items[0].b.uniqueHttpHeaderIndex == -1) {

		// If there is only one result and uniqueHttpHeaderIndex was not set 
		// then use the only result that exists.
		result = results->items;
	}
	else {

		// Return the first result that has a profile for this component.
		for (i = 0; i < results->count; i++) {
			r = &results->items[i];
			if (r->profileOffsets[componentIndex] != NULL_PROFILE_OFFSET) {
				result = r;
				break;
			}
		}
	}
	return result;
}

// Returns a result whose profile for the component is overridden, or null.
static ResultHash* getOverriddenResult(
	ResultsHash* results,
	byte componentIndex) {
	for (uint32_t i = 0; i < results->count; i++) {
		if (results->items[i].profileIsOverriden[componentIndex]) {
			return &results->items[i];
		}
	}
	return NULL;
}

// True if the component's graph has not been walked yet.
static bool isPending(ResultsHash* results, byte componentIndex) {
	return (results->b.b.pending[componentIndex >> 5] &
		((uint32_t)1 << (componentIndex & 31))) != 0;
}

// Walks the component's graph on the first read of one of its properties,
// unless a profile override has set its profile, which a walk would not
// change.
static void evaluateComponent(
	ResultsHash* results,
	byte componentIndex,
	Exception* exception) {
	// Most reads are of a component that has been walked, so check that
	// first, as it saves looking through the results for an override.
	if (isPending(results, componentIndex) &&
		getOverriddenResult(results, componentIndex) == NULL) {
		ResultsEvaluate(&results->b.b, componentIndex, exception);
	}
}

/**
 * Walks the component's graph if this is the first read of one of its
 * properties, then loops through the HTTP headers that matter to this
 * component index until a matching result for an HTTP header is found in the
 * results.
 */
static ResultHash* getResultFromResultsForComponentIndex(
	DataSetHash* dataSet,
	ResultsHash* results,
	byte componentIndex,
	Exception* exception) {
	ResultHash* result = NULL;

	// A result with an overridden profile takes precedence. A default profile
	// is marked as overridden and the walk can set one, so look for the
	// overridden result after the walk.
	evaluateComponent(results, componentIndex, exception);
	result = getOverriddenResult(results, componentIndex);
	if (result != NULL) {
		return result;
	}

	// Now look for the best result based on the order of preference for HTTP
	// headers.
	result = getResultFromResults(results, componentIndex);

	// Return the first result if an unmatched result is allowed, otherwise
	// null.
	if (result == NULL &&
		dataSet->config.b.allowUnmatched &&
		results->count > 0) {
		result = results->items;
	}

	return result;
}

static void resultsHashFromEvidence_extractOverrides(
	detectionComponentState* state,
	Exception* const exception) {

	// Extract any property value overrides from the evidence.
	OverridesExtractFromEvidence(
		state->dataSet->b.b.overridable,
		state->results->b.b.overrides,
		state->evidence);

	// If a value has been overridden, override the property which
	// calculates its override with an empty string to ensure that an
	// infinite loop of overrides can't occur.
	const int overridesCount = state->results->b.b.overrides->count;
	for (int overrideIndex = 0;
		overrideIndex < overridesCount && EXCEPTION_OKAY;
		++overrideIndex)
	{
		// A value held past the last available property, as Web Bot Auth
		// holds IsCrawler for a data set without it, overrides no property.
		if (state->results->b.b.overrides->items[overrideIndex]
			.requiredPropertyIndex >= state->dataSet->b.b.available->count) {
			continue;
		}
		const int overridingPropertyIndex =
			OverridesGetOverridingRequiredPropertyIndex(
				state->dataSet->b.b.available,
				state->results->b.b.overrides->items[overrideIndex]
				.requiredPropertyIndex);

		if (overridingPropertyIndex >= 0) {
			// Get the property index so that the type of the property that 
			// performs the override can be checked before it is removed
			// from the result.
			const int propertyIndex =
				PropertiesGetPropertyIndexFromAvailableIndex(
					state->dataSet->b.b.available,
					overridingPropertyIndex);
			if (PropertyGetValueType(
				state->dataSet->properties,
				propertyIndex,
				exception) ==
				FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_JAVASCRIPT &&
				EXCEPTION_OKAY) {
				OverridesAdd(
					state->results->b.b.overrides,
					overridingPropertyIndex,
					"");
			}
		}
	}
}

// Quirk. If a device id was found and allowUnmatched is true, meaning the 
// default profile should be returned if no match is found, then set the 
// components that were not covered by the evidence to the default profile.
// The method is needed to handle an expectation that a profile is always
// returned for a component which is a past behavior when allowUnmatched is
// true.
static void resultsHashFromEvidence_SetMissingComponentDefaultProfile(
	DataSetHash* dataSet,
	ResultsHash* results,
	byte componentIndex,
	Exception* exception) {

	// Get the result for the component.
	ResultHash* result = getResultFromResultsForComponentIndex(
		dataSet,
		results,
		componentIndex,
		exception);

	// If there is no result for the component, or no profile within the
	// result for the component, then add the default profile.
	if (result == NULL ||
		result->profileOffsets[componentIndex] == NULL_PROFILE_OFFSET) {
		if (result != NULL) {
			addProfile(
				result,
				componentIndex,
				COMPONENT(dataSet, componentIndex)->defaultProfileOffset,
				true);
		}
		else {
			addProfile(
				&results->items[0],
				componentIndex,
				COMPONENT(dataSet, componentIndex)->defaultProfileOffset,
				true);
			if (results->count == 0) {
				results->count = 1;
			}
		}
	}
}

// Sets the default profiles for the components not waiting for a walk. A
// component waiting for one takes its default after the walk.
static void resultsHashFromEvidence_SetMissingComponentDefaultProfiles(
	DataSetHash* dataSet,
	ResultsHash* results,
	Exception* exception) {

	if (dataSet->config.b.allowUnmatched == true) {
		for (byte i = 0;
			i < dataSet->componentsList.count && EXCEPTION_OKAY;
			i++) {
			if (isPending(results, i) == false) {
				resultsHashFromEvidence_SetMissingComponentDefaultProfile(
					dataSet,
					results,
					i,
					exception);
			}
		}
	}
}

// Iterate the query evidence to find device id pairs and set the results 
// from the profile ids contained in the string value avoiding the need for
// device detection using the graphs.
static int resultsHashFromEvidence_findAndApplyDeviceIDs(
	detectionComponentState* state,
	Exception* const exception) {
	deviceIdLookupState lookupState = { state->results, 0, exception };

	do {
		EvidenceIterate(
			state->evidence,
			FIFTYONE_DEGREES_EVIDENCE_QUERY,
			&lookupState,
			setResultFromDeviceId);
		if (EXCEPTION_FAILED) { break; }

		// If profiles were found then check if missing ones need to be added.
		if (lookupState.profilesFoundFromDeviceId > 0) {
			resultsHashFromEvidence_SetMissingComponentDefaultProfiles(
				state->dataSet,
				state->results,
				exception);
		}

	} while (false); // once

	return lookupState.profilesFoundFromDeviceId;
}

// For the component defined in state perform device detection using the most 
// relevant available evidence. i.e. use UACH pseudo headers before a single 
// header like User-Agent. Ensure only one input is evaluated.
static void resultsHashFromEvidence_handleComponentEvidence(
	detectionComponentState* state) {

	// Each component has its own allowance, so its result doesn't depend on
	// which components were matched before it.
	state->searchAllowance = SEARCH_ALLOWANCE;

	// Values provided are processed based on the Evidence prefix order of 
	// precedence. In the case of Hash, query prefixed evidence should be 
	// used in preference to the header prefix. This supports situations 
	// where a User-Agent that is provided by the calling application can 
	// be used in preference to the one associated with the calling device.
	for (int i = 0;
		i < FIFTYONE_DEGREES_ORDER_OF_PRECEDENCE_SIZE;
		i++) {

		// No header can be found for a prefix no pair has.
		if ((state->results->evidencePrefixes &
			prefixOrderOfPrecedence[i]) == 0) {
			continue;
		}

		// If evidence was found and processed for the component headers then
		// return.
		if (EvidenceIterateForHeaders(
			state->evidence,
			prefixOrderOfPrecedence[i],
			state->dataSet->componentHeaders[state->componentIndex],
			state->results->b.bufferPseudo,
			state->results->b.bufferPseudoLength,
			state,
			setResultFromEvidenceForComponentCallback)) {
			return;
		}
	}
}

// If there are GHEV or SUA headers then these need to be transformed into
// additional headers in the evidence array. Query evidence is used in
// preference to cookie evidence whatever order the pairs were added in, so
// the cookie is only considered when no query value can be used whole.
static void resultsHashFromEvidence_setSpecialHeaders(
	detectionComponentState* state) {
	Exception* const exception = state->exception;
	(void)exception; // Not used when exceptions are disabled.
	specialHeadersState special;
	special.state = state;
	special.pair = NULL;
	special.whole = false;
	EvidenceIterate(
		state->evidence,
		FIFTYONE_DEGREES_EVIDENCE_QUERY,
		&special,
		findSpecialHeaders);
	if (special.whole == false) {
		EvidenceIterate(
			state->evidence,
			FIFTYONE_DEGREES_EVIDENCE_COOKIE,
			&special,
			findSpecialHeaders);
	}
	if (EXCEPTION_FAILED || special.pair == NULL) {
		return;
	}
	setSpecialHeaderPrefix(state);
	if (special.whole && special.count <= SPECIAL_HEADERS_CAPACITY) {
		// It was the last value checked, so the buffer still holds it.
		for (int i = 0; i < special.count; i++) {
			if (setSpecialHeadersCallback(state, special.headers[i]) == false) {
				return;
			}
		}
	}
	else {
		transformSpecialHeaders(
			state->results,
			special.pair,
			setSpecialHeadersCallback,
			state,
			exception);
	}
}

// The data set's User-Agent header, or NULL if it has no header of that name.
static Header* getUserAgentHeader(DataSetHash* dataSet) {
	Headers* headers = dataSet->b.b.uniqueHeaders;
	return dataSet->b.uniqueUserAgentHeaderIndex < headers->count ?
		&headers->items[dataSet->b.uniqueUserAgentHeaderIndex] : NULL;
}

static bool resultsHashFromEvidence_setEvidenceHeader_callback(
	void* state,
	fiftyoneDegreesEvidenceKeyValuePair* pair) {
	int headerIndex;
	detectionComponentState* s = (detectionComponentState*)state;

	// Get the User-Agent header to avoid iterating over all possible headers
	// for a very common header.
	Header* ua = getUserAgentHeader(s->dataSet);

	// If the UA header then avoid iterating all headers. If not then find
	// the header index.
	if (ua != NULL &&
		pair->item.keyLength == ua->nameLength &&
		StringCompareLength(pair->item.key, ua->name, ua->nameLength) == 0) {
		pair->header = ua;
	}
	else if (pair->header == NULL) {
		headerIndex = HeaderGetIndex(
			s->dataSet->b.b.uniqueHeaders,
			pair->item.key,
			pair->item.keyLength);
		if (headerIndex >= 0) {
			pair->header =
				&s->dataSet->b.b.uniqueHeaders->items[headerIndex];
		}
	}

	// Record the walks' prefixes the pair has, so that a walk can skip the
	// prefixes no pair has.
	for (int p = 0; p < FIFTYONE_DEGREES_ORDER_OF_PRECEDENCE_SIZE; p++) {
		if ((pair->prefix & prefixOrderOfPrecedence[p]) == pair->prefix) {
			s->results->evidencePrefixes |= prefixOrderOfPrecedence[p];
		}
	}

	// Always continue to ensure all the evidence is considered.
	return true;
}

// Assigns the header field to the evidence pair to avoid needing to lookup the
// header during future operations, and records the walks' prefixes the
// evidence has.
static void resultsHashFromEvidence_setEvidenceHeader(
	detectionComponentState* state) {
	EvidenceIterate(
		state->evidence, 
		INT_MAX, 
		state,
		resultsHashFromEvidence_setEvidenceHeader_callback);
}

// Stops at the first pair for a header from the data set, which is the pair
// that takes a result for the component in its walk.
static bool hasComponentEvidenceCallback(
	void* state,
	EvidenceKeyValuePair* pair) {
	if (pair->header != NULL && pair->header->isDataSet) {
		*(bool*)state = true;
		return false;
	}
	return true;
}

// True if no pair before the one at the index has the same header and is one
// the prefix finds, so that a walk looking for the header with the prefix
// finds the pair at the index.
static bool isFirstPairForHeader(
	EvidenceKeyValuePairArray* evidence,
	uint32_t index,
	int prefix) {
	for (uint32_t i = 0; i < index; i++) {
		EvidenceKeyValuePair* earlier = &evidence->items[i];
		if (earlier->header == evidence->items[index].header &&
			(earlier->prefix & prefix) == earlier->prefix) {
			return false;
		}
	}
	return true;
}

// True if a walk of the component would try one of the copied pairs as it is,
// which is when the pair's header is one of the component's headers from the
// data set, a walk's prefix finds the pair first for that header, and the
// value fits the memory the walk uses. Every pair a walk finds by name has its
// header set, as the header of each pair is set before the evidence is
// copied. Headers made of several others are not looked for here.
static bool hasHeaderEvidence(ResultsHash* results, byte componentIndex) {
	DataSetHash* dataSet = (DataSetHash*)results->b.b.dataSet;
	EvidenceKeyValuePairArray* evidence = results->evidence;
	HeaderPtrs* headers = dataSet->componentHeaders[componentIndex];
	for (uint32_t i = 0; i < evidence->count; i++) {
		EvidenceKeyValuePair* pair = &evidence->items[i];
		if (pair->header == NULL ||
			pair->header->isDataSet == false ||
			(results->b.bufferPseudo != NULL &&
				pair->parsedLength >= (size_t)results->b.bufferPseudoLength)) {
			continue;
		}
		bool first = false;
		for (int p = 0; p < FIFTYONE_DEGREES_ORDER_OF_PRECEDENCE_SIZE; p++) {
			const int prefix = prefixOrderOfPrecedence[p];
			if ((pair->prefix & prefix) == pair->prefix &&
				isFirstPairForHeader(evidence, i, prefix)) {
				first = true;
			}
		}
		if (first) {
			for (uint32_t h = 0; h < headers->count; h++) {
				if (headers->items[h] == pair->header) {
					return true;
				}
			}
		}
	}
	return false;
}

// True if the evidence the results hold gives the component a result, which
// is when its walk would try at least one header. The pairs are looked at
// first, which answers for any evidence holding one of the component's
// headers as it is, and otherwise the walk's own pass over the headers
// answers, which also assembles the headers made of several others.
static bool hasComponentEvidence(ResultsHash* results, byte componentIndex) {
	DataSetHash* dataSet = (DataSetHash*)results->b.b.dataSet;
	bool found = hasHeaderEvidence(results, componentIndex);
	for (int i = 0;
		i < FIFTYONE_DEGREES_ORDER_OF_PRECEDENCE_SIZE && found == false;
		i++) {
		if ((results->evidencePrefixes & prefixOrderOfPrecedence[i]) == 0) {
			continue;
		}
		EvidenceIterateForHeaders(
			results->evidence,
			prefixOrderOfPrecedence[i],
			dataSet->componentHeaders[componentIndex],
			results->b.bufferPseudo,
			results->b.bufferPseudoLength,
			&found,
			hasComponentEvidenceCallback);
	}
	return found;
}

// Takes a result for each available component that has evidence for one of
// its headers, in component order, and either walks the component's graph
// then or marks the component to be walked on its first read. The results
// then have the same number of results, in the same order, as walking every
// component in order gives, whatever is read first. Each result taken is as
// resultsHashReset left it, as nothing changes a result after the count until
// the count includes it.
static void resultsHashFromEvidence_takeResults(
	detectionComponentState* state,
	bool walk,
	Exception* exception) {
	ResultsHash* results = state->results;
	for (uint32_t i = 0; i < state->dataSet->componentsList.count; i++) {
		if (state->dataSet->componentsAvailable[i] == true &&
			results->count < results->capacity &&
			hasComponentEvidence(results, (byte)i)) {
			results->items[results->count++].componentIndex = (byte)i;
			if (walk) {
				results->b.b.evaluate(&results->b.b, (byte)i, exception);
				if (EXCEPTION_FAILED) {
					return;
				}
			}
			else {
				ResultsPendingSet(&results->b.b, (byte)i);
			}
		}
	}
}

// Bytes of text needed to copy the pair's key, value and parsed value, each
// with a null terminator.
static size_t evidenceTextBytes(EvidenceKeyValuePair* pair) {
	size_t bytes = pair->item.keyLength + 1 + pair->item.valueLength + 1;
	if (pair->parsedValue != NULL && pair->parsedValue != pair->item.value) {
		bytes += pair->parsedLength + 1;
	}
	return bytes;
}

// Copies the evidence into the results, so that the walks on first reads
// have it after the caller has freed it. The pairs keep their prefixes and
// headers, and their keys, values and parsed values are copied, including the
// headers special evidence has been turned into.
static void resultsHashFromEvidence_copyEvidence(
	detectionComponentState* state,
	Exception* exception) {
	ResultsHash* results = state->results;
	EvidenceKeyValuePairArray* array;
	uint32_t pairs = 0, i;
	size_t textBytes = 0;
	(void)exception; // Not used when exceptions are disabled.
	for (array = state->evidence; array != NULL; array = array->next) {
		for (i = 0; i < array->count; i++) {
			pairs++;
			textBytes += evidenceTextBytes(&array->items[i]);
		}
	}
	const size_t bytes = sizeof(EvidenceKeyValuePairArray) +
		sizeof(EvidenceKeyValuePair) * pairs +
		textBytes;
	if (results->evidenceBytes < bytes) {
		Free(results->evidence);
		results->evidence = (EvidenceKeyValuePairArray*)Malloc(bytes);
		if (results->evidence == NULL) {
			results->evidenceBytes = 0;
			EXCEPTION_SET(INSUFFICIENT_MEMORY);
			return;
		}
		results->evidenceBytes = bytes;
	}
	results->evidence->items = (EvidenceKeyValuePair*)(results->evidence + 1);
	results->evidence->capacity = pairs;
	results->evidence->count = 0;
	results->evidence->next = NULL;
	results->evidence->prev = NULL;
	char* next = (char*)(results->evidence->items + pairs);
	for (array = state->evidence; array != NULL; array = array->next) {
		for (i = 0; i < array->count; i++) {
			EvidenceKeyValuePair* from = &array->items[i];
			EvidenceKeyValuePair* to =
				&results->evidence->items[results->evidence->count++];
			to->prefix = from->prefix;
			to->header = from->header;
			to->item.key = copyEvidenceText(
				&next,
				from->item.key,
				from->item.keyLength);
			to->item.keyLength = from->item.keyLength;
			to->item.value = copyEvidenceText(
				&next,
				from->item.value,
				from->item.valueLength);
			to->item.valueLength = from->item.valueLength;
			if (from->parsedValue == NULL ||
				from->parsedValue == from->item.value) {
				to->parsedValue = from->parsedValue == NULL ?
					NULL : to->item.value;
			}
			else {
				to->parsedValue = copyEvidenceText(
					&next,
					(const char*)from->parsedValue,
					from->parsedLength);
			}
			to->parsedLength = from->parsedLength;
		}
	}
}

static void resultsHashReset(ResultsHash* results) {
	DataSetHash* dataSet = (DataSetHash*)results->b.b.dataSet;
	for (uint32_t i = 0; i < results->count; i++) {
		hashResultReset(dataSet, &results->items[i]);
	}
	results->count = 0;
	ResultsPendingClear(&results->b.b);
	if (results->evidence != NULL) {
		results->evidence->count = 0;
	}
	results->evidencePrefixes = 0;
	results->profileIdsOverridden = false;
}

/**
 * Walks the graph of the component, against the evidence the results hold,
 * into the result the component took when the results were populated. Then,
 * as populating the results does once every graph has been walked, applies
 * the profile overrides again if the evidence overrode a profile, and gives
 * the component its default profile if unmatched results are allowed. Called
 * as the results are populated when the caller named the properties, and
 * otherwise the first time a property of the component is read.
 */
static void resultsHashEvaluate(
	fiftyoneDegreesResultsBase* base,
	byte componentIndex,
	Exception* exception) {
	ResultsHash* const results = (ResultsHash*)((byte*)base -
		offsetof(ResultsHash, b) -
		offsetof(ResultsDeviceDetection, b));
	DataSetHash* const dataSet = (DataSetHash*)results->b.b.dataSet;
	detectionComponentState state = {
		dataSet,
		results,
		NULL,
		results->evidence,
		componentIndex,
		0,
		0,
		exception,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		SEARCH_ALLOWANCE };
	resultsHashFromEvidence_handleComponentEvidence(&state);
	if (EXCEPTION_FAILED) {
		return;
	}
	if (dataSet->config.b.processSpecialEvidence) {
		if (results->profileIdsOverridden) {
			OverrideProfileIds(results->evidence, &state, overrideProfileId);
			if (EXCEPTION_FAILED) {
				return;
			}
		}
		if (dataSet->config.b.allowUnmatched == true) {
			resultsHashFromEvidence_SetMissingComponentDefaultProfile(
				dataSet,
				results,
				componentIndex,
				exception);
		}
	}
}

void fiftyoneDegreesResultsHashFromEvidence(
	fiftyoneDegreesResultsHash *results,
	fiftyoneDegreesEvidenceKeyValuePairArray *evidence,
	fiftyoneDegreesException *exception) {
	DataSetHash* dataSet = (DataSetHash*)results->b.b.dataSet;

	// Check for null evidence and set an exception if not present.
	if (evidence == (EvidenceKeyValuePairArray*)NULL) {
		EXCEPTION_SET(NULL_POINTER);
		return;
	}

	// Initialise the state.
	detectionComponentState state = {
		dataSet,
		results,
		NULL,
		evidence,
		0,
		0,
		0,
		exception,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		SEARCH_ALLOWANCE };

	// Reset the results data before iterating the evidence.
	resultsHashReset(results);
	
	do {

		// If enabled, extract any overridden values.
		if (dataSet->config.b.processSpecialEvidence) {
			resultsHashFromEvidence_extractOverrides(&state, exception);
			if (EXCEPTION_FAILED) { break; };
		}

		// If enabled, try and find device ids in the evidence provided.
		const int deviceIdsFound = dataSet->config.b.processSpecialEvidence ?
			resultsHashFromEvidence_findAndApplyDeviceIDs(&state, exception) :
			0;
		if (EXCEPTION_FAILED) { break; };

		if (!deviceIdsFound) {

			// If enabled, check for the presence of special evidence and
			// transform these if present into additional headers.
			if (dataSet->config.b.processSpecialEvidence) {
				resultsHashFromEvidence_setSpecialHeaders(&state);
				if (EXCEPTION_FAILED) { break; };
			}

			// Sets the index of the header in the data set to improve
			// efficiency of subsequent processing.
			resultsHashFromEvidence_setEvidenceHeader(&state);

			// Take a result for each component with evidence, in component
			// order. When the caller named the properties, each component's
			// graph is walked now, against the caller's evidence, which the
			// results hold only while they walk. Otherwise the evidence is
			// copied for the walks on first reads, and no graph is walked
			// here.
			if (ResultsWalkWhenPopulated(&dataSet->b.b)) {
				EvidenceKeyValuePairArray* const copy = results->evidence;
				results->evidence = evidence;
				resultsHashFromEvidence_takeResults(&state, true, exception);
				results->evidence = copy;
			}
			else {
				resultsHashFromEvidence_copyEvidence(&state, exception);
				if (EXCEPTION_FAILED) { break; };
				resultsHashFromEvidence_takeResults(&state, false, exception);
			}
			if (EXCEPTION_FAILED) { break; };
		}

		// Check for and process any profile Id overrides. If the caller can
		// expect defaults to be returned for missing components then also set
		// these, for the components that are not waiting for a walk.
		if (dataSet->config.b.processSpecialEvidence) {
			OverrideProfileIds(evidence, &state, overrideProfileId);
			if (EXCEPTION_FAILED) { break; };
			resultsHashFromEvidence_SetMissingComponentDefaultProfiles(
				dataSet,
				results,
				exception);
			if (EXCEPTION_FAILED) { break; };
		}

		// Check to see if all the UACH evidence is present and if so then 
		// override the JavascriptGetHighEntropyValues value to an empty value
		// to ensure unneeded JavaScript isn't returned.
		if (dataSet->config.b.processSpecialEvidence &&
			results->b.b.overrides->capacity > 0 &&
			GhevDeviceDetectionAllPresent(
				&dataSet->b,
				evidence,
				exception) &&
			EXCEPTION_OKAY) {
			GhevDeviceDetectionOverride(&dataSet->b, &results->b, exception);
		}

	} while (false); // once
}

void fiftyoneDegreesResultsHashFromUserAgent(
	fiftyoneDegreesResultsHash *results,
	const char* userAgent,
	size_t userAgentLength,
	fiftyoneDegreesException *exception) {
	DataSetHash *dataSet = (DataSetHash*)results->b.b.dataSet;

	// Wrap the User-Agent in a single-pair evidence array keyed on the data
	// set's User-Agent header and pass it to the evidence-driven detection, so
	// a User-Agent processed here yields exactly the same results (one item
	// per available component) as the same User-Agent passed through
	// ResultsHashFromEvidence. The pair refers to the caller's string, which
	// the results either walk every graph with before this returns or copy,
	// so the caller can free it once this returns.
	//
	// The array and its single item are built on the stack to avoid a heap
	// allocation on this hot, UA-only detection path. EvidenceAddPair fills the
	// item and never grows the array (capacity 1, one pair), so no 'next' block
	// is allocated and there is nothing to free.
	// Data with no User-Agent header gives the pair the name, which no
	// header of the data set then matches.
	Header* uaHeader = getUserAgentHeader(dataSet);
	// Zero-initialise: EvidenceAddPair sets prefix, item, parsedValue and
	// header but not parsedLength, which would otherwise be stack garbage.
	EvidenceKeyValuePair pairStorage;
	memset(&pairStorage, 0, sizeof(pairStorage));
	pairStorage.prefix = FIFTYONE_DEGREES_EVIDENCE_IGNORE;
	EvidenceKeyValuePairArray evidence;
	evidence.count = 0;
	evidence.capacity = 1;
	evidence.items = &pairStorage;
	evidence.next = NULL;
	evidence.prev = NULL;

	KeyValuePair uaPair = {
		uaHeader == NULL ? "User-Agent" : uaHeader->name,
		uaHeader == NULL ? sizeof("User-Agent") - 1 : uaHeader->nameLength,
		userAgent,
		userAgentLength };
	EvidenceAddPair(
		&evidence,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		uaPair);

	fiftyoneDegreesResultsHashFromEvidence(results, &evidence, exception);

	// Guard the stack-allocation contract: if a future change makes the
	// engine add pairs beyond the capacity of 1, EvidenceAddPair would heap
	// allocate evidence.next, which would leak here (and a naive EvidenceFree
	// would walk prev back to this stack block). Debug builds only; assert
	// compiles out under NDEBUG (release).
	assert(evidence.next == NULL);
}

// Adds the profile associated with the string version of the profile id 
// provided to the results. Returns true if the profile could be found, 
// otherwise false.
static bool setProfileFromProfileId(
	ResultsHash *results,
	const char *value,
	size_t length,
	Exception *exception) {
	const uint32_t profileId = (const uint32_t)EvidenceTextToInteger(
		value,
		length);
	return addProfileById(results, profileId, true, exception);
}

int fiftyoneDegreesResultsHashFromDeviceId(
	fiftyoneDegreesResultsHash *results,
	const char* deviceId,
	size_t deviceIdLength,
	fiftyoneDegreesException *exception) {
	int count = 0;
	const char *current = deviceId, *previous = deviceId;
	const char *const end = deviceId +
		EvidenceTextLength(deviceId, deviceIdLength);

	// Walk any component still waiting from the last population, so that the
	// device id's profiles replace what the walks set, as they do when every
	// graph has been walked.
	ResultsEvaluateAll(&results->b.b, exception);
	if (EXCEPTION_FAILED) {
		return 0;
	}
	while (current < end && EXCEPTION_OKAY) {
		if (*current == '-') {
			if (setProfileFromProfileId(
				results,
				previous,
				(size_t)(end - previous),
				exception) && EXCEPTION_OKAY) {
				count++;
			}
			previous = current + 1;
		}
		current++;
	}
	if (EXCEPTION_OKAY &&
		setProfileFromProfileId(
			results,
			previous,
			(size_t)(end - previous),
			exception) && EXCEPTION_OKAY) {
		count++;
	}
	return count;
}

static void resultsHashRelease(ResultsHash *results) {
	if (results->propertyItem.data.ptr != NULL &&
		results->propertyItem.collection != NULL) {
		COLLECTION_RELEASE(
			results->propertyItem.collection,
			&results->propertyItem);
	}
	ListRelease(&results->values);
}

void fiftyoneDegreesResultsHashFree(
	fiftyoneDegreesResultsHash* results) {
	uint32_t i;
	resultsHashRelease(results);
	ListFree(&results->values);
	for (i = 0; i < results->capacity; i++) {
		ResultsUserAgentFree(&results->items[i].b);
		Free(results->items[i].profileOffsets);
		Free(results->items[i].profileIsOverriden);
		if (results->items[i].trace != NULL) {
			GraphTraceFree(results->items[i].trace);
		}
	}
	if (results->evidence != NULL) {
		Free(results->evidence);
	}
	ResultsDeviceDetectionFree(&results->b);
	DataSetRelease((DataSetBase*)results->b.b.dataSet);
	Free(results);
}

fiftyoneDegreesResultsHash* fiftyoneDegreesResultsHashCreate(
	fiftyoneDegreesResourceManager *manager,
	uint32_t userAgentCapacity,
	uint32_t overridesCapacity) {
	uint32_t i;
	ResultsHash *results;

	// Kept only so callers built against the pre-4.5 API (e.g. the HAProxy
	// 51degrees addon) still compile; results are now sized by the number of
	// components determined at initialisation, so this value is unused.
	(void)userAgentCapacity;

	// Increment the inUse counter for the active data set so that we can
	// track any results that are created.
	DataSetHash* dataSet = (DataSetHash*)DataSetGet(manager);

	// A set of results can never need more override values than there are
	// properties the data set allows evidence to override, because a value is
	// held once for each of those properties and a second value for the same
	// property replaces the first. Every value the evidence carries, every
	// empty value marking the JavaScript property that measures one of those
	// values, and the empty value for the high entropy values script, is a
	// value for one of those properties. Sizing the list here means a caller
	// no longer has to work the size out from the evidence, which is what
	// left values, in particular those empty values, unapplied. A caller
	// asking for more still gets what it asks for, and a caller asking for
	// none still gets none, which is how overrides are turned off. Results
	// with overrides on hold one more value than the evidence can fill, so
	// IsCrawler always fits when Web Bot Auth sets it.
	const uint32_t overridesNeeded = 1 + (dataSet->b.b.overridable != NULL ?
		dataSet->b.b.overridable->count : 0);
	if (overridesCapacity > 0 && overridesNeeded > overridesCapacity) {
		overridesCapacity = overridesNeeded;
	}

	// Create a new instance of results with a result for each component in the
	// dataset.
	FIFTYONE_DEGREES_ARRAY_CREATE(
		ResultHash, 
		results, 
		dataSet->componentsAvailableCount);

	if (results != NULL) {

		// Initialise the results, which walk each component's graph as they
		// are populated when the caller named the properties, and otherwise
		// when one of the component's properties is first read.
		ResultsDeviceDetectionInit(
			&results->b,
			&dataSet->b,
			overridesCapacity);
		results->b.b.evaluate = resultsHashEvaluate;
		results->evidence = NULL;
		results->evidenceBytes = 0;
		results->evidencePrefixes = 0;
		results->profileIdsOverridden = false;
		DataReset(&results->propertyItem.data);
		ListReset(&results->values);

		// Clear every pointer before anything is allocated for it, so that
		// the results can be freed whichever allocation fails.
		for (i = 0; i < results->capacity; i++) {
			results->items[i].b.matchedUserAgent = NULL;
			results->items[i].profileOffsets = NULL;
			results->items[i].profileIsOverriden = NULL;
			results->items[i].trace = NULL;
		}
		bool allocated =
			results->b.b.overrides != NULL &&
			results->b.bufferPseudo != NULL &&
			(results->b.bufferTransform != NULL ||
				results->b.bufferTransformLength == 0);

		// Set the memory for matched User-Agents and route, or make the
		// pointer NULL.
		for (i = 0; allocated && i < results->capacity; i++) {
			ResultsUserAgentInit(&dataSet->config.b, &results->items[i].b);

			// Allocate memory for the profile offsets.
			results->items[i].profileOffsets = (uint32_t*)Malloc(
				sizeof(uint32_t) *
				dataSet->componentsList.count);
			results->items[i].profileIsOverriden = (bool*)Malloc(
				sizeof(bool) *
				dataSet->componentsList.count);
			if (dataSet->config.traceRoute == true) {
				results->items[i].trace = GraphTraceCreate("Hash Result %d", i);
			}
			allocated =
				(results->items[i].b.matchedUserAgent != NULL ||
					dataSet->config.b.updateMatchedUserAgent == false) &&
				results->items[i].profileOffsets != NULL &&
				results->items[i].profileIsOverriden != NULL &&
				(results->items[i].trace != NULL ||
					dataSet->config.traceRoute == false);
		}

		// Reset the values list ready for first use sized for a single value
		// to be returned.
		if (allocated) {
			allocated = ListInit(&results->values, 1) != NULL;
		}

		// Results that lack any of their memory are freed, and none are
		// returned.
		if (allocated == false) {
			fiftyoneDegreesResultsHashFree(results);
			return NULL;
		}

		// Set the default profile offsets and override flags. Set the count to
		// capacity to ensure all the result instances are reset.
		results->count = results->capacity;
		resultsHashReset(results);
	}
	else {
		DataSetRelease((DataSetBase *)dataSet);
	}

	return results;
}

fiftyoneDegreesDataSetHash* fiftyoneDegreesDataSetHashGet(
	fiftyoneDegreesResourceManager *manager) {
	return (DataSetHash*)DataSetDeviceDetectionGet(manager);
}

void fiftyoneDegreesDataSetHashRelease(
	fiftyoneDegreesDataSetHash *dataSet) {
	DataSetDeviceDetectionRelease(&dataSet->b);
}

/**
 * An evidence key as the parts that, joined in order, make the key.
 */
typedef struct evidence_key_t {
	const char *prefix; /* The evidence prefix and its dot */
	const char *infix; /* Text between the prefix and the name, or empty */
	const char *name; /* The header or property name, or NULL for no key */
} evidenceKey;

/**
 * The keys a data set accepts that do not come from the data file, when it
 * processes special evidence. They follow the keys that do.
 */
static const evidenceKey fixedEvidenceKeys[] = {
	{ "query.", "", FIFTYONE_DEGREES_EVIDENCE_DEVICE_ID },
	{ "query.", "", FIFTYONE_DEGREES_EVIDENCE_HIGH_ENTROPY_VALUES },
	{ "query.", "", FIFTYONE_DEGREES_EVIDENCE_STRUCTURED_USER_AGENT },
	{ "cookie.", "", FIFTYONE_DEGREES_EVIDENCE_HIGH_ENTROPY_VALUES },
	{ "cookie.", "", FIFTYONE_DEGREES_EVIDENCE_STRUCTURED_USER_AGENT },
	{ "query.", FIFTYONE_DEGREES_COMMON_COOKIE_PREFIX, "ProfileIds" },
	{ "cookie.", FIFTYONE_DEGREES_COMMON_COOKIE_PREFIX, "ProfileIds" }
};

/**
 * Gets the evidence key at the index, counting a key under header. and then
 * query. for each unique header, then a key under cookie. and then query.
 * for each overridable property, then the fixed keys. A pseudo header gives
 * no key, as a request never carries one, so its name is set to NULL. The
 * override and fixed keys are only read when the data set processes special
 * evidence, so they are only counted then.
 * @return false if the index is past the last key
 */
static bool getEvidenceKey(
	DataSetHash *dataSet,
	uint32_t index,
	evidenceKey *key) {
	static const char * const headerPrefixes[] = { "header.", "query." };
	static const char * const overridePrefixes[] = { "cookie.", "query." };
	Headers * const headers = dataSet->b.b.uniqueHeaders;
	OverridePropertyArray * const overrides = dataSet->b.b.overridable;
	const bool special = dataSet->config.b.processSpecialEvidence;
	const uint32_t headerKeys = headers == NULL ? 0 : headers->count * 2;
	const uint32_t overrideKeys = special == false || overrides == NULL ?
		0 : overrides->count * 2;
	const uint32_t fixedKeys = special == false ? 0 :
		(uint32_t)(sizeof(fixedEvidenceKeys) / sizeof(fixedEvidenceKeys[0]));
	const char *name;
	if (index < headerKeys) {
		name = headers->items[index / 2].name;
		key->prefix = headerPrefixes[index % 2];
		key->infix = dataSet->config.b.b.usesUpperPrefixedHeaders ?
			"HTTP_" : "";
		key->name = (name == NULL ||
			strchr(name, FIFTYONE_DEGREES_PSEUDO_HEADER_SEP) != NULL) ?
			NULL : name;
		return true;
	}
	index -= headerKeys;
	if (index < overrideKeys) {
		key->prefix = overridePrefixes[index % 2];
		key->infix = overrides->prefix ?
			FIFTYONE_DEGREES_COMMON_COOKIE_PREFIX : "";
		key->name = STRING( // name is string
			overrides->items[index / 2].available->name.data.ptr);
		return true;
	}
	index -= overrideKeys;
	if (index < fixedKeys) {
		*key = fixedEvidenceKeys[index];
		return true;
	}
	return false;
}

/**
 * True if the two keys are the same text once their parts are joined.
 */
static bool evidenceKeysEqual(const evidenceKey *a, const evidenceKey *b) {
	const char * const aParts[] = { a->prefix, a->infix, a->name };
	const char * const bParts[] = { b->prefix, b->infix, b->name };
	const int lastPart = 2;
	int aPart = 0, bPart = 0;
	const char *aNext = aParts[0], *bNext = bParts[0];
	for (;;) {
		while (*aNext == '\0' && aPart < lastPart) {
			aNext = aParts[++aPart];
		}
		while (*bNext == '\0' && bPart < lastPart) {
			bNext = bParts[++bPart];
		}
		if (*aNext != *bNext) {
			return false;
		}
		if (*aNext == '\0') {
			return true;
		}
		aNext++;
		bNext++;
	}
}

size_t fiftyoneDegreesHashGetEvidenceKeys(
	fiftyoneDegreesDataSetHash *dataSet,
	char *buffer,
	size_t length,
	const char *separator) {
	uint32_t i, j;
	size_t added;
	evidenceKey key, earlier;
	const size_t separatorLength = separator == NULL ? 0 : strlen(separator);
	StringBuilder builder = { buffer, buffer == NULL ? 0 : length, NULL, 0, 0, false };
	StringBuilderInit(&builder);
	for (i = 0; getEvidenceKey(dataSet, i, &key); i++) {
		if (key.name == NULL) {
			continue;
		}

		// A key is written once, where it is first listed. The list is short,
		// so each key is compared with those before it, which needs no
		// memory and gives the same answer when the buffer is too short.
		for (j = 0; j < i; j++) {
			getEvidenceKey(dataSet, j, &earlier);
			if (earlier.name != NULL && evidenceKeysEqual(&key, &earlier)) {
				break;
			}
		}
		if (j < i) {
			continue;
		}
		if (builder.added > 0) {
			StringBuilderAddChars(&builder, separator, separatorLength);
		}
		StringBuilderAddChars(&builder, key.prefix, strlen(key.prefix));
		StringBuilderAddChars(&builder, key.infix, strlen(key.infix));
		StringBuilderAddChars(&builder, key.name, strlen(key.name));
	}
	added = builder.added;
	StringBuilderComplete(&builder);
	return added;
}

/**
 * Sets the date to the next update date in the header when next is true, or
 * to the published date otherwise, if that date is valid, and to zeros if not,
 * so a caller that ignores the result still never reads an invalid date.
 */
static bool getHeaderDate(
	ResourceManager *manager,
	bool next,
	fiftyoneDegreesDate *date) {
	DataSetHash *dataSet = DataSetHashGet(manager);
	if (next) {
		*date = dataSet->header.nextUpdate;
	}
	else {
		*date = dataSet->header.published;
	}
	DataSetHashRelease(dataSet);
	if (DateIsValid(date)) {
		return true;
	}
	date->year = 0;
	date->month = 0;
	date->day = 0;
	return false;
}

bool fiftyoneDegreesHashGetPublished(
	fiftyoneDegreesResourceManager *manager,
	fiftyoneDegreesDate *date) {
	return getHeaderDate(manager, false, date);
}

bool fiftyoneDegreesHashGetNextUpdate(
	fiftyoneDegreesResourceManager *manager,
	fiftyoneDegreesDate *date) {
	return getHeaderDate(manager, true, date);
}

fiftyoneDegreesStatusCode fiftyoneDegreesHashGetPublishedFromFile(
	const char *fileName,
	fiftyoneDegreesDate *date) {
	FILE *file = NULL;
	fiftyoneDegreesDate published;
	DataSetHashHeader *header;
	StatusCode status;
	date->year = 0;
	date->month = 0;
	date->day = 0;

	// The header's members are constant, so it is read into allocated memory
	// rather than into a local that would have to be initialised.
	header = (DataSetHashHeader*)Malloc(sizeof(DataSetHashHeader));
	if (header == NULL) {
		return INSUFFICIENT_MEMORY;
	}
	status = FileOpen(fileName, &file);
	if (status == SUCCESS) {
		status = fread((void*)header, sizeof(DataSetHashHeader), 1, file) == 1 ?
			checkHeaderVersion(header) : CORRUPT_DATA;
		fclose(file);
	}
	if (status == SUCCESS) {
		published = header->published;
		if (DateIsValid(&published)) {
			*date = published;
		}
		else {
			status = CORRUPT_DATA;
		}
	}
	Free(header);
	return status;
}

/**
 * The start of the product name of every Hash data file, before the tier.
 */
static const char hashProductPrefix[] = "V4";

/**
 * Reads the tier stored at the position in the file and writes the product
 * name made from it to the buffer, as
 * #fiftyoneDegreesHashGetProductFromFile describes. The stored tier is a 16
 * bit size, counting the terminating null, then the characters.
 */
static StatusCode readProductName(
	FILE *file,
	uint64_t position,
	char *buffer,
	size_t length,
	size_t *needed) {
	const size_t prefixLength = sizeof(hashProductPrefix) - 1;
	char start[sizeof(hashProductPrefix) - 1];
	uint16_t size;
	size_t tierLength, startLength, total;
	bool hasPrefix;
	char last;
	const FileOffset offset = (FileOffset)position;
	if (offset < 0 || (uint64_t)offset != position ||
		FileSeek(file, offset, SEEK_SET) != 0 ||
		fread(&size, sizeof(size), 1, file) != 1 ||
		size < 2) {
		return CORRUPT_DATA;
	}
	tierLength = (size_t)size - 1;
	startLength = tierLength < prefixLength ? tierLength : prefixLength;
	if (fread(start, 1, startLength, file) != startLength) {
		return CORRUPT_DATA;
	}
	hasPrefix = startLength == prefixLength &&
		StringCompareLength(start, hashProductPrefix, prefixLength) == 0;
	total = (hasPrefix ? 0 : prefixLength) + tierLength + 1;
	if (total > length) {
		// The name is not written, but the file must still hold all of it.
		if (FileSeek(file, (FileOffset)(size - 1 - startLength), SEEK_CUR)
				!= 0 ||
			fread(&last, 1, 1, file) != 1 ||
			last != '\0') {
			return CORRUPT_DATA;
		}
		if (needed != NULL) {
			*needed = total;
		}
		return INSUFFICIENT_CAPACITY;
	}
	if (hasPrefix == false) {
		memcpy(buffer, hashProductPrefix, prefixLength);
	}
	memcpy(buffer + total - 1 - tierLength, start, startLength);
	if (fread(
			buffer + total - 1 - tierLength + startLength,
			1,
			size - startLength,
			file) != size - startLength ||
		buffer[total - 1] != '\0' ||
		strlen(buffer) != total - 1) {
		buffer[0] = '\0';
		return CORRUPT_DATA;
	}
	if (needed != NULL) {
		*needed = total;
	}
	return SUCCESS;
}

fiftyoneDegreesStatusCode fiftyoneDegreesHashGetProductFromFile(
	const char *fileName,
	char *buffer,
	size_t length,
	size_t *needed) {
	FILE *file = NULL;
	StatusCode status;
	// The header's members are constant, so it is read through the bytes it
	// shares memory with.
	union {
		DataSetHashHeader header;
		byte bytes[sizeof(DataSetHashHeader)];
	} fromFile;
	if (needed != NULL) {
		*needed = 0;
	}
	if (length > 0) {
		if (buffer == NULL) {
			return NULL_POINTER;
		}
		buffer[0] = '\0';
	}
	status = FileOpen(fileName, &file);
	if (status != SUCCESS) {
		return status;
	}
	status = fread(fromFile.bytes, sizeof(fromFile.bytes), 1, file) == 1 ?
		checkHeaderVersion(&fromFile.header) : CORRUPT_DATA;
	if (status == SUCCESS) {
		status = fromFile.header.nameOffset < 0 ? CORRUPT_DATA :
			readProductName(
				file,
				(uint64_t)fromFile.header.strings.startPosition +
					(uint64_t)fromFile.header.nameOffset,
				buffer,
				length,
				needed);
	}
	fclose(file);
	return status;
}

/**
 * Definition of the reload methods from the data set macro.
 */
FIFTYONE_DEGREES_DATASET_RELOAD(Hash)

static bool addValue(void *state, Item *item) {
	Item stringItem;
	ResultsHash *results =
		(ResultsHash*)((stateWithException*)state)->state;
	Exception *exception = ((stateWithException*)state)->exception;
	DataSetHash *dataSet = (DataSetHash*)results->b.b.dataSet;
	Value *value = (Value*)item->data.ptr;
	if (value != NULL && results->values.count < results->values.capacity) {
		DataReset(&stringItem.data);
		if (StringGet(
				dataSet->strings,
				value->nameOffset,
				&stringItem,
				exception) != NULL && EXCEPTION_OKAY) {
			ListAdd(&results->values, &stringItem);
		}
	}
	COLLECTION_RELEASE(dataSet->values, item);
	return EXCEPTION_OKAY;
}

// Iterate over the values associated with the property adding them to the list 
// of values. Get the number of values available as this will be used to 
// increase the size of the list should there be insufficient space. Use the 
// index if available, if not then the slower method.
static uint32_t iterateValuesFromProfileForProperty(
	DataSetHash* dataSet,
	Profile* profile,
	Property* property,
	uint32_t availablePropertyIndex,
	stateWithException* state,
	Exception* exception) {
	uint32_t count;
	if (dataSet->b.b.indexPropertyProfile != NULL) {
		count = ProfileIterateValuesForPropertyWithIndex(
			dataSet->values,
			dataSet->b.b.indexPropertyProfile,
			availablePropertyIndex,
			profile,
			property,
			state,
			addValue,
			exception);
	}
	else {
		count = ProfileIterateValuesForProperty(
			dataSet->values,
			profile,
			property,
			state,
			addValue,
			exception);
	}
	return count;
}

static uint32_t addValuesFromProfile(
	DataSetHash *dataSet,
	ResultsHash *results,
	Profile *profile,
	Property *property,
	uint32_t availablePropertyIndex,
	Exception *exception) {
	uint32_t count;
	
	// Set the state for the callbacks.
	stateWithException state;
	state.state = results;
	state.exception = exception;

	// Iterate over the values for the profile and property.
	count = iterateValuesFromProfileForProperty(
		dataSet, 
		profile, 
		property, 
		availablePropertyIndex, 
		&state, 
		exception);

	if (EXCEPTION_OKAY) {
		// The count of values should always be lower or the same as the 
		// profile count. i.e. there can never be more values counted than 
		// there are values against the profile.
		assert(count <= profile->valueCount);

		// Check to see if the capacity of the list needs to increase. If it 
		// does then free the list and initialise it with a larger capacity 
		// before adding the values again. A list that cannot be allocated is
		// reported, as the values would otherwise be missing without a reason.
		if (count > results->values.count) {
			ListFree(&results->values);
			if (ListInit(&results->values, count) == NULL) {
				EXCEPTION_SET(INSUFFICIENT_MEMORY);
				return 0;
			}
			iterateValuesFromProfileForProperty(
				dataSet,
				profile,
				property,
				availablePropertyIndex,
				&state,
				exception);

			// The number of items that are set should exactly match the count 
			// from the initial iteration.
			assert(count == results->values.count);
		}
	}
	return count;
}

static uint32_t addValuesFromResult(
	ResultsHash *results,
	ResultHash *result, 
	Property *property,
	uint32_t availablePropertyIndex,
	Exception *exception) {
	uint32_t count = 0;
	Profile *profile = NULL;
	uint32_t profileOffset;
	Item item;
	DataSetHash *dataSet = (DataSetHash*)results->b.b.dataSet;

	// Get the profile associated with the property.
	DataReset(&item.data);
	profileOffset = result->profileOffsets[property->componentIndex];
	if (profileOffset != NULL_PROFILE_OFFSET) {
		const CollectionKey profileKey = {
			{profileOffset},
			CollectionKeyType_Profile,
		};
		profile = (Profile*)dataSet->profiles->get(
			dataSet->profiles,
			&profileKey,
			&item, 
			exception);
	}
	// If the profile was found then use the profile to add the values to the
	// results.
	if (profile != NULL) {
		count = addValuesFromProfile(
			dataSet,
			results,
			profile,
			property,
			availablePropertyIndex,
			exception);
		COLLECTION_RELEASE(dataSet->profiles, &item);
	}

	return count;
}

static Item* getValuesFromOverrides(
	ResultsHash *results,
	uint32_t availableIndex) {
	Item *value = NULL;
	if (ResultsGetOverrideValues(
			&results->b.b,
			availableIndex,
			&results->values) > 0) {
		value = results->values.items;
	}
	return value;
}

static Item* getValuesFromResult(
	ResultsHash *results, 
	ResultHash *result, 
	Property *property,
	uint32_t availablePropertyIndex,
	Exception *exception) {

	// There is a profile available for the property requested. 
	// Use this to add the values to the results.
	addValuesFromResult(
		results,
		result,
		property,
		availablePropertyIndex,
		exception);

	// Return the first value in the list of items.
	return results->values.items;
}

static Item* resultsHashGetValues(
	ResultsHash *results,
	int availableIndex,
	Exception *exception);

static StringBuilder* getValuesStringByAvailableIndex(
	fiftyoneDegreesResultsHash* results,
	const int availableIndex,
	StringBuilder *builder,
	char* const separator,
	size_t const separatorLen,
	fiftyoneDegreesException* exception) {
	String* string;
	uint32_t i = 0;

	// Set the results structure to the value items for the property.
	if (resultsHashGetValues(
		results,
		availableIndex,
		exception) != NULL && EXCEPTION_OKAY) {

		// Loop through the values adding them to the string buffer.
		while (i < results->values.count && EXCEPTION_OKAY) {
			
			// Add the separator if not the first value.
			if (i != 0) {
				StringBuilderAddChars(builder, separator, separatorLen);
			}

			// Get the string for the value index.
			string = (String*)results->values.items[i++].data.ptr;

			// Add the string to the output buffer recording the number
			// of characters added.
			if (string != NULL) {
				StringBuilderAddChars(
					builder, 
					&string->value, 
					strlen(&string->value));
			}
		}
	}

	return builder;
}

static size_t getValuesStringForAvailableIndex(
	fiftyoneDegreesResultsHash* results,
	const int availableIndex,
	char* const buffer,
	size_t const length,
	char* const separator,
	fiftyoneDegreesException *exception) {
	StringBuilder builder = { buffer, length, NULL, 0, 0, false };
	StringBuilderInit(&builder);
	getValuesStringByAvailableIndex(
		results,
		availableIndex,
		&builder,
		separator,
		(size_t const)strlen(separator),
		exception);
	StringBuilderComplete(&builder);
	return builder.added;
}

size_t fiftyoneDegreesResultsHashGetValuesStringByRequiredPropertyIndex(
	fiftyoneDegreesResultsHash* results,
	const int requiredPropertyIndex,
	char* const buffer,
	size_t const length,
	char* const separator,
	fiftyoneDegreesException *exception) {
	DataSetHash* dataSet = (DataSetHash*)results->b.b.dataSet;
	return getValuesStringForAvailableIndex(
		results,
		availableIndexOfRequired(dataSet, requiredPropertyIndex),
		buffer,
		length,
		separator,
		exception);
}

size_t fiftyoneDegreesResultsHashGetValuesStringAllProperties(
	fiftyoneDegreesResultsHash* results,
	char* const buffer,
	size_t const length,
	char* const separator,
	fiftyoneDegreesException* exception) {
	StringBuilder builder = { buffer, length, NULL, 0, 0, false };
	StringBuilderInit(&builder);
	size_t const separatorLen = strlen(separator);
	DataSetHash* dataSet = (DataSetHash*)results->b.b.dataSet;
	const uint32_t count = PropertiesGetRequiredPropertyCount(
		dataSet->b.b.available);
	for (uint32_t i = 0; i < count; i++) {
		// One line for each required property index, empty for a property
		// the data set does not have, other than IsCrawler set by Web Bot
		// Auth.
		const int availableIndex = availableIndexOfRequired(dataSet, (int)i);
		if (availableIndex >= 0) {
			getValuesStringByAvailableIndex(
				results,
				availableIndex,
				&builder,
				separator,
				separatorLen,
				exception);
		}
		StringBuilderAddChar(&builder, '\r');
	}
	StringBuilderComplete(&builder);
	return builder.added;
}

size_t fiftyoneDegreesResultsHashGetValuesString(
	fiftyoneDegreesResultsHash* results,
	const char *propertyName,
	char* const buffer,
	size_t const length,
	char* const separator,
	fiftyoneDegreesException *exception) {
	DataSetHash *dataSet = (DataSetHash*)results->b.b.dataSet;
	size_t charactersAdded = 0;

	// Get the available index for the property name, or the slot for
	// IsCrawler set by Web Bot Auth where the data set has no IsCrawler.
	int availableIndex = PropertiesGetAvailableIndexFromName(
		dataSet->b.b.available,
		propertyName);
	if (availableIndex < 0 &&
		StringCompare(propertyName, FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY)
			== 0) {
		availableIndex = (int)dataSet->b.b.available->count;
	}
	if (availableIndex >= 0) {

		// Add the values into the buffer returning the number required.
		charactersAdded = getValuesStringForAvailableIndex(
			results,
			availableIndex,
			buffer,
			length,
			separator,
			exception);
	}
	return charactersAdded;
}

/**
 * The hardware profile script starts with this, as the body pushes onto the
 * profileIds array without declaring it.
 */
static const char hardwareProfileScriptStart[] = "var profileIds = []\n";

/**
 * The hardware profile script ends with this, which writes the ids the body
 * found to the cookie the engine reads them back from. The engine takes each
 * run of digits in the cookie as a profile id, so any other character, here
 * '|', separates them.
 */
static const char hardwareProfileScriptEnd[] =
	"\ndocument.cookie = \"51D_ProfileIds=\" + profileIds.join(\"|\")";

size_t fiftyoneDegreesHashGetHardwareProfileScript(
	const char *body,
	char *buffer,
	size_t length) {
	size_t added;
	StringBuilder builder = { buffer, buffer == NULL ? 0 : length, NULL, 0, 0, false };
	StringBuilderInit(&builder);
	StringBuilderAddChars(
		&builder,
		hardwareProfileScriptStart,
		sizeof(hardwareProfileScriptStart) - 1);
	if (body != NULL) {
		StringBuilderAddChars(&builder, body, strlen(body));
	}
	StringBuilderAddChars(
		&builder,
		hardwareProfileScriptEnd,
		sizeof(hardwareProfileScriptEnd) - 1);
	added = builder.added;
	StringBuilderComplete(&builder);
	return added;
}

ResultHash* getResultForPropertyIndex(
	ResultsHash* results,
	uint32_t propertyIndex,
	Exception *exception)
{
	ResultHash *result = NULL;
	Property *property;
	DataSetHash *dataSet;

	// Ensure any previous uses of the results to get values are released.
	resultsHashRelease(results);

	dataSet = (DataSetHash*)results->b.b.dataSet;

	// Set the property that will be available in the results structure. 
	// This may also be needed to work out which of a selection of results 
	// are used to obtain the values.
	property = PropertyGet(
		dataSet->properties,
		propertyIndex,
		&results->propertyItem,
		exception);

	if (property != NULL && EXCEPTION_OKAY) {

		// The first read of a property of the component walks its graph.
		evaluateComponent(results, property->componentIndex, exception);

		if (results->count == 1) {

			// Use the only result available to return the property value.
			result = results->items;
		}
		else if (results->count > 1) {

			// Multiple headers could contain the best result for the
			// property. Find the best one available before retrieving the
			// property value.
			result = getResultFromResultsForComponentIndex(
				dataSet,
				results,
				property->componentIndex,
				exception);
		}
	}
	return result;
}


// Gets the result holding the profile for the property at the available
// index, which is the index of the property in the available properties.
ResultHash* getResultForRequiredPropertyIndex(
	ResultsHash* results,
	int availableIndex,
	Exception *exception) {
	DataSetHash *dataSet;
	ResultHash *result = NULL;

	dataSet = (DataSetHash*)results->b.b.dataSet;

	// Work out the property index from the available index.
	const int propertyIndex = PropertiesGetPropertyIndexFromAvailableIndex(
		dataSet->b.b.available,
		availableIndex);

	if (propertyIndex >= 0) {
		result = getResultForPropertyIndex(
			results,
			(uint32_t)propertyIndex,
			exception);
	}
	return result;
}

static bool resultsHashGetHasValues(
	ResultsHash* results,
	int availableIndex,
	Exception *exception) {
	DataSetHash *dataSet = (DataSetHash*)results->b.b.dataSet;
	// Ensure any previous uses of the results to get values are released.
	resultsHashRelease(results);

	if (availableIndex == (int)dataSet->b.b.available->count) {
		// IsCrawler set by Web Bot Auth for a data set without IsCrawler.
		return ResultsHasOverrideValue(&results->b.b, (uint32_t)availableIndex);
	}
	if (availableIndex < 0 ||
		availableIndex >= (int)dataSet->b.b.available->count) {
		// The property index is not valid.
		return false;
	}
	if (ResultsHasOverrideValue(&results->b.b, (uint32_t)availableIndex)) {
		// There is an override value for the property.
		return true;
	}

	// Work out the property index from the available index.
	uint32_t propertyIndex =
		(uint32_t)PropertiesGetPropertyIndexFromAvailableIndex(
		dataSet->b.b.available,
		availableIndex);

	// Set the property that will be available in the results structure. 
	// This may also be needed to work out which of a selection of results 
	// are used to obtain the values.
	Property *property = PropertyGet(
		dataSet->properties,
		propertyIndex,
		&results->propertyItem,
		exception);
	if (property == NULL || EXCEPTION_FAILED) {
		// The property could not be read.
		return false;
	}

	ResultHash *result = getResultFromResultsForComponentIndex(
		dataSet,
		results,
		property->componentIndex,
		exception);
	if (EXCEPTION_FAILED) {
		// The graph walk for the component could not read the data file.
		return false;
	}

	if (result == NULL) {
		// There is no result which contains values for the property.
		return false;
	}

	if (result->profileOffsets[property->componentIndex] == NULL_PROFILE_OFFSET) {
		// There is a null profile.
		return false;
	}

	if (result->profileIsOverriden[property->componentIndex] == false) {
		if (ISUNMATCHED(dataSet, result)) {
			// The evidence could not be matched.
			return false;
		}
	}

	// None of the checks have returned false, so there must be valid values.
	return true;
}

bool fiftyoneDegreesResultsHashGetHasValues(
	fiftyoneDegreesResultsHash* results,
	int requiredPropertyIndex,
	fiftyoneDegreesException *exception) {
	DataSetHash *dataSet = (DataSetHash*)results->b.b.dataSet;
	return resultsHashGetHasValues(
		results,
		availableIndexOfRequired(dataSet, requiredPropertyIndex),
		exception);
}

static fiftyoneDegreesResultsNoValueReason resultsHashGetNoValueReason(
	ResultsHash *results,
	int availableIndex,
	Exception *exception) {
	DataSetHash *dataSet = (DataSetHash*)results->b.b.dataSet;
	// Ensure any previous uses of the results to get values are released.
	resultsHashRelease(results);

	if (availableIndex < 0 ||
		availableIndex >= (int)dataSet->b.b.available->count) {
		return FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_INVALID_PROPERTY;
	}

	if (results->count == 0) {
		return FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_NO_RESULTS;
	}

	ResultHash *result = getResultForRequiredPropertyIndex(
		results,
		availableIndex,
		exception);
	if (EXCEPTION_FAILED) {
		// The property or the graph could not be read from the data file.
		return FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_UNKNOWN;
	}

	// The property was read into the results by the call above, and is set
	// whenever a result is returned.
	const Property *property = (const Property*)results->propertyItem.data.ptr;

	if (result == NULL) {
		// Value selection returns no result when none of the result items
		// carries a matched profile for the property's component and
		// allowUnmatched is false. A result item still exists for the
		// component, with a null profile, so report NULL_PROFILE, whose
		// message points the caller at lenient matching, rather than the
		// generic NO_RESULT_FOR_PROPERTY.
		return FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_NULL_PROFILE;
	}
	else if (result->profileOffsets[property->componentIndex] == NULL_PROFILE_OFFSET) {
		return FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_NULL_PROFILE;
	}

	// The matched nodes are set by the walk of the component the result was
	// taken for, which a profile override of this component can leave
	// waiting, so walk every graph still waiting before reading them.
	if (dataSet->config.b.allowUnmatched == false &&
		result->profileIsOverriden[property->componentIndex]) {
		ResultsEvaluateAll(&results->b.b, exception);
		if (EXCEPTION_FAILED) {
			return FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_UNKNOWN;
		}
	}
	if (ISUNMATCHED(dataSet, result)) {
		return FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_NO_MATCHED_NODES;
	}
	return FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_UNKNOWN;
}

fiftyoneDegreesResultsNoValueReason fiftyoneDegreesResultsHashGetNoValueReason(
	fiftyoneDegreesResultsHash *results,
	int requiredPropertyIndex,
	fiftyoneDegreesException *exception) {
	DataSetHash *dataSet = (DataSetHash*)results->b.b.dataSet;
	return resultsHashGetNoValueReason(
		results,
		PropertiesGetAvailableIndex(
			dataSet->b.b.available,
			requiredPropertyIndex),
		exception);
}

const char* fiftyoneDegreesResultsHashGetNoValueReasonMessage(
	fiftyoneDegreesResultsNoValueReason reason) {
	switch (reason) {
	case FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_INVALID_PROPERTY:
		return "The property index provided is invalid, either the property "
			"does not exist, or the data set has been initialized without it.";
	case FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_NO_RESULTS:
		return "The evidence required to determine this property was not "
		    "supplied. The most common evidence passed to this engine is "
		    "'header.user-agent'.";
	case FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_NO_RESULT_FOR_PROPERTY:
		return "None of the results contain a value for the requested property.";
	case FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_DIFFERENCE:
		return "There were no values because the difference limit was "
			"exceeded so the results are invalid.";
	case FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_NO_MATCHED_NODES:
		return "There were no values because no hash nodes were matched in "
			"the evidence.";
	case FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_NULL_PROFILE:
	    return "No matching profiles could be found for the supplied evidence. "
	        "A 'best guess' can be returned by configuring more lenient "
	        "matching rules. See https://51degrees.com/documentation/_device_detection__features__false_positive_control.html?utm_source=code&utm_medium=comment&utm_campaign=51degrees-cxx&utm_content=hash.c&utm_term=fiftyone_degrees_results_no_value_reason_null_profile";
	case FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_TOO_MANY_VALUES:
		return "The property has more than one value, so it cannot be "
			"given as a single value of this type.";
	case FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_UNKNOWN:
	default:
		return "The reason for missing values is unknown.";
	}
}

static Item* resultsHashGetValues(
	ResultsHash *results,
	int availableIndex,
	Exception *exception) {
	ResultHash *result;
	Property *property;
	DataSetHash *dataSet;
	Item *firstValue = NULL;
	
	// Ensure any previous uses of the results to get values are released.
	resultsHashRelease(results);

	// Check the overrides first.
	firstValue = getValuesFromOverrides(results, availableIndex);

	dataSet = (DataSetHash*)results->b.b.dataSet;
	if (firstValue == NULL &&
		availableIndex == (int)dataSet->b.b.available->count) {
		// The slot for IsCrawler set by Web Bot Auth in a data set without
		// IsCrawler holds no value, and the data set has none to give.
		ListRelease(&results->values);
	}
	else if (firstValue == NULL) {

		// Work out the property index from the available index.
		uint32_t propertyIndex =
			(uint32_t)PropertiesGetPropertyIndexFromAvailableIndex(
			dataSet->b.b.available,
			availableIndex);

		if (((int32_t)propertyIndex) < 0) {
			EXCEPTION_SET(COLLECTION_INDEX_OUT_OF_RANGE);
		}

		if (EXCEPTION_OKAY) {
			// Set the property that will be available in the results structure. 
			// This may also be needed to work out which of a selection of 
			// results are used to obtain the values.
			property = PropertyGet(
				dataSet->properties,
				propertyIndex,
				&results->propertyItem,
				exception);

			if (property != NULL && EXCEPTION_OKAY) {
				result = getResultFromResultsForComponentIndex(
					dataSet,
					results,
					property->componentIndex,
					exception);

				if (result != NULL) {

					// Ensure there is a collection available to the property
					// item so that it can be freed when the results are freed.
					if (results->propertyItem.collection == NULL) {
						results->propertyItem.collection = dataSet->properties;
					}

					if (result != NULL && EXCEPTION_OKAY) {
						firstValue = getValuesFromResult(
							results,
							result,
							property,
							availableIndex,
							exception);
					}
				}
			}
		}

		// Values added before a read failed are incomplete, so none are
		// returned.
		if (EXCEPTION_FAILED) {
			firstValue = NULL;
		}

		if (firstValue == NULL) {

			// There are no values for the property requested. Reset the values 
			// list to zero count.
			ListRelease(&results->values);
		}
	}
	return firstValue;
}

fiftyoneDegreesCollectionItem* fiftyoneDegreesResultsHashGetValues(
	fiftyoneDegreesResultsHash* results,
	int requiredPropertyIndex,
	fiftyoneDegreesException *exception) {
	DataSetHash *dataSet = (DataSetHash*)results->b.b.dataSet;
	return resultsHashGetValues(
		results,
		availableIndexOfRequired(dataSet, requiredPropertyIndex),
		exception);
}

uint32_t fiftyoneDegreesHashIterateProfilesForPropertyAndValue(
	fiftyoneDegreesResourceManager *manager,
	const char *propertyName,
	const char *valueName,
	void *state,
	fiftyoneDegreesProfileIterateMethod callback,
	fiftyoneDegreesException *exception) {
	uint32_t count = 0;
	const uint32_t *profiles = NULL;
	DataSetHash *dataSet = DataSetHashGet(manager);
	if (valueProfilesGet(
		dataSet,
		propertyName,
		valueName,
		&profiles,
		&count,
		exception)) {
		count = valueProfilesIterate(
			dataSet,
			profiles,
			count,
			state,
			callback,
			exception);
	}
	else {
		count = ProfileIterateProfilesForPropertyAndValue(
			dataSet->strings,
			dataSet->properties,
			dataSet->values,
			dataSet->profiles,
			dataSet->profileOffsets,
			propertyName,
			valueName,
			state,
			callback,
			exception);
	}
	DataSetHashRelease(dataSet);
	return count;
}

uint32_t fiftyoneDegreesHashGetProfileIdsForPropertyAndValue(
	fiftyoneDegreesResourceManager *manager,
	const char *propertyName,
	const char *valueName,
	uint32_t *profileIds,
	uint32_t length,
	fiftyoneDegreesException *exception) {
	uint32_t i, count = 0;
	const uint32_t *profiles = NULL;
	const ProfileOffset *profileOffset;
	Item item;
	valueProfilesIds ids = { profileIds, length, 0 };
	DataSetHash *dataSet = DataSetHashGet(manager);
	if (valueProfilesGet(
		dataSet,
		propertyName,
		valueName,
		&profiles,
		&count,
		exception)) {

		// Each profile offset holds the id of its profile, so the profiles
		// themselves are not read.
		DataReset(&item.data);
		for (i = 0;
			profileIds != NULL && i < count && i < length && EXCEPTION_OKAY;
			i++) {
			const CollectionKey profileOffsetKey = {
				{profiles[i]},
				CollectionKeyType_ProfileOffset,
			};
			profileOffset = (const ProfileOffset*)dataSet->profileOffsets->get(
				dataSet->profileOffsets,
				&profileOffsetKey,
				&item,
				exception);
			if (profileOffset != NULL) {
				if (EXCEPTION_OKAY) {
					profileIds[i] = profileOffset->profileId;
				}
				COLLECTION_RELEASE(dataSet->profileOffsets, &item);
			}
		}
	}
	else {
		ProfileIterateProfilesForPropertyAndValue(
			dataSet->strings,
			dataSet->properties,
			dataSet->values,
			dataSet->profiles,
			dataSet->profileOffsets,
			propertyName,
			valueName,
			&ids,
			valueProfilesAddId,
			exception);
		count = ids.count;
	}
	DataSetHashRelease(dataSet);
	return count;
}

/**
 * Gets the data file property at `propertyIndex` into `item` and returns it,
 * or returns NULL, releasing a property read with an exception set.
 */
static const Property* hashMetaDataProperty(
	DataSetHash * const dataSet,
	const uint32_t propertyIndex,
	Item * const item,
	Exception * const exception) {
	DataReset(&item->data);
	const Property * const property = PropertyGet(
		dataSet->properties,
		propertyIndex,
		item,
		exception);
	if (property != NULL && EXCEPTION_FAILED) {
		COLLECTION_RELEASE(dataSet->properties, item);
		return NULL;
	}
	return property;
}

uint32_t fiftyoneDegreesHashGetPropertyCount(
	fiftyoneDegreesDataSetHash *dataSet) {
	return CollectionGetCount(dataSet->properties);
}

int fiftyoneDegreesHashGetPropertyIndex(
	fiftyoneDegreesDataSetHash *dataSet,
	const char *propertyName,
	fiftyoneDegreesException *exception) {
	return PropertyGetIndexByName(
		dataSet->properties,
		dataSet->strings,
		propertyName,
		exception);
}

bool fiftyoneDegreesHashGetProperty(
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
	fiftyoneDegreesException *exception) {
	Item item;
	const Property * const held = hashMetaDataProperty(
		dataSet,
		propertyIndex,
		&item,
		exception);
	if (held == NULL) {
		return false;
	}
	// A copy, so the name is read with no other item held.
	const Property property = *held;
	COLLECTION_RELEASE(dataSet->properties, &item);
	if (componentId != NULL) {
		if (property.componentIndex >= dataSet->componentsList.count) {
			EXCEPTION_SET(COLLECTION_INDEX_OUT_OF_RANGE);
			return false;
		}
		*componentId = ((Component*)dataSet->componentsList.items[
			property.componentIndex].data.ptr)->componentId;
	}
	if (valueType != NULL) {
		*valueType = property.valueType;
	}
	if (displayOrder != NULL) {
		*displayOrder = property.displayOrder;
	}
	if (isMandatory != NULL) {
		*isMandatory = property.isMandatory != 0;
	}
	if (isList != NULL) {
		*isList = property.isList != 0;
	}
	if (isObsolete != NULL) {
		*isObsolete = property.isObsolete != 0;
	}
	if (show != NULL) {
		*show = property.show != 0;
	}
	if (showValues != NULL) {
		*showValues = property.showValues != 0;
	}
	if (mapCount != NULL) {
		*mapCount = property.mapCount;
	}
	if (isAvailable != NULL || requiredPropertyIndex != NULL) {
		// The available properties are found by name, matched ignoring case.
		DataReset(&item.data);
		const String * const name = PropertyGetName(
			dataSet->strings,
			&property,
			&item,
			exception);
		if (EXCEPTION_FAILED) {
			if (name != NULL) {
				COLLECTION_RELEASE(dataSet->strings, &item);
			}
			return false;
		}
		const char * const value = STRING(name);
		if (isAvailable != NULL) {
			// Available when it can be read, which needs a required index.
			*isAvailable = value != NULL &&
				PropertiesGetRequiredPropertyIndexFromName(
					dataSet->b.b.available,
					value) >= 0;
		}
		if (requiredPropertyIndex != NULL) {
			*requiredPropertyIndex = value == NULL
				? -1
				: PropertiesGetRequiredPropertyIndexFromName(
					dataSet->b.b.available,
					value);
		}
		if (name != NULL) {
			COLLECTION_RELEASE(dataSet->strings, &item);
		}
	}
	return true;
}

bool fiftyoneDegreesHashGetPropertyValueIndexes(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t propertyIndex,
	uint32_t *firstValueIndex,
	uint32_t *valueCount,
	long *defaultValueIndex,
	fiftyoneDegreesException *exception) {
	Item item;
	const Property * const held = hashMetaDataProperty(
		dataSet,
		propertyIndex,
		&item,
		exception);
	if (held == NULL) {
		return false;
	}
	// A copy, so the default value is found with no other item held.
	const Property property = *held;
	COLLECTION_RELEASE(dataSet->properties, &item);
	if (firstValueIndex != NULL) {
		*firstValueIndex = property.firstValueIndex;
	}
	if (valueCount != NULL) {
		*valueCount = PropertyGetValueCount(dataSet->values, &property);
	}
	if (defaultValueIndex != NULL) {
		// Every Hash value is stored as a string, so there are no property
		// types.
		*defaultValueIndex = ValueGetDefaultIndex(
			dataSet->values,
			dataSet->strings,
			NULL,
			&property,
			exception);
	}
	return EXCEPTION_OKAY;
}

char* fiftyoneDegreesHashGetPropertyText(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t propertyIndex,
	fiftyoneDegreesPropertyText text,
	char *buffer,
	size_t bufferLength,
	fiftyoneDegreesException *exception) {
	Item item;
	const Property * const property = hashMetaDataProperty(
		dataSet,
		propertyIndex,
		&item,
		exception);
	if (property == NULL) {
		return NULL;
	}
	char * const result = PropertyGetText(
		dataSet->values,
		dataSet->strings,
		NULL,
		property,
		text,
		buffer,
		bufferLength,
		exception);
	COLLECTION_RELEASE(dataSet->properties, &item);
	return result;
}

char* fiftyoneDegreesHashGetPropertyMapText(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t propertyIndex,
	uint32_t mapIndex,
	char *buffer,
	size_t bufferLength,
	fiftyoneDegreesException *exception) {
	Item item;
	const Property * const property = hashMetaDataProperty(
		dataSet,
		propertyIndex,
		&item,
		exception);
	if (property == NULL) {
		return NULL;
	}
	char * const result = PropertyGetMapText(
		dataSet->strings,
		dataSet->maps,
		property,
		mapIndex,
		buffer,
		bufferLength,
		exception);
	COLLECTION_RELEASE(dataSet->properties, &item);
	return result;
}

/**
 * Gets the value at `valueIndex` into `item` and returns it, or returns NULL,
 * releasing a value read with an exception set.
 */
static const Value* hashMetaDataValue(
	DataSetHash * const dataSet,
	const uint32_t valueIndex,
	Item * const item,
	Exception * const exception) {
	DataReset(&item->data);
	const Value * const value = ValueGet(
		dataSet->values,
		valueIndex,
		item,
		exception);
	if (value != NULL && EXCEPTION_FAILED) {
		COLLECTION_RELEASE(dataSet->values, item);
		return NULL;
	}
	return value;
}

bool fiftyoneDegreesHashGetValue(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t valueIndex,
	uint32_t *propertyIndex,
	void *state,
	fiftyoneDegreesValueTextMethod method,
	fiftyoneDegreesException *exception) {
	Item item;
	const Value * const held = hashMetaDataValue(
		dataSet,
		valueIndex,
		&item,
		exception);
	if (held == NULL) {
		return false;
	}
	// A copy, so the value is released before its strings are read and only
	// one item is held at a time.
	const Value value = *held;
	COLLECTION_RELEASE(dataSet->values, &item);
	if (propertyIndex != NULL) {
		*propertyIndex = (uint32_t)value.propertyIndex;
	}
	if (method == NULL) {
		return true;
	}
	for (int text = FIFTYONE_DEGREES_VALUE_TEXT_NAME;
		text <= FIFTYONE_DEGREES_VALUE_TEXT_URL;
		text++) {
		char buffer[REASONABLE_WKT_STRING_LENGTH];
		// Every Hash value is stored as a string, so there are no property
		// types and no decimal places.
		char * const written = ValueGetMetaDataText(
			dataSet->strings,
			NULL,
			&value,
			(ValueText)text,
			0,
			buffer,
			sizeof(buffer),
			exception);
		if (written == NULL) {
			return false;
		}
		method(state, (ValueText)text, written);
		if (written != buffer) {
			Free(written);
		}
	}
	return true;
}

long fiftyoneDegreesHashGetValueIndex(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t propertyIndex,
	const char *valueName,
	fiftyoneDegreesException *exception) {
	Item item;
	const Property * const held = hashMetaDataProperty(
		dataSet,
		propertyIndex,
		&item,
		exception);
	if (held == NULL) {
		return -1;
	}
	// A copy, so only one item is held at a time during the search.
	const Property property = *held;
	COLLECTION_RELEASE(dataSet->properties, &item);
	if ((int32_t)property.firstValueIndex == -1) {
		return -1;
	}
	// Every Hash value is stored as a string.
	const long index = ValueGetIndexByNameAndType(
		dataSet->values,
		dataSet->strings,
		&property,
		FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
		valueName,
		exception);
	if (index < 0 || EXCEPTION_FAILED) {
		return -1;
	}
	// The search answers as found when it reads nothing for a value, so the
	// value is only found when it can be read.
	const Value * const value = hashMetaDataValue(
		dataSet,
		(uint32_t)index,
		&item,
		exception);
	if (value == NULL) {
		return -1;
	}
	COLLECTION_RELEASE(dataSet->values, &item);
	return index;
}

char* fiftyoneDegreesHashGetValueText(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t valueIndex,
	fiftyoneDegreesValueText text,
	char *buffer,
	size_t bufferLength,
	fiftyoneDegreesException *exception) {
	Item item;
	const Value * const held = hashMetaDataValue(
		dataSet,
		valueIndex,
		&item,
		exception);
	if (held == NULL) {
		return NULL;
	}
	// A copy, so the value is released before its strings are read and only
	// one item is held at a time.
	const Value value = *held;
	COLLECTION_RELEASE(dataSet->values, &item);
	// Every Hash value is stored as a string, so there are no property types
	// and no decimal places.
	return ValueGetMetaDataText(
		dataSet->strings,
		NULL,
		&value,
		text,
		0,
		buffer,
		bufferLength,
		exception);
}

/**
 * An empty string, which is the name of a component the strings collection
 * gives nothing for. The size of a string counts its terminating null.
 */
static const StoredBinaryValue hashNoText = { { 1, '\0' } };

/**
 * Gets the component at `componentIndex` in the data set's list of
 * components, or NULL when the index is not less than the count.
 */
static const Component* hashMetaDataComponent(
	DataSetHash * const dataSet,
	const uint32_t componentIndex) {
	return componentIndex < dataSet->componentsList.count
		? (const Component*)dataSet->componentsList.items[
			componentIndex].data.ptr
		: NULL;
}

uint32_t fiftyoneDegreesHashGetComponentCount(
	fiftyoneDegreesDataSetHash *dataSet) {
	return dataSet->componentsList.count;
}

bool fiftyoneDegreesHashGetComponent(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t componentIndex,
	uint8_t *componentId,
	uint32_t *defaultProfileId,
	fiftyoneDegreesException *exception) {
	const Component * const component = hashMetaDataComponent(
		dataSet,
		componentIndex);
	if (component == NULL) {
		return false;
	}
	if (defaultProfileId != NULL) {
		Item item;
		DataReset(&item.data);
		const CollectionKey profileKey = {
			{(uint32_t)component->defaultProfileOffset},
			CollectionKeyType_Profile,
		};
		const Profile * const profile = (const Profile*)dataSet->profiles->get(
			dataSet->profiles,
			&profileKey,
			&item,
			exception);
		if (profile == NULL) {
			return false;
		}
		const bool read = EXCEPTION_OKAY;
		if (read) {
			*defaultProfileId = profile->profileId;
		}
		COLLECTION_RELEASE(dataSet->profiles, &item);
		if (read == false) {
			return false;
		}
	}
	if (componentId != NULL) {
		*componentId = component->componentId;
	}
	return true;
}

char* fiftyoneDegreesHashGetComponentName(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t componentIndex,
	char *buffer,
	size_t bufferLength,
	fiftyoneDegreesException *exception) {
	const Component * const component = hashMetaDataComponent(
		dataSet,
		componentIndex);
	if (component == NULL) {
		EXCEPTION_SET(COLLECTION_INDEX_OUT_OF_RANGE);
		return NULL;
	}
	Item item;
	DataReset(&item.data);
	const StoredBinaryValue * const name = StoredBinaryValueGet(
		dataSet->strings,
		(uint32_t)component->nameOffset,
		FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
		&item,
		exception);
	if (name == NULL) {
		return EXCEPTION_FAILED
			? NULL
			: StoredBinaryValueToText(
				&hashNoText,
				FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
				0,
				buffer,
				bufferLength,
				exception);
	}
	char *text = NULL;
	if (EXCEPTION_OKAY) {
		// A string has no decimal places.
		text = StoredBinaryValueToText(
			name,
			FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
			0,
			buffer,
			bufferLength,
			exception);
	}
	COLLECTION_RELEASE(dataSet->strings, &item);
	return text;
}

/**
 * Sets `componentId` to the id of the component the profile belongs to and
 * returns true, or sets the exception and returns false when the profile's
 * component index is not less than the number of components.
 */
static bool hashMetaDataProfileComponentId(
	DataSetHash * const dataSet,
	const Profile * const profile,
	uint8_t * const componentId,
	Exception * const exception) {
	const Component * const component = hashMetaDataComponent(
		dataSet,
		profile->componentIndex);
	(void)exception; // Not used when exceptions are disabled.
	if (component == NULL) {
		EXCEPTION_SET(COLLECTION_INDEX_OUT_OF_RANGE);
		return false;
	}
	*componentId = component->componentId;
	return true;
}

uint32_t fiftyoneDegreesHashGetProfileCount(
	fiftyoneDegreesDataSetHash *dataSet) {
	return CollectionGetCount(dataSet->profileOffsets);
}

bool fiftyoneDegreesHashGetProfile(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t profileIndex,
	uint32_t *profileId,
	uint8_t *componentId,
	fiftyoneDegreesException *exception) {
	Item item;
	DataReset(&item.data);
	const Profile * const profile = ProfileGetByIndex(
		dataSet->profileOffsets,
		dataSet->profiles,
		profileIndex,
		&item,
		exception);
	if (profile == NULL) {
		return false;
	}
	bool read = EXCEPTION_OKAY;
	if (read && profileId != NULL) {
		*profileId = profile->profileId;
	}
	if (read && componentId != NULL) {
		read = hashMetaDataProfileComponentId(
			dataSet,
			profile,
			componentId,
			exception);
	}
	COLLECTION_RELEASE(dataSet->profiles, &item);
	return read;
}

bool fiftyoneDegreesHashGetProfileById(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t profileId,
	uint8_t *componentId,
	fiftyoneDegreesException *exception) {
	Item item;
	DataReset(&item.data);
	const Profile * const profile = ProfileGetByProfileId(
		dataSet->profileOffsets,
		dataSet->profiles,
		profileId,
		&item,
		exception);
	if (profile == NULL) {
		return false;
	}
	bool read = EXCEPTION_OKAY;
	if (read && componentId != NULL) {
		read = hashMetaDataProfileComponentId(
			dataSet,
			profile,
			componentId,
			exception);
	}
	COLLECTION_RELEASE(dataSet->profiles, &item);
	return read;
}

char* fiftyoneDegreesHashGetDeviceIdFromResult(
	fiftyoneDegreesDataSetHash *dataSet,
	fiftyoneDegreesResultHash *result, 
	char* const buffer, 
	size_t const length,
	fiftyoneDegreesException *exception) {
	uint32_t i, profileOffset;
	Item item;
	Profile *profile;
	StringBuilder builder = { buffer, length, NULL, 0, 0, false };
	StringBuilderInit(&builder);
	DataReset(&item.data);
	for (i = 0; i < dataSet->componentsList.count; i++) {
		if (i != 0) {
			StringBuilderAddChar(&builder, '-');
		}
		profileOffset = result->profileOffsets[i];
		if (profileOffset == NULL_PROFILE_OFFSET) {
			StringBuilderAddChar(&builder, '0');
		}
		else {
			const CollectionKey profileKey = {
				{profileOffset},
				CollectionKeyType_Profile,
			};
			profile = (Profile*)dataSet->profiles->get(
				dataSet->profiles,
				&profileKey,
				&item,
				exception);
			if (profile == NULL) {
				StringBuilderAddChar(&builder, '0');
			}
			else if (
				result->profileIsOverriden[i] == false &&
				ISUNMATCHED(dataSet, result)) {
				StringBuilderAddChar(&builder, '0');
			}
			else {
				StringBuilderAddInteger(&builder, profile->profileId);
			}
			COLLECTION_RELEASE(dataSet->profiles, &item);
		}
	}
	StringBuilderComplete(&builder);
	return builder.full ? NULL : buffer;
}

char *getNullDeviceId(DataSetHash *dataSet, char *buffer, size_t length) {
	uint32_t i;
	StringBuilder builder = { buffer, length, NULL, 0, 0, false };
	StringBuilderInit(&builder);
	for (i = 0; i < dataSet->componentsList.count; i++) {
		if (i != 0) {
			StringBuilderAddChar(&builder, '-');
		}
		StringBuilderAddChar(&builder, '0');
	}
	StringBuilderComplete(&builder);
	return builder.full ? NULL : buffer;
}

char* fiftyoneDegreesHashGetDeviceIdFromResults(
	fiftyoneDegreesResultsHash *results,
	char* const buffer,
	size_t const length,
	fiftyoneDegreesException *exception) {
	byte i;
	ResultHash *result;
	Profile *profile;
	Item profileItem;
	uint32_t profileOffset;
	StringBuilder builder = { buffer, length, NULL, 0, 0, false };
	StringBuilderInit(&builder);
	DataReset(&profileItem.data);
	DataSetHash *dataSet = (DataSetHash*)results->b.b.dataSet;

	// The device id has a profile for every component.
	ResultsEvaluateAll(&results->b.b, exception);
	if (EXCEPTION_FAILED) {
		return NULL;
	}
	if (results->count > 1) {

		// There are multiple results, so the overall device id must be
		// determined by finding the best profile id for each component.
		for (i = 0; i < dataSet->componentsList.count; i++) {

			if (i != 0) {
				StringBuilderAddChar(&builder, '-');
			}

			// Get the result for the component.
			result = getResultFromResultsForComponentIndex(
				dataSet,
				results,
				i,
				exception);

			// If there is no profile then add the 0 id, otherwise get the 
			// profile from the offset and use the profile id.
			if (result == NULL ||
				result->profileOffsets[i] == NULL_PROFILE_OFFSET) {
				StringBuilderAddChar(&builder, '0');

			} else {
				profileOffset = result->profileOffsets[i];
				if (profileOffset != NULL_PROFILE_OFFSET) {

					// Get the profile for the result.
					const CollectionKey profileKey = {
						{profileOffset},
						CollectionKeyType_Profile,
					};
					profile = dataSet->profiles->get(
						dataSet->profiles,
						&profileKey,
						&profileItem,
						exception);

					// If there is no profile then print the null profile id.
					if (profile == NULL) {
						StringBuilderAddChar(&builder, '0');
					}

					// If there is a profile but it's the unmatched value then 
					// print the null profile id.
					else if (
						result->profileIsOverriden[i] == false &&
						ISUNMATCHED(dataSet, result)) {
						COLLECTION_RELEASE(dataSet->profiles, &profileItem);
						StringBuilderAddChar(&builder, '0');
					}

					// Otherwise print the actual profile id.
					else {
						StringBuilderAddInteger(&builder, profile->profileId);
						COLLECTION_RELEASE(dataSet->profiles, &profileItem);
					}
				}
			}
		}
		StringBuilderComplete(&builder);
		return builder.full ? NULL : buffer;
	}
	else if (results->count == 1) {

		// There is only one result, so just get the device id for that.
		return HashGetDeviceIdFromResult(
			results->b.b.dataSet,
			results->items,
			buffer,
			length,
			exception);
	}
	else {
		return getNullDeviceId(
			results->b.b.dataSet,
			buffer,
			length);
	}
}

// The match metrics of one result, or of several taken together.
typedef struct match_metrics_t {
	HashMatchMethod method; // The highest method used
	int32_t difference; // Sum of the differences
	int32_t drift; // Sum of the drifts
	int32_t iterations; // Sum of the iterations
	int32_t matchedNodes; // Sum of the matched nodes
} matchMetrics;

// Adds the result's metrics to those taken so far, so that adding one result
// to the zero metrics gives that result's.
static void matchMetricsAdd(matchMetrics *metrics, const ResultHash *result) {
	if (result->method > metrics->method) {
		metrics->method = result->method;
	}
	metrics->difference += result->difference;
	metrics->drift += result->drift;
	metrics->iterations += result->iterations;
	metrics->matchedNodes += result->matchedNodes;
}

// Sets each metric the caller asked for, being those whose pointer is not
// NULL.
static void matchMetricsCopy(
	const matchMetrics *metrics,
	HashMatchMethod *method,
	int32_t *difference,
	int32_t *drift,
	int32_t *iterations,
	int32_t *matchedNodes) {
	if (method != NULL) {
		*method = metrics->method;
	}
	if (difference != NULL) {
		*difference = metrics->difference;
	}
	if (drift != NULL) {
		*drift = metrics->drift;
	}
	if (iterations != NULL) {
		*iterations = metrics->iterations;
	}
	if (matchedNodes != NULL) {
		*matchedNodes = metrics->matchedNodes;
	}
}

void fiftyoneDegreesResultsHashGetMatchMetrics(
	fiftyoneDegreesResultsHash *results,
	fiftyoneDegreesHashMatchMethod *method,
	int32_t *difference,
	int32_t *drift,
	int32_t *iterations,
	int32_t *matchedNodes,
	fiftyoneDegreesException *exception) {
	uint32_t i;
	matchMetrics metrics = {
		FIFTYONE_DEGREES_HASH_MATCH_METHOD_NONE, 0, 0, 0, 0 };
	if (results != NULL) {

		// The walk of each component's graph sets its result's metrics.
		ResultsEvaluateAll(&results->b.b, exception);
		if (EXCEPTION_OKAY) {
			for (i = 0; i < results->count; i++) {
				matchMetricsAdd(&metrics, &results->items[i]);
			}
		}
	}
	matchMetricsCopy(
		&metrics,
		method,
		difference,
		drift,
		iterations,
		matchedNodes);
}

bool fiftyoneDegreesResultsHashGetMatchMetricsForResult(
	fiftyoneDegreesResultsHash *results,
	uint32_t resultIndex,
	fiftyoneDegreesHashMatchMethod *method,
	int32_t *difference,
	int32_t *drift,
	int32_t *iterations,
	int32_t *matchedNodes,
	fiftyoneDegreesException *exception) {
	bool found = false;
	matchMetrics metrics = {
		FIFTYONE_DEGREES_HASH_MATCH_METHOD_NONE, 0, 0, 0, 0 };
	if (results != NULL) {
		ResultsEvaluateAll(&results->b.b, exception);
		if (EXCEPTION_OKAY && resultIndex < results->count) {
			matchMetricsAdd(&metrics, &results->items[resultIndex]);
			found = true;
		}
	}
	matchMetricsCopy(
		&metrics,
		method,
		difference,
		drift,
		iterations,
		matchedNodes);
	return found;
}

const char* fiftyoneDegreesResultsHashGetMatchedUserAgent(
	fiftyoneDegreesResultsHash *results,
	uint32_t resultIndex,
	fiftyoneDegreesException *exception) {
	if (results == NULL) {
		return NULL;
	}
	ResultsEvaluateAll(&results->b.b, exception);
	if (EXCEPTION_FAILED || resultIndex >= results->count) {
		return NULL;
	}
	return results->items[resultIndex].b.matchedUserAgent;
}

size_t fiftyoneDegreesResultsHashGetValuesJson(
	fiftyoneDegreesResultsHash* results,
	char* const buffer,
	size_t const length,
	fiftyoneDegreesException* exception) {

	int propertyIndex;
	Item propertyItem;
	DataSetHash* dataSet = (DataSetHash*)results->b.b.dataSet;
	DataReset(&propertyItem.data);

	// Set the state used with the JSON methods.
	Json s = {
		{ buffer, length, NULL, 0, 0, false },
		dataSet->strings,
		NULL,
		NULL,
		exception,
		FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING // only strings in device-detection
	};

	// Ensure any previous uses of the results to get values are released.
	resultsHashRelease(results);

	// Add the start character.
	JsonDocumentStart(&s);

    bool firstProperty = true;
    
	// For each of the available properties and values.
	for (uint32_t i = 0; i < dataSet->b.b.available->count; i++) {
		// Get the data set property index.
		propertyIndex = PropertiesGetPropertyIndexFromAvailableIndex(
			dataSet->b.b.available, 
			i);
		if (propertyIndex >= 0) {
            // Write the property and values only if we have them
            // Otherwise we could have ended up with {"key1":,"key2":} invalid json
            // A non-NULL return is not enough: when the matched profile has
            // no values for the property it returns the list's items with a
            // count of zero, so the count must be checked too.
            if (resultsHashGetValues(results, (int)i, exception) != NULL &&
                EXCEPTION_OKAY &&
                results->values.count > 0) {
                // Get the property.
            	const CollectionKey propertyKey = {
					{propertyIndex},
					CollectionKeyType_Property,
				};
                s.property = (Property*)dataSet->properties->get(
                    dataSet->properties,
					&propertyKey,
                    &propertyItem,
                    exception);

                if (s.property != NULL && EXCEPTION_OKAY){
                    // Write the property separator if not the first property.
                    if (!firstProperty) {
                        JsonPropertySeparator(&s);
                    }
                    
                    // Write the start of the property.
                    JsonPropertyStart(&s);
                    
                    // Write values
                    s.values = &results->values;
                    JsonPropertyValues(&s);

                    // Write the end of the property.
                    JsonPropertyEnd(&s);
                    
                    // Release the property.
                    COLLECTION_RELEASE(dataSet->properties, &propertyItem);
                    
                    firstProperty = false;
                }
            }
		}
	}

	// IsCrawler set by Web Bot Auth where the data set has no IsCrawler.
	if (ResultsHasOverrideValue(
		&results->b.b,
		dataSet->b.b.available->count)) {
		static const char isCrawler[] = "\"" FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY
			"\":\"" FIFTYONE_DEGREES_WEB_BOT_AUTH_VALUE "\"";
		if (!firstProperty) {
			JsonPropertySeparator(&s);
		}
		StringBuilderAddChars(&s.builder, isCrawler, sizeof(isCrawler) - 1);
	}

	// Add the end character.
	JsonDocumentEnd(&s);

	return s.builder.added;
}
