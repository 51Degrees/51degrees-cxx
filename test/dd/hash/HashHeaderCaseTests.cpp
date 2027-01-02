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

/**
 * @file HashHeaderCaseTests.cpp
 * @brief Loads copies of a data file, changed in memory, whose header names
 * the data set must make sense of. Header names that differ only in case are
 * the same HTTP header (RFC 9110 section 5.1), so a copy holding the
 * User-Agent name in two cases must load with every component header found
 * and give results for either name. A copy with a header name the data set
 * cannot use must fail to load and leave nothing allocated, and a copy with
 * no User-Agent header must load and process evidence.
 */

#include "../../common/pch.h"
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
#include "../Constants.hpp"
#include "../../common/Base.hpp"
#include "../../../src/dd/hash/hash.h"

/** A property every Hash data file has. */
static const char oneProperty[] = "IsMobile";

/** A User-Agent from Chrome on Windows. */
static const char chromeUserAgent[] =
	"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
	"(KHTML, like Gecko) Chrome/110.0.0.0 Safari/537.36";

class HashHeaderCaseTests : public Base {
protected:
	/** The bytes of the data file. */
	std::vector<unsigned char> data;

	/** The User-Agent header's name, as the data file holds it. */
	std::string userAgentName;

	/** The User-Agent name with the case of every letter changed. */
	std::string userAgentVariant;

	/** The unique id of the User-Agent header's name. */
	uint32_t userAgentId = 0;

	/** The unique id of the name of another header of the same component. */
	uint32_t otherId = 0;

	/** Where the User-Agent header's name starts in the data file. */
	size_t userAgentAt = 0;

	/** Where the name of the other header starts in the data file. */
	size_t otherAt = 0;

	/**
	 * Where each User-Agent name inside the name of a header made of several
	 * others starts in the data file.
	 */
	std::vector<size_t> userAgentSegmentsAt;

	void SetUp() override {
		Base::SetUp();
		std::string found;
		for (int i = _HashFileNamesLength - 1; i >= 0 && found.empty(); i--) {
			found = GetFilePath(_dataFolderName, _HashFileNames[i]);
		}
		ASSERT_FALSE(found.empty()) << "No data file was found.";
		FILE *file = nullptr;
		fiftyoneDegreesFileOpen(found.c_str(), &file);
		ASSERT_NE(nullptr, file) << "Could not open '" << found << "'.";
		fseek(file, 0, SEEK_END);
		data.resize((size_t)ftell(file));
		rewind(file);
		const size_t bytes = fread(data.data(), 1, data.size(), file);
		fclose(file);
		ASSERT_EQ(data.size(), bytes) << "Could not read '" << found << "'.";
		findNames();
	}

	void TearDown() override {
		// Released here as the memory check in the base class would otherwise
		// count them as leaks.
		std::vector<unsigned char>().swap(data);
		std::string().swap(userAgentName);
		std::string().swap(userAgentVariant);
		std::vector<size_t>().swap(userAgentSegmentsAt);
		Base::TearDown();
	}

	/**
	 * Loads the bytes from memory with the properties named, or every
	 * property when none are, which makes every component available.
	 */
	static fiftyoneDegreesStatusCode load(
		std::vector<unsigned char> &bytes,
		fiftyoneDegreesResourceManager *manager,
		fiftyoneDegreesException *exception,
		const char *required = oneProperty) {
		fiftyoneDegreesConfigHash config = fiftyoneDegreesHashInMemoryConfig;
		fiftyoneDegreesPropertiesRequired properties =
			fiftyoneDegreesPropertiesDefault;
		properties.string = required;
		return fiftyoneDegreesHashInitManagerFromMemory(
			manager,
			&config,
			&properties,
			bytes.data(),
			(long)bytes.size(),
			exception);
	}

	/**
	 * Gets a copy of the data file with the name at the offset replaced by
	 * the one given, which ends there.
	 */
	std::vector<unsigned char> withName(size_t at, const std::string &name) {
		std::vector<unsigned char> bytes(data);
		memcpy(bytes.data() + at, name.c_str(), name.size() + 1);
		return bytes;
	}

	/** True if the characters are the same, ignoring case. */
	static bool sameIgnoringCase(const char *a, const char *b, size_t length) {
		for (size_t i = 0; i < length; i++) {
			if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) {
				return false;
			}
		}
		return true;
	}

	/**
	 * Adds where each User-Agent name inside the header's name starts in the
	 * data file, when the header is made of several others.
	 */
	void addUserAgentSegments(
		fiftyoneDegreesHeader *header,
		fiftyoneDegreesHeader *userAgent,
		size_t at) {
		size_t start = 0;
		for (size_t end = 0; end <= header->nameLength; end++) {
			if (end == header->nameLength || header->name[end] == '\x1F') {
				if (end - start == userAgent->nameLength &&
					sameIgnoringCase(
						header->name + start,
						userAgent->name,
						userAgent->nameLength)) {
					userAgentSegmentsAt.push_back(at + start);
				}
				start = end + 1;
			}
		}
	}

	/** Gets the key value pair of the component at the index. */
	static fiftyoneDegreesComponentKeyValuePair pairAt(
		fiftyoneDegreesComponent *component,
		uint16_t index) {
		// The component is packed, so the pair is copied out before its
		// fields are read.
		fiftyoneDegreesComponentKeyValuePair pair;
		memcpy(&pair, &component->firstKeyValuePair + index, sizeof(pair));
		return pair;
	}

	/**
	 * Finds the User-Agent header, and another header of a component that
	 * has the User-Agent, whose name is at least as long and is not made of
	 * several others, and where each name is in the data file.
	 */
	void findNames() {
		fiftyoneDegreesResourceManager manager;
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		ASSERT_EQ(
			FIFTYONE_DEGREES_STATUS_SUCCESS,
			load(data, &manager, exception));
		fiftyoneDegreesDataSetHash *dataSet =
			fiftyoneDegreesDataSetHashGet(&manager);
		fiftyoneDegreesHeaders *headers = dataSet->b.b.uniqueHeaders;
		fiftyoneDegreesHeader *userAgent =
			&headers->items[dataSet->b.uniqueUserAgentHeaderIndex];
		userAgentId = userAgent->headerId;
		userAgentName = userAgent->name;
		std::string otherName;
		for (uint32_t c = 0;
			c < dataSet->componentsList.count && otherName.empty();
			c++) {
			fiftyoneDegreesComponent *component = (fiftyoneDegreesComponent*)
				dataSet->componentsList.items[c].data.ptr;
			bool hasUserAgent = false;
			for (uint16_t k = 0; k < component->keyValuesCount; k++) {
				hasUserAgent |= pairAt(component, k).key == userAgentId;
			}
			for (uint16_t k = 0;
				hasUserAgent && k < component->keyValuesCount &&
				otherName.empty();
				k++) {
				const uint32_t key = pairAt(component, k).key;
				fiftyoneDegreesHeader *header =
					fiftyoneDegreesHeadersGetHeaderFromUniqueId(headers, key);
				if (header != nullptr &&
					header != userAgent &&
					header->headerId == key &&
					header->nameLength >= userAgent->nameLength &&
					strchr(header->name, '\x1F') == nullptr) {
					otherId = key;
					otherName = header->name;
				}
			}
		}
		const size_t strings = (size_t)dataSet->header.strings.startPosition;
		const size_t valueAt = offsetof(fiftyoneDegreesString, value);
		for (uint32_t i = 0; i < headers->count; i++) {
			fiftyoneDegreesHeader *header = &headers->items[i];
			if (header->isDataSet &&
				strchr(header->name, '\x1F') != nullptr) {
				const size_t at = strings + header->headerId + valueAt;
				ASSERT_LT(at + header->nameLength, data.size());
				ASSERT_EQ(0, memcmp(
					data.data() + at,
					header->name,
					header->nameLength + 1)) << header->name;
				addUserAgentSegments(header, userAgent, at);
			}
		}
		fiftyoneDegreesDataSetHashRelease(dataSet);
		fiftyoneDegreesResourceManagerFree(&manager);
		ASSERT_FALSE(otherName.empty()) <<
			"No component has the User-Agent and another header.";

		// Each name follows the size of its string, at its unique id from
		// the start of the strings.
		userAgentAt = strings + userAgentId + valueAt;
		otherAt = strings + otherId + valueAt;
		ASSERT_LT(otherAt + otherName.size(), data.size());
		ASSERT_LT(userAgentAt + userAgentName.size(), data.size());
		ASSERT_EQ(0, memcmp(
			data.data() + userAgentAt,
			userAgentName.c_str(),
			userAgentName.size() + 1));
		ASSERT_EQ(0, memcmp(
			data.data() + otherAt,
			otherName.c_str(),
			otherName.size() + 1));
		for (char ch : userAgentName) {
			userAgentVariant += (char)(isupper((unsigned char)ch) ?
				tolower((unsigned char)ch) : toupper((unsigned char)ch));
		}
	}

	/**
	 * Expects a load of the bytes to fail with corrupt data, with an
	 * exception and with none, and to leave nothing allocated.
	 */
	static void expectCorruptData(std::vector<unsigned char> &bytes) {
		for (const bool withException : { true, false }) {
			fiftyoneDegreesResourceManager manager;
			FIFTYONE_DEGREES_EXCEPTION_CREATE;
			fiftyoneDegreesSetUpMemoryTracking();
			const fiftyoneDegreesStatusCode status = load(
				bytes,
				&manager,
				withException ? exception : nullptr);
			if (status == FIFTYONE_DEGREES_STATUS_SUCCESS) {
				fiftyoneDegreesResourceManagerFree(&manager);
			}
			EXPECT_EQ((size_t)0, fiftyoneDegreesUnsetMemoryTracking());
			EXPECT_EQ(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA, status) <<
				(withException ? "With" : "Without") << " an exception";
			if (withException) {
				EXPECT_EQ(
					FIFTYONE_DEGREES_STATUS_CORRUPT_DATA,
					exceptionStatusOr(
						exception,
						FIFTYONE_DEGREES_STATUS_CORRUPT_DATA));
			}
		}
	}
};

/**
 * Test that both the names of a header held in two cases find the one header,
 * and that every header of every component is that data set header.
 */
TEST_F(HashHeaderCaseTests, CaseVariant_EveryComponentHeaderFound) {
	std::vector<unsigned char> bytes = withName(otherAt, userAgentVariant);
	fiftyoneDegreesResourceManager manager;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	ASSERT_EQ(
		FIFTYONE_DEGREES_STATUS_SUCCESS,
		load(bytes, &manager, exception));
	fiftyoneDegreesDataSetHash *dataSet =
		fiftyoneDegreesDataSetHashGet(&manager);
	fiftyoneDegreesHeaders *headers = dataSet->b.b.uniqueHeaders;
	fiftyoneDegreesHeader *userAgent =
		fiftyoneDegreesHeadersGetHeaderFromUniqueId(headers, userAgentId);
	EXPECT_NE(nullptr, userAgent);
	EXPECT_EQ(
		userAgent,
		fiftyoneDegreesHeadersGetHeaderFromUniqueId(headers, otherId));
	EXPECT_EQ(
		userAgent,
		&headers->items[dataSet->b.uniqueUserAgentHeaderIndex]);
	for (uint32_t c = 0; c < dataSet->componentsList.count; c++) {
		fiftyoneDegreesComponent *component = (fiftyoneDegreesComponent*)
			dataSet->componentsList.items[c].data.ptr;
		fiftyoneDegreesHeaderPtrs *componentHeaders =
			dataSet->componentHeaders[c];
		// The component is packed, so the count is copied out before the
		// comparison, which takes its arguments by reference.
		const uint16_t keyValuesCount = component->keyValuesCount;
		EXPECT_EQ(keyValuesCount, componentHeaders->count);
		for (uint16_t k = 0;
			k < keyValuesCount && k < componentHeaders->count;
			k++) {
			const uint32_t key = pairAt(component, k).key;
			EXPECT_NE(nullptr, componentHeaders->items[k]) <<
				"Component " << c << " header " << k;
			EXPECT_EQ(
				fiftyoneDegreesHeadersGetHeaderFromUniqueId(headers, key),
				componentHeaders->items[k]) <<
				"Component " << c << " header " << k;
		}
	}
	fiftyoneDegreesDataSetHashRelease(dataSet);
	fiftyoneDegreesResourceManagerFree(&manager);
}

/**
 * Test that evidence for the User-Agent, by either of its names, with each
 * prefix, gives a value. Every property is loaded so that every component
 * looks for evidence, as a component reads each header in its list until one
 * has evidence.
 */
TEST_F(HashHeaderCaseTests, CaseVariant_Process) {
	std::vector<unsigned char> bytes = withName(otherAt, userAgentVariant);
	fiftyoneDegreesResourceManager manager;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	ASSERT_EQ(
		FIFTYONE_DEGREES_STATUS_SUCCESS,
		load(bytes, &manager, exception, nullptr));
	typedef std::pair<fiftyoneDegreesEvidencePrefix, std::string> Key;
	const std::vector<std::vector<Key>> sets = {
		{ Key(FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, userAgentName) },
		{ Key(FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, userAgentVariant) },
		{ Key(FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, userAgentName),
		  Key(FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, userAgentVariant) },
		{ Key(FIFTYONE_DEGREES_EVIDENCE_QUERY, userAgentVariant),
		  Key(FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, userAgentName) },
	};
	for (size_t s = 0; s < sets.size(); s++) {
		fiftyoneDegreesResultsHash *results =
			fiftyoneDegreesResultsHashCreate(&manager, 0, 0);
		ASSERT_NE(nullptr, results);
		fiftyoneDegreesEvidenceKeyValuePairArray *evidence =
			fiftyoneDegreesEvidenceCreate((uint32_t)sets[s].size());
		ASSERT_NE(nullptr, evidence);
		for (const Key &key : sets[s]) {
			fiftyoneDegreesEvidenceAddString(
				evidence,
				key.first,
				key.second.c_str(),
				chromeUserAgent);
		}
		FIFTYONE_DEGREES_EXCEPTION_CLEAR;
		fiftyoneDegreesResultsHashFromEvidence(results, evidence, exception);
		EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY) << "Evidence set " << s;
		char value[64] = "";
		char separator[] = ",";
		fiftyoneDegreesResultsHashGetValuesString(
			results,
			oneProperty,
			value,
			sizeof(value),
			separator,
			exception);
		EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY) << "Evidence set " << s;
		EXPECT_STRNE("", value) << "Evidence set " << s;
		fiftyoneDegreesEvidenceFree(evidence);
		fiftyoneDegreesResultsHashFree(results);
	}
	fiftyoneDegreesResourceManagerFree(&manager);
}

/**
 * Test that a header name the data set cannot use, which a component's key
 * still names, fails the load rather than leaving the component with a null
 * header.
 */
TEST_F(HashHeaderCaseTests, UnusableName_FailsToLoad) {
	std::vector<unsigned char> bytes = withName(otherAt, "");
	expectCorruptData(bytes);
}

/**
 * Test that data with no User-Agent header loads, and that a User-Agent given
 * as evidence or on its own is processed. The name is changed wherever it is,
 * including inside the names of headers made of several others, which would
 * otherwise add a header with the name.
 */
TEST_F(HashHeaderCaseTests, NoUserAgent_Process) {
	std::string renamed(userAgentName);
	renamed[0] = renamed[0] == 'Q' ? 'R' : 'Q';
	std::vector<unsigned char> bytes = withName(userAgentAt, renamed);
	for (size_t at : userAgentSegmentsAt) {
		memcpy(bytes.data() + at, renamed.c_str(), renamed.size());
	}
	fiftyoneDegreesResourceManager manager;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	ASSERT_EQ(
		FIFTYONE_DEGREES_STATUS_SUCCESS,
		load(bytes, &manager, exception));
	fiftyoneDegreesDataSetHash *dataSet =
		fiftyoneDegreesDataSetHashGet(&manager);
	EXPECT_GT(
		0,
		fiftyoneDegreesHeaderGetIndex(
			dataSet->b.b.uniqueHeaders,
			userAgentName.c_str(),
			userAgentName.size()));
	fiftyoneDegreesDataSetHashRelease(dataSet);
	fiftyoneDegreesResultsHash *results =
		fiftyoneDegreesResultsHashCreate(&manager, 0, 0);
	ASSERT_NE(nullptr, results);
	fiftyoneDegreesEvidenceKeyValuePairArray *evidence =
		fiftyoneDegreesEvidenceCreate(2);
	ASSERT_NE(nullptr, evidence);
	fiftyoneDegreesEvidenceAddString(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		userAgentName.c_str(),
		chromeUserAgent);
	fiftyoneDegreesEvidenceAddString(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_QUERY,
		userAgentName.c_str(),
		chromeUserAgent);
	FIFTYONE_DEGREES_EXCEPTION_CLEAR;
	fiftyoneDegreesResultsHashFromEvidence(results, evidence, exception);
	EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
	FIFTYONE_DEGREES_EXCEPTION_CLEAR;
	fiftyoneDegreesResultsHashFromUserAgent(
		results,
		chromeUserAgent,
		sizeof(chromeUserAgent) - 1,
		exception);
	EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
	fiftyoneDegreesEvidenceFree(evidence);
	fiftyoneDegreesResultsHashFree(results);
	fiftyoneDegreesResourceManagerFree(&manager);
}
