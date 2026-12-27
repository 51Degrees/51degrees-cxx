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
 * @file HashOverrideLengthTests.cpp
 * @brief Overrides a property with values as long as a string can be and
 * longer, and writes the results as JSON. The longest value is written in
 * full, and with a longer one the results are those of the evidence without
 * it.
 */

#include "../../common/pch.h"
#include <string>
#include <vector>
#include "../Constants.hpp"
#include "../../common/Base.hpp"
#include "../../../src/dd/hash/hash.h"

/** Most characters a string holds, as its size counts the null too. */
static const size_t longestValue = 65534;

/** Bytes that hold the JSON of any results in these tests. */
static const size_t jsonBytes = 4 * 1024 * 1024;

class HashOverrideLengthTests : public Base {
protected:
	fiftyoneDegreesResourceManager manager;
	bool loaded = false;
	std::string property;

	void SetUp() override {
		Base::SetUp();
		std::string found;
		for (int i = _HashFileNamesLength - 1; i >= 0 && found.empty(); i--) {
			found = GetFilePath(_dataFolderName, _HashFileNames[i]);
		}
		ASSERT_FALSE(found.empty()) << "No data file was found.";
		fiftyoneDegreesConfigHash config = fiftyoneDegreesHashBalancedConfig;
		fiftyoneDegreesPropertiesRequired properties =
			fiftyoneDegreesPropertiesDefault;
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		ASSERT_EQ(
			FIFTYONE_DEGREES_STATUS_SUCCESS,
			fiftyoneDegreesHashInitManagerFromFile(
				&manager,
				&config,
				&properties,
				found.c_str(),
				exception));
		loaded = true;
		fiftyoneDegreesDataSetHash *dataSet =
			fiftyoneDegreesDataSetHashGet(&manager);
		if (dataSet->b.b.overridable != nullptr &&
			dataSet->b.b.overridable->count > 0) {
			property = FIFTYONE_DEGREES_STRING(
				dataSet->b.b.overridable->items[0].available->name.data.ptr);
		}
		fiftyoneDegreesDataSetHashRelease(dataSet);
		ASSERT_FALSE(property.empty()) <<
			"The data file has no property that evidence overrides.";
	}

	void TearDown() override {
		if (loaded) {
			fiftyoneDegreesResourceManagerFree(&manager);
		}
		std::string().swap(property);
		Base::TearDown();
	}

	/**
	 * Gets the JSON of the results for a User-Agent and the value of the
	 * property, or for the User-Agent alone when the value is null.
	 */
	std::string getJson(
		const fiftyoneDegreesEvidencePrefix prefix,
		const char *value) {
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		const std::string field = "51D_" + property;
		fiftyoneDegreesEvidenceKeyValuePairArray *evidence =
			fiftyoneDegreesEvidenceCreate(2);
		fiftyoneDegreesEvidenceAddString(
			evidence,
			FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
			"User-Agent",
			"Mozilla/5.0 (iPhone; CPU iPhone OS 17_0 like Mac OS X)");
		if (value != nullptr) {
			fiftyoneDegreesEvidenceAddString(
				evidence,
				prefix,
				field.c_str(),
				value);
		}
		fiftyoneDegreesResultsHash *results =
			fiftyoneDegreesResultsHashCreate(&manager, 0, 1);
		fiftyoneDegreesResultsHashFromEvidence(results, evidence, exception);
		EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
		std::vector<char> buffer(jsonBytes);
		const size_t written = fiftyoneDegreesResultsHashGetValuesJson(
			results,
			buffer.data(),
			buffer.size(),
			exception);
		EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
		EXPECT_LT(written, buffer.size());
		const std::string json(buffer.data());
		EXPECT_EQ(json.size() + 1, written);
		fiftyoneDegreesResultsHashFree(results);
		fiftyoneDegreesEvidenceFree(evidence);
		return json;
	}
};

/**
 * Test values up to the longest a string holds, which are written in full.
 */
TEST_F(HashOverrideLengthTests, UpToTheLongest_IsWritten) {
	for (const fiftyoneDegreesEvidencePrefix prefix : {
		FIFTYONE_DEGREES_EVIDENCE_QUERY,
		FIFTYONE_DEGREES_EVIDENCE_COOKIE }) {
		for (const size_t length : { (size_t)1, (size_t)100, longestValue }) {
			const std::string value(length, 'A');
			const std::string json = getJson(prefix, value.c_str());
			EXPECT_NE(
				std::string::npos,
				json.find("\"" + property + "\":\"" + value + "\"")) <<
				length << " characters";
		}
	}
}

/**
 * Test values longer than a string holds, which change nothing.
 */
TEST_F(HashOverrideLengthTests, LongerThanTheLongest_IsNotUsed) {
	for (const fiftyoneDegreesEvidencePrefix prefix : {
		FIFTYONE_DEGREES_EVIDENCE_QUERY,
		FIFTYONE_DEGREES_EVIDENCE_COOKIE }) {
		const std::string without = getJson(prefix, nullptr);
		for (const size_t length : {
			longestValue + 1,
			longestValue + 2,
			longestValue + 7,
			2 * longestValue + 3 }) {
			const std::string value(length, 'A');
			EXPECT_TRUE(getJson(prefix, value.c_str()) == without) <<
				length << " characters";
		}
	}
}
