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

/**
 * @file HashScans.c
 * @brief Compiles its own copy of hash.c, so the tests can choose which scan it
 * uses and call the scans, which are static, themselves.
 */

/** A scan that needs more characters than this uses the rolling hash. */
static int scanPrefixLimit = 0;
#define PREFIX_LIMIT scanPrefixLimit

/** The work the searches with drift and difference can do for a component. */
static int scanSearchAllowance = 0;
#define SEARCH_ALLOWANCE scanSearchAllowance

#include "../../../src/dd/hash/hash.c"
#include "HashScans.h"

bool hashScansSet(hashScansKind kind) {
	scanPrefixLimit = kind == HASH_SCANS_ROLLING ? 0 : PREFIX_CAPACITY;
#ifdef PREFIX_AVX2
	// Below zero means not worked out yet, so hasAvx2 asks the processor again.
	AVX2_WRITE(kind == HASH_SCANS_AVX2 ? -1 : 0);
	return kind != HASH_SCANS_AVX2 || hasAvx2();
#else
	return kind != HASH_SCANS_AVX2;
#endif
}

void hashScansSetAllowance(int allowance) {
	scanSearchAllowance = allowance;
}

bool hashScansNearest(
	fiftyoneDegreesGraphNode *node,
	uint32_t hash,
	int allowedDifference,
	uint32_t *code,
	int *difference,
	int *work) {
	detectionState state;
	const int allowance = 1000000;
	memset(&state, 0, sizeof(state));
	state.node.data.ptr = (byte*)node;
	state.hash = hash;
	state.allowedDifference = allowedDifference;
	state.searchAllowance = allowance;
	const GraphNodeHash * const record =
		getMatchingHashFromListNodeWithinDifference(&state);
	*code = record == NULL ? 0 : record->hashCode;
	*difference = state.difference;
	*work = allowance - state.searchAllowance;
	return record != NULL;
}

bool hashScansAvx2(void) {
#ifdef PREFIX_AVX2
	return hasAvx2();
#else
	return false;
#endif
}

/** Sets the hashes of a scan so that position n has the hash hashes[n]. */
static void setScan(
	prefixScan *scan,
	const uint32_t *zeros,
	const uint32_t *hashes,
	int first,
	int last) {
	scan->prefix = zeros;
	scan->ahead = hashes;
	scan->power = 1;
	scan->first = first;
	scan->last = last;
}

int hashScansPrefix(
	int nodeLength,
	const char *target,
	size_t length,
	int first,
	int last) {
	GraphNode node;
	ResultHash result;
	detectionState state;
	prefixScan scan;
	memset(&node, 0, sizeof(node));
	memset(&result, 0, sizeof(result));
	memset(&state, 0, sizeof(state));
	node.length = (byte)nodeLength;
	result.b.targetUserAgent = target;
	result.b.targetUserAgentLength = length;
	state.result = &result;
	state.node.data.ptr = (byte*)&node;
	state.firstIndex = first;
	state.lastIndex = last;
	state.prefixCount = 1;
	return prefixScanInit(&state, &scan);
}

int hashScansFind(
	const uint32_t *zeros,
	const uint32_t *hashes,
	int first,
	int last,
	const uint32_t codes[3]) {
	prefixScan scan;
	setScan(&scan, zeros, hashes, first, last);
	return prefixScanFind(&scan, codes[0], codes[1], codes[2]);
}

int hashScansTable(
	fiftyoneDegreesGraphNode *node,
	const uint32_t *zeros,
	const uint32_t *hashes,
	int first,
	int last,
	uint32_t *found) {
	prefixScan scan;
	GraphNodeHash *record;
	setScan(&scan, zeros, hashes, first, last);
	const int position = prefixScanTable(node, &scan, &record);
	*found = record == NULL ? 0 : record->hashCode;
	return position;
}

bool hashScansFilterHoldsEveryRecord(const fiftyoneDegreesGraphNode *node) {
	const GraphNodeHash * const records = (const GraphNodeHash*)(node + 1);
	scanFilter filter;
	scanFilterSet(&filter, node);
	for (int32_t i = 0; i < node->hashesCount; i++) {
		if (scanFilterTest(&filter, records[i].hashCode) == false) {
			return false;
		}
	}
	return true;
}

/** The node isn't from a collection, so there is nothing to release. */
static void releaseNothing(Item *item) {
	(void)item;
}

static hashScansOutcome evaluateNode(
	fiftyoneDegreesGraphNode *node,
	const char *target,
	size_t length,
	int first,
	int last,
	int difference,
	int drift,
	int *work) {
	Collection nodes;
	DataSetHash dataSet = { 0 };
	ResultHash result;
	detectionState state;
	hashScansOutcome outcome;
	EXCEPTION_CREATE;
	memset(&nodes, 0, sizeof(nodes));
	memset(&result, 0, sizeof(result));
	memset(&state, 0, sizeof(state));
	nodes.release = releaseNothing;
	dataSet.nodes = &nodes;
	result.b.targetUserAgent = target;
	result.b.targetUserAgentLength = length;
	state.dataSet = &dataSet;
	state.result = &result;
	state.exception = exception;
	state.node.data.ptr = (byte*)node;
	state.firstIndex = first;
	state.lastIndex = last;
	state.prefixCount = 1;
	state.allowedDifference = difference;
	state.allowedDrift = drift;
	state.searchAllowance = INT_MAX;
	if (node->hashesCount == 1) {
		evaluateBinaryNode(&state);
	}
	else {
		evaluateListNode(&state);
	}
	outcome.matched = state.matchedNodes;
	outcome.leaf = state.profileOffset;
	outcome.hash = state.hash;
	outcome.position = state.currentIndex;
	*work = INT_MAX - state.searchAllowance;
	return outcome;
}

hashScansOutcome hashScansNode(
	fiftyoneDegreesGraphNode *node,
	const char *target,
	size_t length,
	int first,
	int last) {
	int work;
	return evaluateNode(node, target, length, first, last, 0, 0, &work);
}

int hashScansNodeWork(
	fiftyoneDegreesGraphNode *node,
	const char *target,
	size_t length,
	int first,
	int last,
	int difference,
	int drift) {
	int work;
	evaluateNode(
		node, target, length, first, last, difference, drift, &work);
	return work;
}
