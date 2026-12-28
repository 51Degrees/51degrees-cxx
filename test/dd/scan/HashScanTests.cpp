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
 * @file HashScanTests.cpp
 * @brief Tests that the scans hash.c can use for the same evidence all give the
 * same results: the rolling hash, and the prefix hashes compared one position
 * at a time or eight at a time with AVX2.
 */

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstring>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include "../Constants.hpp"
#include "../../common/Base.hpp"
#include "../../../src/common/yamlfile.h"
#include "HashScans.h"

namespace {

/** Evidence for one detection, each pair with its prefix, such as header. */
typedef std::vector<std::pair<std::string, std::string>> Record;

/** Longer than any evidence these tests make. */
const size_t maxLength = 4000;

/** The records in the file, as the iterator doesn't say if it stops early. */
const size_t evidenceRecords = 20000;

/** Adds the record the YAML file iterator read. */
void addRecord(
	fiftyoneDegreesKeyValuePair *pairs,
	uint16_t count,
	void *state) {
	Record record;
	for (uint16_t i = 0; i < count; i++) {
		record.emplace_back(pairs[i].key, pairs[i].value);
	}
	((std::vector<Record>*)state)->push_back(record);
}

std::vector<Record> readRecords(const std::string &fileName) {
	const uint16_t maxPairs = 20;
	std::vector<std::vector<char>> text(
		maxPairs * 2, std::vector<char>(maxLength));
	std::vector<fiftyoneDegreesKeyValuePair> pairs(maxPairs);
	for (uint16_t i = 0; i < maxPairs; i++) {
		pairs[i].key = text[i * 2].data();
		pairs[i].keyLength = maxLength;
		pairs[i].value = text[i * 2 + 1].data();
		pairs[i].valueLength = maxLength;
	}
	std::vector<char> buffer(maxLength * 2);
	std::vector<Record> records;
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, fiftyoneDegreesYamlFileIterate(
		fileName.c_str(), buffer.data(), buffer.size(), pairs.data(), maxPairs,
		&records, addRecord)) << "The evidence file couldn't be opened.";
	return records;
}

class HashScanTests : public Base {
protected:
	void SetUp() override {
		Base::SetUp();
		std::string dataFile;
		for (int i = 0; i < _HashFileNamesLength && dataFile.empty(); i++) {
			dataFile = GetFilePath(_dataFolderName, _HashFileNames[i]);
		}
		if (dataFile.empty()) {
			GTEST_SKIP() << "No Hash data file was found.";
		}
		records = readRecords(GetFilePath(_dataFolderName, _evidenceFileName));
		ASSERT_EQ(evidenceRecords, records.size()) <<
			"The evidence file wasn't read to the end.";
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		fiftyoneDegreesConfigHash config = fiftyoneDegreesHashInMemoryConfig;
		config.b.maxMatchedUserAgentLength = maxLength;
		fiftyoneDegreesPropertiesRequired properties =
			fiftyoneDegreesPropertiesDefault;
		fiftyoneDegreesHashInitManagerFromFile(
			&manager, &config, &properties, dataFile.c_str(), exception);
		FIFTYONE_DEGREES_EXCEPTION_THROW;
		loaded = true;
	}

	void TearDown() override {
		hashScansSet(HASH_SCANS_AVX2);
		hashScansSetAllowance(0);
		if (loaded) {
			fiftyoneDegreesResourceManagerFree(&manager);
		}
		// Released here as the memory check in the base class would otherwise
		// count them as leaks.
		std::vector<Record>().swap(records);
		Base::TearDown();
	}

	/**
	 * The device id, the match metrics and the matched characters of every
	 * result of a detection.
	 */
	std::string detect(const Record &record) {
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		std::ostringstream text;
		fiftyoneDegreesEvidenceKeyValuePairArray * const evidence =
			fiftyoneDegreesEvidenceCreate((uint32_t)record.size());
		for (const auto &pair : record) {
			const fiftyoneDegreesEvidencePrefixMap * const prefix =
				fiftyoneDegreesEvidenceMapPrefix(pair.first.c_str());
			if (prefix != NULL) {
				fiftyoneDegreesEvidenceAddString(
					evidence,
					prefix->prefixEnum,
					pair.first.c_str() + prefix->prefixLength,
					pair.second.c_str());
			}
		}
		fiftyoneDegreesResultsHash * const results =
			fiftyoneDegreesResultsHashCreate(&manager, 0, 0);
		fiftyoneDegreesResultsHashFromEvidence(results, evidence, exception);
		FIFTYONE_DEGREES_EXCEPTION_THROW;
		char deviceId[1000];
		fiftyoneDegreesHashGetDeviceIdFromResults(
			results, deviceId, sizeof(deviceId), exception);
		FIFTYONE_DEGREES_EXCEPTION_THROW;
		text << deviceId;
		for (uint32_t i = 0; i < results->count; i++) {
			fiftyoneDegreesHashMatchMethod method;
			int32_t difference, drift, iterations, matchedNodes;
			fiftyoneDegreesResultsHashGetMatchMetricsForResult(
				results, i, &method, &difference, &drift, &iterations,
				&matchedNodes, exception);
			FIFTYONE_DEGREES_EXCEPTION_THROW;
			text << " | method " << method << " difference " << difference <<
				" drift " << drift << " iterations " << iterations <<
				" nodes " << matchedNodes;
			const char * const characters =
				results->items[i].b.matchedUserAgent;
			if (characters != NULL) {
				text << " characters " << characters;
			}
			if (matchedNodes > 0) {
				matchedResults++;
			}
		}
		fiftyoneDegreesResultsHashFree(results);
		fiftyoneDegreesEvidenceFree(evidence);
		return text.str();
	}

	/** Expects every scan to give each record the rolling hash's results. */
	void expectScansAgree(const std::vector<Record> &evidence) {
		ASSERT_TRUE(hashScansSet(HASH_SCANS_ROLLING));
		std::vector<std::string> expected;
		for (const Record &record : evidence) {
			expected.push_back(detect(record));
		}
		EXPECT_GT(matchedResults, 0) << "No evidence matched a node.";
		for (const hashScansKind kind : { HASH_SCANS_ONE, HASH_SCANS_AVX2 }) {
			if (hashScansSet(kind) == false) {
				continue;
			}
			for (size_t i = 0; i < evidence.size(); i++) {
				ASSERT_EQ(expected[i], detect(evidence[i])) <<
					"Scan " << kind << ", record " << i;
			}
		}
	}

	/** Sets the difference and drift that later detections allow. */
	void allow(int difference, int drift) {
		fiftyoneDegreesDataSetHash * const dataSet =
			fiftyoneDegreesDataSetHashGet(&manager);
		fiftyoneDegreesConfigHash &config =
			const_cast<fiftyoneDegreesConfigHash&>(dataSet->config);
		config.difference = difference;
		config.drift = drift;
		fiftyoneDegreesDataSetHashRelease(dataSet);
	}

	fiftyoneDegreesResourceManager manager;
	bool loaded = false;
	int matchedResults = 0;
	std::vector<Record> records;
};

/** The hashes at 100 positions, for calling a scan directly. */
class Positions {
public:
	Positions() : zeros(count, 0), hashes(count) {
		for (uint32_t &hash : hashes) {
			hash = next();
		}
	}

	/**
	 * A hash no other of 4,096 calls gives, as the lowest 12 bits count them.
	 */
	uint32_t next() {
		return ((uint32_t)random() << 12) | ++calls;
	}

	static const int count = 100;
	std::vector<uint32_t> zeros;
	std::vector<uint32_t> hashes;

private:
	std::mt19937 random{ 51 };
	uint32_t calls = 0;
};

/** The scans which use prefix hashes that this build and processor have. */
std::vector<hashScansKind> prefixScans() {
	std::vector<hashScansKind> kinds;
	for (const hashScansKind kind : { HASH_SCANS_ONE, HASH_SCANS_AVX2 }) {
		if (hashScansSet(kind)) {
			kinds.push_back(kind);
		}
	}
	return kinds;
}

}

/** Every record of the evidence file. */
TEST_F(HashScanTests, EvidenceRecords) {
	expectScansAgree(records);
}

/**
 * User-Agents up to 2,000 characters. Each has a real User-Agent at the start,
 * in the middle or at the end, with others or bytes that aren't ASCII around
 * it. The nodes of a data file may not look past the 512 characters the prefix
 * hashes cover, so HashScanPositionTests.PastThePrefixHashes uses some that do.
 */
TEST_F(HashScanTests, LongUserAgents) {
	std::string bytes;
	for (int i = 0x80; i <= 0xFF; i++) {
		bytes += (char)i;
	}
	std::vector<Record> evidence;
	for (size_t i = 0; i + 1 < records.size(); i += 20) {
		std::string userAgent, other;
		for (const auto &pair : records[i]) {
			if (pair.first == "header.user-agent") userAgent = pair.second;
		}
		for (const auto &pair : records[i + 1]) {
			if (pair.first == "header.user-agent") other = pair.second;
		}
		if (userAgent.empty() || other.empty()) {
			continue;
		}
		for (const size_t length : { 511, 512, 513, 600, 2000 }) {
			for (const std::string &pad : { other, bytes }) {
				for (const size_t place : { 0, 1, 2 }) {
					std::string text;
					const size_t before = userAgent.size() >= length ?
						0 : (length - userAgent.size()) * place / 2;
					while (text.size() < before) text += pad;
					text.resize(before);
					text += userAgent;
					while (text.size() < length) text += pad;
					text.resize(length);
					evidence.push_back({ { "header.user-agent", text } });
				}
			}
		}
	}
	ASSERT_FALSE(evidence.empty()) << "No User-Agent was read.";
	expectScansAgree(evidence);
}

/**
 * Each kind is the scan a detection then uses, so the other tests compare what
 * they say they do. The prefix hashes cover a scan of up to 512 characters.
 */
TEST(HashScanPositionTests, Choice) {
	const std::string text(700, 'a');
	const auto prefix = [&text](int nodeLength, int first, int last) {
		return hashScansPrefix(
			nodeLength, text.c_str(), text.size(), first, last);
	};
	ASSERT_TRUE(hashScansSet(HASH_SCANS_ROLLING));
	EXPECT_EQ(-1, prefix(12, 0, 500));
	EXPECT_EQ(-1, prefix(1, 0, 0));
	for (const hashScansKind kind : prefixScans()) {
		hashScansSet(kind);
		EXPECT_EQ(kind == HASH_SCANS_AVX2, hashScansAvx2()) << "Scan " << kind;
		EXPECT_EQ(1, prefix(12, 0, 500)) << "512 characters";
		EXPECT_EQ(-1, prefix(12, 0, 501)) << "513 characters";
		EXPECT_EQ(-1, prefix(12, 510, 5)) << "Last position before the first";
		EXPECT_EQ(0, prefix(12, 689, 695)) << "Past the end of the target";
		EXPECT_EQ(-1, prefix(12, -1, 5)) << "Before the target";
		EXPECT_EQ(-1, prefix(0, 0, 5)) << "Node with no characters";
		EXPECT_EQ(1, prefix(128, 0, 5)) << "Longest node with a power";
		EXPECT_EQ(-1, prefix(129, 0, 5)) << "Node longer than the powers";
	}
	hashScansSet(HASH_SCANS_AVX2);
}

/** Skipped where the other tests compare two scans, not three. */
TEST(HashScanPositionTests, Avx2) {
	if (hashScansSet(HASH_SCANS_AVX2) == false) {
		GTEST_SKIP() << "This build or processor has no AVX2, so these tests "
			"didn't compare that scan.";
	}
	EXPECT_TRUE(hashScansAvx2());
}

/**
 * A list scan finds each of its codes at every position of scans of 1 to 40
 * positions, the first where there are two, and none where there is none.
 */
TEST(HashScanPositionTests, List) {
	Positions positions;
	const uint32_t codes[3] = {
		positions.next(), positions.next(), positions.next() };
	for (const hashScansKind kind : prefixScans()) {
		hashScansSet(kind);
		for (int first = 0; first < 9; first++) {
			for (int last = first; last < first + 40; last++) {
				std::vector<uint32_t> hashes = positions.hashes;
				// Just outside the scan, so never found.
				if (first > 0) hashes[first - 1] = codes[0];
				hashes[last + 1] = codes[0];
				ASSERT_EQ(-1, hashScansFind(positions.zeros.data(),
					hashes.data(), first, last, codes)) << "Scan " << kind;
				for (int n = last; n >= first; n--) {
					// Those after n already have a code, so n is the first.
					hashes[n] = codes[n % 3];
					ASSERT_EQ(n, hashScansFind(positions.zeros.data(),
						hashes.data(), first, last, codes)) <<
						"Scan " << kind << " from " << first << " to " << last;
				}
			}
		}
	}
	hashScansSet(HASH_SCANS_AVX2);
}

/**
 * A table scan finds each record at every position, for tables of 2 to 1,100
 * records, which is either side of the most a miss filter is made for. Every
 * record passes the filter.
 */
TEST(HashScanPositionTests, Table) {
	Positions positions;
	for (const int32_t size : { 2, 3, 8, 100, 1024, 1025, 1100 }) {
		std::vector<fiftyoneDegreesGraphNodeHash> memory(
			(size_t)size +
			sizeof(fiftyoneDegreesGraphNode) /
			sizeof(fiftyoneDegreesGraphNodeHash) + 1);
		fiftyoneDegreesGraphNode * const node =
			(fiftyoneDegreesGraphNode*)memory.data();
		node->hashesCount = size;
		node->modulo = size;
		fiftyoneDegreesGraphNodeHash * const table =
			(fiftyoneDegreesGraphNodeHash*)(node + 1);
		// One record in each slot, so there are no collision buckets.
		std::vector<uint32_t> codes;
		for (int32_t slot = 0; slot < size; slot++) {
			uint32_t code = positions.next();
			code = code / (uint32_t)size * (uint32_t)size + (uint32_t)slot;
			table[slot].hashCode = code;
			table[slot].nodeOffset = 1;
			codes.push_back(code);
		}
		EXPECT_TRUE(hashScansFilterHoldsEveryRecord(node)) << size;
		std::vector<uint32_t> misses = positions.hashes;
		for (uint32_t &hash : misses) {
			while (table[hash % (uint32_t)size].hashCode == hash) {
				hash = positions.next();
			}
		}
		for (const hashScansKind kind : prefixScans()) {
			hashScansSet(kind);
			uint32_t found;
			for (int last = 0; last < 80; last++) {
				ASSERT_EQ(-1, hashScansTable(node, positions.zeros.data(),
					misses.data(), 0, last, &found));
				for (int n = 0; n <= last; n++) {
					std::vector<uint32_t> hashes = misses;
					const uint32_t code =
						codes[(size_t)(n * 81 + last) % codes.size()];
					hashes[n] = code;
					ASSERT_EQ(n, hashScansTable(node, positions.zeros.data(),
						hashes.data(), 0, last, &found)) << "Scan " << kind <<
						", " << size << " records, last " << last;
					ASSERT_EQ(code, found);
				}
			}
		}
	}
	hashScansSet(HASH_SCANS_AVX2);
}

/**
 * Nodes whose scans end either side of the 512 characters the prefix hashes
 * cover, where a detection changes to the rolling hash, and of the end of the
 * evidence. Each node is tried with a record for each position in and near the
 * scan, and with none.
 */
TEST(HashScanPositionTests, PastThePrefixHashes) {
	std::mt19937 random(51);
	std::string text;
	for (int i = 0; i < 700; i++) {
		text += (char)(1 + random() % 255);
	}
	/* The hash of characters, as the data file has it for a record. */
	const auto hashOf = [&text](int start, int length) {
		uint32_t hash = 0;
		for (int i = start; i < start + length; i++) {
			hash = hash * 997 + (uint32_t)text[i];
		}
		return hash;
	};
	Positions positions;
	int matched = 0, unmatched = 0;
	for (const size_t evidence : { 505, 512, 513, 600, 700 }) {
	for (const int length : { 1, 4, 16 }) {
	for (const int records : { 1, 2, 3, 6, 40 }) {
	for (const int first : { 0, 470, 490, 500, 511, 512, 530 }) {
	for (const int last : { first, first + 7, first + 8, first + 30 }) {
	for (int place = first - 1; place <= last + 1; place++) {
		std::vector<fiftyoneDegreesGraphNodeHash> memory(
			(size_t)records +
			sizeof(fiftyoneDegreesGraphNode) /
			sizeof(fiftyoneDegreesGraphNodeHash) + 1);
		fiftyoneDegreesGraphNode * const node =
			(fiftyoneDegreesGraphNode*)memory.data();
		fiftyoneDegreesGraphNodeHash * const table =
			(fiftyoneDegreesGraphNodeHash*)(node + 1);
		node->length = (uint8_t)length;
		node->hashesCount = records;
		node->modulo = records == 40 ? records : 0;
		node->unmatchedNodeOffset = -1000;
		const uint32_t code = place < 0 ||
			place + length > (int)text.size() ?
			positions.next() : hashOf(place, length);
		if (records == 40) {
			for (int i = 0; i < records; i++) {
				table[i].hashCode = positions.next() / 40 * 40 + i;
				table[i].nodeOffset = -1 - i;
			}
			table[code % 40].hashCode = code;
		}
		else {
			// A list is in order, so put the code where it belongs.
			std::vector<uint32_t> codes{ code };
			while ((int)codes.size() < records) {
				codes.push_back(positions.next());
			}
			std::sort(codes.begin(), codes.end());
			for (int i = 0; i < records; i++) {
				table[i].hashCode = codes[i];
				table[i].nodeOffset = -1 - i;
			}
		}
		ASSERT_TRUE(hashScansSet(HASH_SCANS_ROLLING));
		const hashScansOutcome expected = hashScansNode(
			node, text.c_str(), evidence, first, last);
		expected.matched ? matched++ : unmatched++;
		for (const hashScansKind kind : prefixScans()) {
			hashScansSet(kind);
			const hashScansOutcome actual = hashScansNode(
				node, text.c_str(), evidence, first, last);
			ASSERT_TRUE(expected.matched == actual.matched &&
				expected.leaf == actual.leaf &&
				expected.hash == actual.hash &&
				expected.position == actual.position) <<
				"Scan " << kind << ", evidence " << evidence << ", length " <<
				length << ", records " << records << ", first " << first <<
				", last " << last << ", place " << place << ". Rolling leaf " <<
				expected.leaf << " position " << expected.position <<
				", this leaf " << actual.leaf << " position " <<
				actual.position;
		}
	}}}}}}
	EXPECT_GT(matched, 0);
	EXPECT_GT(unmatched, 0);
	hashScansSet(HASH_SCANS_AVX2);
}

namespace {

/**
 * Splits what detect gave into the profile id and the metrics of each result.
 */
std::vector<std::string> split(const std::string &text) {
	std::vector<std::string> parts;
	std::string::size_type start = 0, end;
	while ((end = text.find(" | ", start)) != std::string::npos) {
		parts.push_back(text.substr(start, end - start));
		start = end + 3;
	}
	parts.push_back(text.substr(start));
	std::istringstream ids(parts[0]);
	std::string id;
	parts.erase(parts.begin());
	while (std::getline(ids, id, '-')) {
		parts.push_back(id);
	}
	return parts;
}

}

/**
 * Parts of User-Agents with a character changed, which often match only with a
 * difference or a drift. With enough work allowed some do, and with none
 * allowed each result is that of an exact search. Each component has its own
 * allowance, so in between each one's result is that of one or the other.
 */
TEST_F(HashScanTests, SearchAllowance) {
	std::mt19937 random(51);
	std::vector<Record> evidence;
	for (size_t i = 0; i < records.size(); i += 100) {
		for (const auto &pair : records[i]) {
			if (pair.first == "header.user-agent" && pair.second.size() > 40) {
				std::string part = pair.second.substr(
					random() % (pair.second.size() - 40), 8 + random() % 32);
				part[random() % part.size()] = (char)(33 + random() % 94);
				evidence.push_back({ { "header.user-agent", part } });
			}
		}
	}
	ASSERT_FALSE(evidence.empty()) << "No User-Agent was read.";
	ASSERT_TRUE(hashScansSet(HASH_SCANS_ONE));
	std::vector<Record> within;
	int matched = 0, ended = 0, completed = 0;
	for (const Record &record : evidence) {
		allow(0, 0);
		const std::string exact = detect(record);
		allow(10, 2);
		hashScansSetAllowance(INT_MAX);
		const std::string tolerant = detect(record);
		if (tolerant != exact) {
			matched++;
		}
		for (const int allowance : { 1, 10000, 200000 }) {
			hashScansSetAllowance(allowance);
			const std::string limited = detect(record);
			const std::vector<std::string> parts = split(limited);
			ASSERT_EQ(split(exact).size(), parts.size());
			ASSERT_EQ(split(tolerant).size(), parts.size());
			for (size_t i = 0; i < parts.size(); i++) {
				ASSERT_TRUE(parts[i] == split(exact)[i] ||
					parts[i] == split(tolerant)[i]) << "Allowance " <<
					allowance << " gave part of a match for " <<
					record[0].second << "\nExact " << exact <<
					"\nTolerant " << tolerant << "\nLimited " << limited;
				if (split(exact)[i] != split(tolerant)[i]) {
					parts[i] == split(exact)[i] ? ended++ : completed++;
				}
			}
			if (limited == tolerant && tolerant != exact) {
				within.push_back(record);
			}
			if (allowance == 1) {
				ASSERT_EQ(exact, limited);
			}
		}
	}

	// Find the least work each match needs. With a little less, the search ends
	// while it is part way through the graph, after a node has matched.
	ASSERT_FALSE(within.empty()) << "No whole result was within the allowance.";
	for (size_t r = 0; r < within.size() && r < 5; r++) {
		allow(0, 0);
		const std::vector<std::string> exact = split(detect(within[r]));
		allow(10, 2);
		hashScansSetAllowance(INT_MAX);
		const std::string whole = detect(within[r]);
		const std::vector<std::string> tolerant = split(whole);
		int less = 1, enough = 200000;
		while (enough - less > 1) {
			const int middle = less + (enough - less) / 2;
			hashScansSetAllowance(middle);
			(detect(within[r]) == whole ? enough : less) = middle;
		}
		for (int allowance = less; allowance > less - 400 && allowance > 0;
			allowance--) {
			hashScansSetAllowance(allowance);
			const std::vector<std::string> parts = split(detect(within[r]));
			ASSERT_EQ(tolerant.size(), parts.size());
			for (size_t i = 0; i < parts.size(); i++) {
				ASSERT_TRUE(parts[i] == exact[i] || parts[i] == tolerant[i]) <<
					"Allowance " << allowance << " gave part of a match for " <<
					within[r][0].second << ": " << parts[i];
			}
		}
	}
	EXPECT_GT(matched, 0) << "Nothing matched with a difference or drift.";
	EXPECT_GT(ended, 0) << "No search was ended by its allowance.";
	EXPECT_GT(completed, 0) << "No search matched within its allowance.";
}

namespace {

/** Counts the nodes read, and then reads them as the collection does. */
int nodesRead = 0;
fiftyoneDegreesCollectionGetMethod readNode = nullptr;

void* countNode(
	const fiftyoneDegreesCollection *collection,
	const fiftyoneDegreesCollectionKey *key,
	fiftyoneDegreesCollectionItem *item,
	fiftyoneDegreesException *exception) {
	nodesRead++;
	return readNode(collection, key, item, exception);
}

}

/**
 * A User-Agent that matches nothing is searched for with every tolerance. The
 * nodes read don't go past those the work allows, however many times larger the
 * difference and drift are, and all the headers of a component share it.
 */
TEST_F(HashScanTests, SearchAllowanceLimitsNodes) {
	const int allowance = 8000;
	std::mt19937 random(51);
	std::string text;
	for (int i = 0; i < 500; i++) {
		text += (char)(33 + random() % 94);
	}
	Record record{ { "header.user-agent", text } };
	for (const char * const name : { "sec-ch-ua", "sec-ch-ua-mobile",
		"sec-ch-ua-model", "sec-ch-ua-platform", "device-stock-ua",
		"x-operamini-phone-ua" }) {
		record.push_back({ std::string("header.") + name, text });
	}
	fiftyoneDegreesDataSetHash * const dataSet =
		fiftyoneDegreesDataSetHashGet(&manager);
	readNode = dataSet->nodes->get;
	dataSet->nodes->get = countNode;
	const int components = (int)dataSet->componentsList.count;
	const auto count = [&](int difference, int drift) {
		allow(difference, drift);
		nodesRead = 0;
		detect(record);
		return nodesRead;
	};
	hashScansSetAllowance(allowance);
	const int exact = count(0, 0);
	const int one = count(1, 1);
	const int many = count(1000, 10);
	hashScansSetAllowance(INT_MAX);
	const int unlimited = count(1, 1);
	dataSet->nodes->get = readNode;
	fiftyoneDegreesDataSetHashRelease(dataSet);
	// Each node uses at least 8 units of the work.
	const int limit = exact + components * (allowance / 8 + 1);
	EXPECT_GT(exact, 0);
	EXPECT_LE(one, limit);
	EXPECT_LE(many, limit);
	EXPECT_GT(unlimited, limit) <<
		"The User-Agent needs less work than the limit, so it shows nothing.";
}

/**
 * The nearest code of lists and tables of up to 300 records, compared with a
 * look at every record. Some codes are at the ends of the range, where the
 * nearest can be the other way round.
 */
TEST(HashScanPositionTests, NearestCode) {
	Positions positions;
	std::mt19937 random(51);
	int found = 0, missed = 0;
	for (const int records : { 0, 1, 2, 3, 10, 40, 300 }) {
	for (const bool isTable : { false, true }) {
		if (isTable && records < 2) {
			continue;
		}
		std::vector<fiftyoneDegreesGraphNodeHash> memory(
			(size_t)records +
			sizeof(fiftyoneDegreesGraphNode) /
			sizeof(fiftyoneDegreesGraphNodeHash) + 1);
		fiftyoneDegreesGraphNode * const node =
			(fiftyoneDegreesGraphNode*)memory.data();
		fiftyoneDegreesGraphNodeHash * const table =
			(fiftyoneDegreesGraphNodeHash*)(node + 1);
		node->hashesCount = records;
		node->modulo = isTable ? records : 0;
		std::vector<uint32_t> codes;
		if (isTable) {
			for (int i = 0; i < records; i++) {
				// Half of the slots hold no code.
				if (i % 2 == 0) {
					const uint32_t block = i == 0 ? 1 : i == 2 ?
						UINT32_MAX / (uint32_t)records - 1 :
						positions.next() / (uint32_t)records / 2;
					table[i].hashCode = block * (uint32_t)records + i;
					codes.push_back(table[i].hashCode);
				}
			}
		}
		else {
			while ((int)codes.size() < records) {
				// The lowest and highest are near enough to each other for
				// either to be the nearest the other way round.
				codes.push_back(codes.empty() ? (records % 2 == 0 ? 50 : 5) :
					codes.size() == 1 ? UINT32_MAX - 9 : positions.next());
			}
			std::sort(codes.begin(), codes.end());
			for (int i = 0; i < records; i++) {
				table[i].hashCode = codes[i];
			}
		}
		for (const int allowed : { 1, 2, 10, 1000, 1 << 30, INT_MAX }) {
		for (int i = 0; i < 500; i++) {
			const uint32_t near = codes.empty() ? 0 :
				codes[random() % codes.size()];
			const uint32_t hash = i % 4 == 0 ? positions.next() :
				i % 4 == 1 ? (uint32_t)(i / 4 - 60) :
				near + (uint32_t)(random() % 25) - 12;
			uint32_t expected = 0, shortest = UINT32_MAX;
			for (const uint32_t code : codes) {
				const uint32_t above = code - hash, below = hash - code;
				const uint32_t distance = std::min(above, below);
				if (distance < shortest ||
					(distance == shortest && distance == above)) {
					shortest = distance;
					expected = code;
				}
			}
			const bool expectFound = shortest <= (uint32_t)allowed;
			uint32_t code;
			int difference, work;
			ASSERT_EQ(expectFound, hashScansNearest(
				node, hash, allowed, &code, &difference, &work)) <<
				records << " records, table " << isTable << ", hash " <<
				hash << ", allowed " << allowed << ", nearest " << expected;
			if (expectFound) {
				ASSERT_EQ(expected, code) << "Hash " << hash;
				ASSERT_EQ((int)shortest, difference);
			}
			else {
				ASSERT_EQ(0, difference);
			}
			if (isTable && expectFound == false) {
				// A quarter of the codes looked up, or of the records.
				ASSERT_EQ(
					(allowed < records / 2 ? allowed * 2 : records) / 4, work);
			}
			ASSERT_LE(work, records) << "Allowed " << allowed;
			expectFound ? found++ : missed++;
		}}
	}}
	EXPECT_GT(found, 0);
	EXPECT_GT(missed, 0);
}

/** Each position that is searched with a difference or a drift is counted. */
TEST(HashScanPositionTests, PositionWork) {
	const std::string text(200, 'a');
	std::vector<fiftyoneDegreesGraphNodeHash> memory(
		2 + sizeof(fiftyoneDegreesGraphNode) /
		sizeof(fiftyoneDegreesGraphNodeHash) + 1);
	fiftyoneDegreesGraphNode * const node =
		(fiftyoneDegreesGraphNode*)memory.data();
	fiftyoneDegreesGraphNodeHash * const records =
		(fiftyoneDegreesGraphNodeHash*)(node + 1);
	node->length = 4;
	node->unmatchedNodeOffset = -1000;
	records[0].hashCode = 1;
	records[1].hashCode = 2;
	for (const int count : { 1, 2 }) {
		node->hashesCount = count;
		const auto work = [&](int difference, int drift) {
			return hashScansNodeWork(node, text.c_str(), text.size(), 50, 99,
				difference, drift);
		};
		EXPECT_EQ(0, work(0, 0)) << count << " records";
		EXPECT_EQ(50, work(5, 0)) << count << " records";
		EXPECT_EQ(50, work(5, 3)) << count << " records";
		// The drift adds three positions at each end.
		EXPECT_EQ(56, work(0, 3)) << count << " records";
	}
}

/**
 * A node whose first position is before the target matches nothing, whichever
 * scan is used, though its code is that of the first characters.
 */
TEST(HashScanPositionTests, BeforeTheTarget) {
	const std::string text("abcdefghijklmnopqrstuvwxyz");
	std::vector<fiftyoneDegreesGraphNodeHash> memory(
		2 + sizeof(fiftyoneDegreesGraphNode) /
		sizeof(fiftyoneDegreesGraphNodeHash) + 1);
	fiftyoneDegreesGraphNode * const node =
		(fiftyoneDegreesGraphNode*)memory.data();
	fiftyoneDegreesGraphNodeHash * const records =
		(fiftyoneDegreesGraphNodeHash*)(node + 1);
	node->length = 4;
	node->unmatchedNodeOffset = -1000;
	for (const int count : { 1, 2 }) {
		node->hashesCount = count;
		records[0].hashCode = (('a' * 997u + 'b') * 997u + 'c') * 997u + 'd';
		records[0].nodeOffset = -1;
		records[1].hashCode = UINT32_MAX;
		records[1].nodeOffset = -2;
		for (const hashScansKind kind : {
			HASH_SCANS_ROLLING, HASH_SCANS_ONE, HASH_SCANS_AVX2 }) {
			if (hashScansSet(kind) == false) {
				continue;
			}
			EXPECT_EQ(1U, hashScansNode(
				node, text.c_str(), text.size(), 0, 10).leaf);
			EXPECT_EQ(1000U, hashScansNode(
				node, text.c_str(), text.size(), -3, 10).leaf) <<
				count << " records, scan " << kind;
		}
	}
	hashScansSet(HASH_SCANS_AVX2);
}

/**
 * A node whose characters pass the end of the target matches nothing, whatever
 * the code of its record. No hash is worked out for it.
 */
TEST(HashScanPositionTests, PastTheTarget) {
	const std::string text("abcdefghijklmnopqrstuvwxyz");
	std::vector<fiftyoneDegreesGraphNodeHash> memory(
		1 + sizeof(fiftyoneDegreesGraphNode) /
		sizeof(fiftyoneDegreesGraphNodeHash) + 1);
	fiftyoneDegreesGraphNode * const node =
		(fiftyoneDegreesGraphNode*)memory.data();
	fiftyoneDegreesGraphNodeHash * const record =
		(fiftyoneDegreesGraphNodeHash*)(node + 1);
	node->length = 4;
	node->hashesCount = 1;
	node->unmatchedNodeOffset = -1000;
	// The state's hash is zero before the node is evaluated.
	record->hashCode = 0;
	record->nodeOffset = -1;
	for (const hashScansKind kind : {
		HASH_SCANS_ROLLING, HASH_SCANS_ONE, HASH_SCANS_AVX2 }) {
		if (hashScansSet(kind)) {
			const hashScansOutcome outcome = hashScansNode(
				node, text.c_str(), text.size(), 23, 30);
			EXPECT_EQ(0, outcome.matched) << "Scan " << kind;
			EXPECT_EQ(1000U, outcome.leaf) << "Scan " << kind;
		}
	}
	hashScansSet(HASH_SCANS_AVX2);
}
