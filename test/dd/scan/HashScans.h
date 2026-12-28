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

#ifndef FIFTYONE_DEGREES_HASH_SCANS_INCLUDED
#define FIFTYONE_DEGREES_HASH_SCANS_INCLUDED

/**
 * @file HashScans.h
 * @brief Chooses the scan HashScans.c uses, and calls the scans directly.
 */

#include <stdbool.h>
#include <stdint.h>
#include "../../../src/dd/hash/hash.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The ways an exact scan can work out the hash at each position. */
typedef enum {
	HASH_SCANS_ROLLING, /**< From the hash of the position before */
	HASH_SCANS_ONE, /**< From the prefix hashes, one position at a time */
	HASH_SCANS_AVX2 /**< From the prefix hashes, eight positions at a time */
} hashScansKind;

/**
 * Sets the scan every later detection uses.
 * @return false if this build or processor doesn't have the scan
 */
bool hashScansSet(hashScansKind kind);

/**
 * Sets the work that searches with drift and difference can do for a component
 * in every later detection.
 */
void hashScansSetAllowance(int allowance);

/**
 * Finds the record of a node whose code is nearest to the hash.
 * @param code set to the hash code of the record, or 0
 * @param difference set to the difference between the hash and the code, or 0
 * @param work set to the work the search used
 * @return true if there is a record within the allowed difference
 */
bool hashScansNearest(
	fiftyoneDegreesGraphNode *node,
	uint32_t hash,
	int allowedDifference,
	uint32_t *code,
	int *difference,
	int *work);

/**
 * Looks for a node's codes at each position, with a difference, a drift or
 * both.
 * @return the work the search used
 */
int hashScansNodeWork(
	fiftyoneDegreesGraphNode *node,
	const char *target,
	size_t length,
	int first,
	int last,
	int difference,
	int drift);

/** @return true if a scan with prefix hashes would use AVX2 */
bool hashScansAvx2(void);

/**
 * Asks whether the prefix hashes cover a scan, as a detection does.
 * @param nodeLength characters the node hashes, up to 255
 * @return 1 if they do, -1 if the scan uses the rolling hash, or 0 if the first
 * position is past the end of the target
 */
int hashScansPrefix(
	int nodeLength,
	const char *target,
	size_t length,
	int first,
	int last);

/**
 * Finds the first of three codes. Position n has the hash hashes[n].
 * @param zeros as many zeros as there are hashes
 * @return the position, or -1
 */
int hashScansFind(
	const uint32_t *zeros,
	const uint32_t *hashes,
	int first,
	int last,
	const uint32_t codes[3]);

/**
 * Finds the first hash that a hash table node holds.
 * @param found set to the hash code of the record, or 0
 * @return the position, or -1
 */
int hashScansTable(
	fiftyoneDegreesGraphNode *node,
	const uint32_t *zeros,
	const uint32_t *hashes,
	int first,
	int last,
	uint32_t *found);

/** @return true if the node's miss filter lets each of its records through */
bool hashScansFilterHoldsEveryRecord(const fiftyoneDegreesGraphNode *node);

/** What a node gave, and the state the scan left for what follows it. */
typedef struct {
	int matched; /**< 1 if a record matched, otherwise 0 */
	uint32_t leaf; /**< The leaf the record, or the unmatched branch, gave */
	uint32_t hash; /**< The hash at the last position compared */
	int position; /**< The last position compared */
} hashScansOutcome;

/**
 * Evaluates one node, choosing the scan as a detection does. The offsets of the
 * node and its records must all be of leaves, so not above zero.
 */
hashScansOutcome hashScansNode(
	fiftyoneDegreesGraphNode *node,
	const char *target,
	size_t length,
	int first,
	int last);

#ifdef __cplusplus
}
#endif

#endif
