/* *********************************************************************
 * This Original Work is copyright of 51 Degrees Mobile Experts Limited.
 * Copyright 2026 51 Degrees Mobile Experts Limited, Davidson House,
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
 * @file HashChangedDataTests.cpp
 * @brief Changes a copy of the data file in memory, so that an index, a size or
 * a length in it is one no data file has, and checks that a load or a
 * detection that uses it reports corrupt data.
 */

#include "../../common/pch.h"
#include <cstdio>
#include <string>
#include <vector>
#include "../Constants.hpp"
#include "../../common/Allocator.hpp"
#include "../../common/Base.hpp"
#include "../../../src/dd/hash/hash.h"

/** The values getHighEntropyValues gives for a phone, in base 64. */
static const char evidenceLengthGhev[] =
	"eyJicmFuZHMiOlt7ImJyYW5kIjoiQ2hyb21pdW0iLCJ2ZXJzaW9uIjoiMTI0In1dLCJt"
	"b2JpbGUiOnRydWUsIm1vZGVsIjoiUGl4ZWwgOCIsInBsYXRmb3JtIjoiQW5kcm9pZCIs"
	"InBsYXRmb3JtVmVyc2lvbiI6IjE0LjAuMCJ9";

/** The same phone as a structured User-Agent. */
static const char evidenceLengthSua[] =
	"{\"browsers\":[{\"brand\":\"Chromium\",\"version\":[\"124\",\"0\"]}],"
	"\"platform\":{\"brand\":\"Android\",\"version\":[\"14\",\"0\"]},"
	"\"mobile\":1,\"model\":\"Pixel 8\"}";

/** More components than any data file has. */
static const byte noComponent = 200;

static const char changedDataUserAgent[] =
	"Mozilla/5.0 (iPhone; CPU iPhone OS 17_0 like Mac OS X) "
	"AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Mobile/15E148 "
	"Safari/604.1";

class HashChangedDataTests : public Base {
protected:
	std::vector<byte> data;
	std::string path;
	fiftyoneDegreesResourceManager manager;
	bool loaded = false;

	void SetUp() override {
		Base::SetUp();
		// The free Lite file is used, as it is small enough to copy for each
		// test.
		const std::string found =
			GetFilePath(_dataFolderName, "51Degrees-LiteV4.1.hash");
		if (found.empty()) {
			GTEST_SKIP() << "The Lite Hash data file was not found.";
		}
		FILE *file = nullptr;
		fiftyoneDegreesFileOpen(found.c_str(), &file);
		ASSERT_NE(nullptr, file) << "Could not open '" << found << "'.";
		fseek(file, 0, SEEK_END);
		data.resize((size_t)ftell(file));
		rewind(file);
		const size_t bytes = fread(data.data(), 1, data.size(), file);
		fclose(file);
		ASSERT_EQ(data.size(), bytes) << "Could not read '" << found << "'.";
		path = std::string("hash-changed-data-") +
			::testing::UnitTest::GetInstance()->current_test_info()->name() +
			".hash";
	}

	void TearDown() override {
		if (loaded) {
			fiftyoneDegreesResourceManagerFree(&manager);
		}
		if (path.empty() == false) {
			remove(path.c_str());
		}
		// Released here as the memory check in the base class would otherwise
		// count them as leaks.
		std::vector<byte>().swap(data);
		std::string().swap(path);
		Base::TearDown();
	}

	/** The header at the start of the data. */
	fiftyoneDegreesDataSetHashHeader& header() {
		return *(fiftyoneDegreesDataSetHashHeader*)data.data();
	}

	/** The item of a collection, all of whose items are of one size. */
	template <typename T> T* item(
		const fiftyoneDegreesCollectionHeader &collection,
		const uint32_t index) {
		return (T*)(data.data() + collection.startPosition) + index;
	}

	/** Loads the data as it is now from memory. */
	fiftyoneDegreesStatusCode loadMemory(
		fiftyoneDegreesException *exception) {
		fiftyoneDegreesConfigHash config = fiftyoneDegreesHashInMemoryConfig;
		config.usePerformanceGraph = true;
		config.usePredictiveGraph = true;
		fiftyoneDegreesPropertiesRequired properties =
			fiftyoneDegreesPropertiesDefault;
		const fiftyoneDegreesStatusCode status =
			fiftyoneDegreesHashInitManagerFromMemory(
				&manager,
				&config,
				&properties,
				data.data(),
				(long)data.size(),
				exception);
		loaded = status == FIFTYONE_DEGREES_STATUS_SUCCESS;
		return status;
	}

	/** Loads the data as it is now from a file. */
	fiftyoneDegreesStatusCode loadFile(
		fiftyoneDegreesConfigHash config,
		fiftyoneDegreesException *exception,
		const char *required = nullptr) {
		if (loaded) {
			fiftyoneDegreesResourceManagerFree(&manager);
			loaded = false;
		}
		EXPECT_EQ(
			FIFTYONE_DEGREES_STATUS_SUCCESS,
			fiftyoneDegreesFileWrite(path.c_str(), data.data(), data.size()));
		fiftyoneDegreesPropertiesRequired properties =
			fiftyoneDegreesPropertiesDefault;
		properties.string = required;
		const fiftyoneDegreesStatusCode status =
			fiftyoneDegreesHashInitManagerFromFile(
				&manager,
				&config,
				&properties,
				path.c_str(),
				exception);
		loaded = status == FIFTYONE_DEGREES_STATUS_SUCCESS;
		return status;
	}

	/** Gives each node that a graph starts at to the method. */
	template <typename F> void eachRoot(F method) {
		for (uint32_t i = 0; i < header().rootNodes.count; i++) {
			const fiftyoneDegreesHashRootNodes roots =
				*item<fiftyoneDegreesHashRootNodes>(header().rootNodes, i);
			for (const uint32_t offset : {
				roots.performanceNodeOffset, roots.predictiveNodeOffset }) {
				method((fiftyoneDegreesGraphNode*)
					(data.data() + header().nodes.startPosition + offset));
			}
		}
	}

	/** @return the status that a detection gives */
	fiftyoneDegreesStatusCode detect() {
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		fiftyoneDegreesResultsHash * const results =
			fiftyoneDegreesResultsHashCreate(&manager, 0, 0);
		fiftyoneDegreesResultsHashFromUserAgent(
			results,
			changedDataUserAgent,
			sizeof(changedDataUserAgent) - 1,
			exception);
		if (FIFTYONE_DEGREES_EXCEPTION_OKAY) {
			char deviceId[256];
			fiftyoneDegreesHashGetDeviceIdFromResults(
				results, deviceId, sizeof(deviceId), exception);
		}
		const fiftyoneDegreesStatusCode status = exception->status;
		fiftyoneDegreesResultsHashFree(results);
		return status;
	}
};

/** The data as it is in the file loads and gives no error. */
TEST_F(HashChangedDataTests, NoChange) {
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, loadMemory(exception));
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_NOT_SET, detect());
	ASSERT_EQ(
		FIFTYONE_DEGREES_STATUS_SUCCESS,
		loadFile(fiftyoneDegreesHashLowMemoryConfig, exception));
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_NOT_SET, detect());
}

/** Each property has a component that isn't in the data. */
TEST_F(HashChangedDataTests, PropertyComponent) {
	for (uint32_t i = 0; i < header().properties.count; i++) {
		const_cast<byte&>(item<fiftyoneDegreesProperty>(
			header().properties, i)->componentIndex) = noComponent;
	}
	{
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		EXPECT_EQ(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA, loadMemory(exception));
	}
	// The status shows it whether or not there is an exception to show it.
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA, loadMemory(nullptr));
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_CORRUPT_DATA,
		loadFile(fiftyoneDegreesHashLowMemoryConfig, exception));
}

/** A profile has a component that isn't in the data. */
TEST_F(HashChangedDataTests, ProfileComponent) {
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, loadMemory(exception));
	fiftyoneDegreesProfile * const profile = (fiftyoneDegreesProfile*)
		(data.data() + header().profiles.startPosition);
	const std::string deviceId = std::to_string(profile->profileId);
	const auto fromDeviceId = [&](uint32_t *count) {
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		fiftyoneDegreesResultsHash * const results =
			fiftyoneDegreesResultsHashCreate(&manager, 0, 0);
		fiftyoneDegreesResultsHashFromDeviceId(
			results, deviceId.c_str(), deviceId.size(), exception);
		*count = results->count;
		const fiftyoneDegreesStatusCode status = exception->status;
		fiftyoneDegreesResultsHashFree(results);
		return status;
	};
	uint32_t count;
	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_NOT_SET, fromDeviceId(&count));
	ASSERT_EQ(1U, count) << "The first profile wasn't found by its id.";
	const_cast<byte&>(profile->componentIndex) = noComponent;
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA, fromDeviceId(&count));
	EXPECT_EQ(0U, count) << "A result was added for the profile.";
}

/** The first node of each graph hashes more characters than any node can. */
TEST_F(HashChangedDataTests, NodeLength) {
	for (const int length : { 129, 255 }) {
		eachRoot([length](fiftyoneDegreesGraphNode *node) {
			node->length = (byte)length;
		});
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		ASSERT_EQ(
			FIFTYONE_DEGREES_STATUS_SUCCESS,
			loadFile(fiftyoneDegreesHashLowMemoryConfig, exception));
		EXPECT_EQ(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA, detect()) << length;
	}
}

/** The size of the first node of each graph doesn't fit in 32 bits. */
TEST_F(HashChangedDataTests, NodeSize) {
	eachRoot([](fiftyoneDegreesGraphNode *node) {
		node->hashesCount = 0x20000001;
		node->modulo = 0;
	});
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	ASSERT_EQ(
		FIFTYONE_DEGREES_STATUS_SUCCESS,
		loadFile(fiftyoneDegreesHashLowMemoryConfig, exception));
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA, detect());
}

/**
 * The records of the values are smaller than a value. They are read as the data
 * loads when only what the required properties read is held.
 */
TEST_F(HashChangedDataTests, ValueSize) {
	const_cast<uint32_t&>(header().values.length) = header().values.count;
	for (fiftyoneDegreesConfigHash config : {
		fiftyoneDegreesHashDefaultConfig,
		fiftyoneDegreesHashBalancedConfig }) {
		config.loadRequiredPropertiesOnly = true;
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		EXPECT_EQ(
			FIFTYONE_DEGREES_STATUS_CORRUPT_DATA,
			loadFile(config, exception, "IsMobile"));
	}
}

/** Evidence whose key and value end where their lengths say, with no null. */
TEST_F(HashChangedDataTests, EvidenceLength) {
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, loadMemory(exception));
	const std::string profileId = std::to_string(((fiftyoneDegreesProfile*)
		(data.data() + header().profiles.startPosition))->profileId);
	const std::pair<std::string, std::string> items[] = {
		{ "51D_deviceId", profileId },
		{ "51D_ProfileIds", profileId },
		{ "ProfileIds", profileId },
		{ "51D_GetHighEntropyValues", evidenceLengthGhev },
		{ "51D_StructuredUserAgent", evidenceLengthSua } };

	// The ids of what is found, with the text given after the length of both.
	const auto detected = [&](
		const std::string &key,
		const std::string &value,
		const std::string &after) {
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		const std::string keyAfter = key + after, valueAfter = value + after;
		std::vector<char> keyText(keyAfter.begin(), keyAfter.end());
		std::vector<char> text(valueAfter.begin(), valueAfter.end());
		keyText.shrink_to_fit();
		text.shrink_to_fit();
		fiftyoneDegreesEvidenceKeyValuePairArray * const evidence =
			fiftyoneDegreesEvidenceCreate(1);
		fiftyoneDegreesKeyValuePair pair;
		pair.key = keyText.data();
		pair.keyLength = key.size();
		pair.value = text.data();
		pair.valueLength = value.size();
		fiftyoneDegreesEvidenceAddPair(
			evidence, FIFTYONE_DEGREES_EVIDENCE_QUERY, pair);
		fiftyoneDegreesResultsHash * const results =
			fiftyoneDegreesResultsHashCreate(&manager, 10, 10);
		fiftyoneDegreesResultsHashFromEvidence(results, evidence, exception);
		EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY) << key;
		char deviceId[256] = "";
		fiftyoneDegreesHashGetDeviceIdFromResults(
			results, deviceId, sizeof(deviceId), exception);
		fiftyoneDegreesResultsHashFree(results);
		fiftyoneDegreesEvidenceFree(evidence);
		return std::string(deviceId);
	};
	const std::string null(1, '\0');
	const std::string nothing = detected("other", "x", null);
	for (const auto &item : items) {
		const std::string expected = detected(item.first, item.second, null);
		EXPECT_NE(nothing, expected) << item.first << " wasn't used.";
		EXPECT_EQ(expected, detected(item.first, item.second, "")) <<
			item.first;
		EXPECT_EQ(expected, detected(item.first, item.second, "9")) <<
			item.first;
		// The text ends at a null inside the length.
		EXPECT_EQ(expected, detected(
			item.first, item.second + null + "9", null)) << item.first;
		// No text.
		EXPECT_EQ(nothing, detected(item.first, "", "9")) << item.first;
	}
}

/** The device id is read up to the length given. */
TEST_F(HashChangedDataTests, DeviceIdLength) {
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, loadMemory(exception));
	const std::string id = std::to_string(((fiftyoneDegreesProfile*)
		(data.data() + header().profiles.startPosition))->profileId);
	// Exactly as large as the length, with more digits after it, and with
	// another part after it.
	for (const std::string after : { "", "99999", "-0" }) {
		const std::string whole = id + after;
		std::vector<char> text(whole.begin(), whole.end());
		text.shrink_to_fit();
		fiftyoneDegreesResultsHash * const results =
			fiftyoneDegreesResultsHashCreate(&manager, 0, 0);
		EXPECT_EQ(1, fiftyoneDegreesResultsHashFromDeviceId(
			results, text.data(), id.size(), exception)) << after;
		EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
		EXPECT_EQ(0, fiftyoneDegreesResultsHashFromDeviceId(
			results, text.data(), 0, exception)) << after;
		EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
		fiftyoneDegreesResultsHashFree(results);
	}
}

/** Memory runs out at each allocation that special evidence makes. */
TEST_F(HashChangedDataTests, EvidenceWithoutMemory) {
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, loadMemory(exception));
	const std::pair<const char*, const char*> items[] = {
		{ "51D_GetHighEntropyValues", evidenceLengthGhev },
		{ "51D_StructuredUserAgent", evidenceLengthSua } };
	for (const auto &item : items) {
		int allocations = 0;
		for (bool worked = false; worked == false; allocations++) {
			ASSERT_GT(100, allocations) << item.first;
			FIFTYONE_DEGREES_EXCEPTION_CREATE;
			// There is room for one pair, so the headers need another array.
			fiftyoneDegreesEvidenceKeyValuePairArray * const evidence =
				fiftyoneDegreesEvidenceCreate(1);
			fiftyoneDegreesEvidenceAddString(
				evidence,
				FIFTYONE_DEGREES_EVIDENCE_QUERY,
				item.first,
				item.second);
			fiftyoneDegreesResultsHash * const results =
				fiftyoneDegreesResultsHashCreate(&manager, 0, 0);
			{
				const LimitedAllocator limited(allocations);
				fiftyoneDegreesResultsHashFromEvidence(
					results, evidence, exception);
			}
			worked = FIFTYONE_DEGREES_EXCEPTION_OKAY;
			if (worked == false) {
				EXPECT_EQ(
					FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY,
					exception->status) << item.first << " " << allocations;
			}
			fiftyoneDegreesResultsHashFree(results);
			fiftyoneDegreesEvidenceFree(evidence);
		}
		// One for the copy of the value, and at least one for the headers.
		EXPECT_LT(2, allocations) << item.first;
	}
}
