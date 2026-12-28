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
 * @file IpiChangedDataTests.cpp
 * @brief Changes a copy of the data file, so that an index, a size or a
 * position in it is one no data file has, and checks that a load or a lookup
 * that uses it reports corrupt data. Also checks lookups that are given a
 * length, or no exception.
 */

#include "../common/pch.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "Constants.hpp"
#include "../common/Base.hpp"
#include "../../src/ipi/EngineIpi.hpp"
#include "../../src/ipi/ipi.h"

using namespace FiftyoneDegrees::Common;
using namespace FiftyoneDegrees::IpIntelligence;

/** The free ASN data file, which the data repository's script downloads. */
static const char changedDataFileName[] = "51Degrees-IPIV4AsnIpiV41.ipi";

static const char changedDataAddress[] = "8.8.8.8";

class IpiChangedDataTests : public Base {
protected:
	std::vector<byte> data;
	std::string path;
	fiftyoneDegreesResourceManager manager;
	bool loaded = false;

	void SetUp() override {
		Base::SetUp();
		const std::string found =
			GetFilePath(_dataFolderName, changedDataFileName);
		if (found.empty()) {
			GTEST_SKIP() << "The file '" << changedDataFileName <<
				"' was not found. Run data/get-data-files.sh or .ps1 to "
				"download it.";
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
		path = std::string("ipi-changed-data-") +
			::testing::UnitTest::GetInstance()->current_test_info()->name() +
			".ipi";
	}

	void TearDown() override {
		unload();
		if (path.empty() == false) {
			remove(path.c_str());
		}
		// Released here as the memory check in the base class would otherwise
		// count them as leaks.
		std::vector<byte>().swap(data);
		std::string().swap(path);
		Base::TearDown();
	}

	void unload() {
		if (loaded) {
			fiftyoneDegreesResourceManagerFree(&manager);
			loaded = false;
		}
	}

	/** The header at the start of the data. */
	fiftyoneDegreesDataSetIpiHeader& header() {
		return *(fiftyoneDegreesDataSetIpiHeader*)data.data();
	}

	/** The item of a collection, all of whose items are of one size. */
	template <typename T> T* item(
		const fiftyoneDegreesCollectionHeader &collection,
		const uint32_t index) {
		return (T*)(data.data() + collection.startPosition) + index;
	}

	/** Gives the information of each graph to the method. */
	template <typename F> void eachGraph(F method) {
		for (uint32_t i = 0; i < header().graphs.count; i++) {
			method(item<fiftyoneDegreesIpiCgInfo>(header().graphs, i));
		}
	}

	/** Loads the data as it is now from memory. */
	fiftyoneDegreesStatusCode loadMemory(
		fiftyoneDegreesException *exception) {
		unload();
		fiftyoneDegreesConfigIpi config = fiftyoneDegreesIpiInMemoryConfig;
		fiftyoneDegreesPropertiesRequired properties =
			fiftyoneDegreesPropertiesDefault;
		const fiftyoneDegreesStatusCode status =
			fiftyoneDegreesIpiInitManagerFromMemory(
				&manager,
				&config,
				&properties,
				data.data(),
				(fiftyoneDegreesFileOffset)data.size(),
				exception);
		loaded = status == FIFTYONE_DEGREES_STATUS_SUCCESS;
		return status;
	}

	/** Loads the data as it is now from a file. */
	fiftyoneDegreesStatusCode loadFile(
		fiftyoneDegreesConfigIpi config,
		fiftyoneDegreesException *exception,
		const char *required = nullptr) {
		unload();
		EXPECT_EQ(
			FIFTYONE_DEGREES_STATUS_SUCCESS,
			fiftyoneDegreesFileWrite(path.c_str(), data.data(), data.size()));
		fiftyoneDegreesPropertiesRequired properties =
			fiftyoneDegreesPropertiesDefault;
		properties.string = required;
		const fiftyoneDegreesStatusCode status =
			fiftyoneDegreesIpiInitManagerFromFile(
				&manager,
				&config,
				&properties,
				path.c_str(),
				exception);
		loaded = status == FIFTYONE_DEGREES_STATUS_SUCCESS;
		return status;
	}

	/** Expects every way of loading to give the status. */
	void expectLoads(const fiftyoneDegreesStatusCode expected) {
		{
			FIFTYONE_DEGREES_EXCEPTION_CREATE;
			EXPECT_EQ(expected, loadMemory(exception)) << "from memory";
		}
		for (const fiftyoneDegreesConfigIpi &config : {
			fiftyoneDegreesIpiLowMemoryConfig,
			fiftyoneDegreesIpiBalancedConfig,
			fiftyoneDegreesIpiHighPerformanceConfig }) {
			FIFTYONE_DEGREES_EXCEPTION_CREATE;
			EXPECT_EQ(expected, loadFile(config, exception)) << "from a file";
		}
		unload();
	}

	/** @return the status that a lookup and the reads after it give */
	fiftyoneDegreesStatusCode lookUp() {
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		fiftyoneDegreesResultsIpi * const results =
			fiftyoneDegreesResultsIpiCreate(&manager);
		fiftyoneDegreesResultsIpiFromIpAddressString(
			results,
			changedDataAddress,
			sizeof(changedDataAddress) - 1,
			exception);
		const int count = (int)((const fiftyoneDegreesDataSetIpi*)
			results->b.dataSet)->b.b.available->count;
		for (int i = 0; i < count && FIFTYONE_DEGREES_EXCEPTION_OKAY; i++) {
			fiftyoneDegreesResultsIpiGetValues(results, i, exception);
		}
		const fiftyoneDegreesStatusCode status = exception->status;
		fiftyoneDegreesResultsIpiFree(results);
		return status;
	}

	/** Expects a lookup with no exception to end, and to find no profile. */
	void expectNoProfile() {
		fiftyoneDegreesResultsIpi * const results =
			fiftyoneDegreesResultsIpiCreate(&manager);
		fiftyoneDegreesResultsIpiFromIpAddressString(
			results,
			changedDataAddress,
			sizeof(changedDataAddress) - 1,
			nullptr);
		fiftyoneDegreesResultsIpiGetValues(results, 0, nullptr);
		ASSERT_EQ(1u, results->count);
		EXPECT_EQ(UINT32_MAX, results->items[0].graphResult.rawOffset);
		fiftyoneDegreesResultsIpiFree(results);
	}

	/** Expects a load to work and a lookup to give the status. */
	void expectLookUps(const fiftyoneDegreesStatusCode expected) {
		{
			FIFTYONE_DEGREES_EXCEPTION_CREATE;
			ASSERT_EQ(
				FIFTYONE_DEGREES_STATUS_SUCCESS, loadMemory(exception));
			EXPECT_EQ(expected, lookUp()) << "from memory";
		}
		for (const fiftyoneDegreesConfigIpi &config : {
			fiftyoneDegreesIpiLowMemoryConfig,
			fiftyoneDegreesIpiBalancedConfig }) {
			FIFTYONE_DEGREES_EXCEPTION_CREATE;
			ASSERT_EQ(
				FIFTYONE_DEGREES_STATUS_SUCCESS, loadFile(config, exception));
			EXPECT_EQ(expected, lookUp()) << "from a file";
		}
	}
};

/** The data as it is loads, and gives values. */
TEST_F(IpiChangedDataTests, NoChange) {
	expectLoads(FIFTYONE_DEGREES_STATUS_SUCCESS);
	expectLookUps(FIFTYONE_DEGREES_STATUS_NOT_SET);
}

/** A property of a component the data doesn't have. */
TEST_F(IpiChangedDataTests, PropertyComponent) {
	*(byte*)item<fiftyoneDegreesProperty>(header().properties, 0) =
		(byte)header().components.count;
	expectLoads(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA);
}

/** Values with less room than a value takes. */
TEST_F(IpiChangedDataTests, ValueSize) {
	fiftyoneDegreesCollectionHeader * const values =
		(fiftyoneDegreesCollectionHeader*)&header().values;
	values->count *= 2;
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_CORRUPT_DATA,
		loadFile(
			fiftyoneDegreesIpiHighPerformanceConfig,
			exception,
			"AsnName"));
}

/** Two components with the same id, each with a property that is named. */
TEST_F(IpiChangedDataTests, ComponentIds) {
	fiftyoneDegreesCollectionHeader * const components =
		(fiftyoneDegreesCollectionHeader*)&header().components;
	ASSERT_EQ(1u, components->count);
	const std::vector<byte> component(
		data.begin() + (size_t)components->startPosition,
		data.begin() + (size_t)components->startPosition +
			components->length);
	const size_t start = data.size();
	data.insert(data.end(), component.begin(), component.end());
	data.insert(data.end(), component.begin(), component.end());
	fiftyoneDegreesCollectionHeader both;
	both.startPosition = start;
	both.count = 2;
	both.length = (uint32_t)(data.size() - start);
	memcpy((void*)&header().components, &both, sizeof(both));
	// The data has two properties, and is only loaded in part when some aren't
	// named, so a third is added with the name of another string.
	fiftyoneDegreesCollectionHeader * const properties =
		(fiftyoneDegreesCollectionHeader*)&header().properties;
	ASSERT_EQ(2u, properties->count);
	const size_t size = properties->length / properties->count;
	std::vector<byte> records(
		data.begin() + (size_t)properties->startPosition,
		data.begin() + (size_t)properties->startPosition +
			properties->length);
	records.resize(size * 3);
	memcpy(records.data() + size * 2, records.data() + size, size);
	records[size] = 1;
	*(uint32_t*)&((fiftyoneDegreesProperty*)
		(records.data() + size * 2))->nameOffset = header().copyrightOffset;
	fiftyoneDegreesCollectionHeader three;
	three.startPosition = data.size();
	three.count = 3;
	three.length = (uint32_t)records.size();
	data.insert(data.end(), records.begin(), records.end());
	memcpy((void*)&header().properties, &three, sizeof(three));
	std::string names;
	{
		FIFTYONE_DEGREES_EXCEPTION_CREATE;
		ASSERT_EQ(
			FIFTYONE_DEGREES_STATUS_SUCCESS,
			loadFile(fiftyoneDegreesIpiLowMemoryConfig, exception));
		fiftyoneDegreesDataSetIpi * const dataSet =
			fiftyoneDegreesDataSetIpiGet(&manager);
		const fiftyoneDegreesPropertiesAvailable * const available =
			dataSet->b.b.available;
		for (uint32_t i = 0; i < available->count; i++) {
			if (available->items[i].propertyIndex < 2) {
				names += (names.empty() ? "" : ",") + std::string(
					FIFTYONE_DEGREES_STRING(
						available->items[i].name.data.ptr));
			}
		}
		fiftyoneDegreesDataSetIpiRelease(dataSet);
	}
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_CORRUPT_DATA,
		loadFile(
			fiftyoneDegreesIpiHighPerformanceConfig,
			exception,
			names.c_str())) << names;
}

/** A node whose members start after its last bit. */
TEST_F(IpiChangedDataTests, NodeShift) {
	const std::vector<byte> original = data;
	for (const size_t member : {
		offsetof(fiftyoneDegreesIpiCgMemberNode, spanIndex),
		offsetof(fiftyoneDegreesIpiCgMemberNode, lowFlag),
		offsetof(fiftyoneDegreesIpiCgMemberNode, value) }) {
		data = original;
		eachGraph([member](fiftyoneDegreesIpiCgInfo *info) {
			fiftyoneDegreesIpiCgMember part;
			memcpy(&part, (byte*)&info->nodes + member, sizeof(part));
			part.shift = 64;
			memcpy((byte*)&info->nodes + member, &part, sizeof(part));
		});
		expectLoads(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA);
	}
}

/** Nodes with no bits, and with more than can be read. */
TEST_F(IpiChangedDataTests, NodeSize) {
	for (const uint16_t size : { 0, 65, UINT16_MAX }) {
		eachGraph([size](fiftyoneDegreesIpiCgInfo *info) {
			info->nodes.recordSize = size;
		});
		expectLoads(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA);
	}
}

/** Spans that start before the data does. */
TEST_F(IpiChangedDataTests, GraphStart) {
	eachGraph([](fiftyoneDegreesIpiCgInfo *info) {
		info->spans.startPosition = (fiftyoneDegreesFileOffsetUnsigned)-64;
	});
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA, loadMemory(exception));
}

/** Clusters too small for a span index. */
TEST_F(IpiChangedDataTests, ClusterSize) {
	eachGraph([](fiftyoneDegreesIpiCgInfo *info) {
		info->clusters.count = info->clusters.length / 8;
		info->clusters.length = info->clusters.count * 8;
	});
	expectLoads(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA);
}

/** A node that takes the span after the last one of its cluster. */
TEST_F(IpiChangedDataTests, ClusterSpan) {
	eachGraph([](fiftyoneDegreesIpiCgInfo *info) {
		const uint32_t spans =
			(info->clusters.length / info->clusters.count - 8) / 4;
		// Every record has a one in the next bit, so the index is the first
		// that isn't there.
		info->nodes.spanIndex.mask = ~(uint64_t)0;
		info->nodes.spanIndex.shift = 0;
		ASSERT_LT(spans, 256u);
	});
	expectLookUps(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA);
}

/** Spans with a limit of more bits than an address has. */
TEST_F(IpiChangedDataTests, SpanLength) {
	eachGraph([this](fiftyoneDegreesIpiCgInfo *info) {
		const size_t size = info->spans.length / info->spans.count;
		for (uint32_t i = 0; i < info->spans.count; i++) {
			// The lengths of the low and high limits, then the offset.
			byte * const span =
				data.data() + (size_t)info->spans.startPosition + i * size;
			memset(span, 0, size);
			span[0] = 1;
			span[1] = UINT8_MAX;
		}
	});
	expectLookUps(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA);
}

/** Nodes that all lead back to the first one. */
TEST_F(IpiChangedDataTests, NodeLoop) {
	eachGraph([](fiftyoneDegreesIpiCgInfo *info) {
		info->nodes.value.mask = 0;
	});
	expectLookUps(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA);
}

/** The same with no exception to set. */
TEST_F(IpiChangedDataTests, NodeLoopWithoutAnException) {
	eachGraph([](fiftyoneDegreesIpiCgInfo *info) {
		info->nodes.value.mask = 0;
	});
	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, loadMemory(nullptr));
	expectNoProfile();
}

/** Clusters that can't be found, with no exception to set. */
TEST_F(IpiChangedDataTests, ClusterStartWithoutAnException) {
	eachGraph([](fiftyoneDegreesIpiCgInfo *info) {
		info->graphIndex = UINT32_MAX;
	});
	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, loadMemory(nullptr));
	expectNoProfile();
}

/** No clusters at all, which loads, although every node needs one. */
TEST_F(IpiChangedDataTests, NoClusters) {
	eachGraph([](fiftyoneDegreesIpiCgInfo *info) {
		info->clusters.count = 0;
	});
	expectLookUps(FIFTYONE_DEGREES_STATUS_CORRUPT_DATA);
}

/** Leaves for groups that aren't there, with no exception to set. */
TEST_F(IpiChangedDataTests, GroupIndexWithoutAnException) {
	eachGraph([](fiftyoneDegreesIpiCgInfo *info) {
		info->profileCount = 0;
		info->profileGroupCount = 0;
	});
	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, loadMemory(nullptr));
	expectNoProfile();
}

/** Values whose text is after the end of the strings. */
TEST_F(IpiChangedDataTests, ValueText) {
	for (uint32_t i = 0; i < header().values.count; i++) {
		fiftyoneDegreesValue * const value =
			item<fiftyoneDegreesValue>(header().values, i);
		*(int32_t*)&value->nameOffset = INT32_MAX;
	}
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, loadMemory(exception));
	EXPECT_NE(FIFTYONE_DEGREES_STATUS_NOT_SET, lookUp());
}

/** Evidence that ends where its length says, with and without a null. */
TEST_F(IpiChangedDataTests, EvidenceLength) {
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, loadMemory(exception));
	const char key[] = "client-ip-51d";
	for (const size_t length : {
		sizeof(changedDataAddress) - 1, sizeof(changedDataAddress) }) {
		// Exactly as large as the length, so that reading more is seen.
		std::vector<char> address(
			changedDataAddress, changedDataAddress + length);
		address.shrink_to_fit();
		fiftyoneDegreesEvidenceKeyValuePairArray * const evidence =
			fiftyoneDegreesEvidenceCreate(1);
		fiftyoneDegreesKeyValuePair pair;
		pair.key = key;
		pair.keyLength = sizeof(key) - 1;
		pair.value = address.data();
		pair.valueLength = length;
		fiftyoneDegreesEvidenceAddPair(
			evidence, FIFTYONE_DEGREES_EVIDENCE_QUERY, pair);
		fiftyoneDegreesResultsIpi * const results =
			fiftyoneDegreesResultsIpiCreate(&manager);
		fiftyoneDegreesResultsIpiFromEvidence(results, evidence, exception);
		EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
		EXPECT_EQ(1u, results->count) << length;
		fiftyoneDegreesResultsIpiFree(results);
		fiftyoneDegreesEvidenceFree(evidence);
	}
}

/** An address that isn't there, or whose length is less than nothing. */
TEST_F(IpiChangedDataTests, AddressLength) {
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, loadMemory(exception));
	fiftyoneDegreesResultsIpi * const results =
		fiftyoneDegreesResultsIpiCreate(&manager);
	fiftyoneDegreesResultsIpiFromIpAddress(
		results,
		nullptr,
		FIFTYONE_DEGREES_IPV6_LENGTH,
		FIFTYONE_DEGREES_IP_TYPE_IPV6,
		exception);
	EXPECT_EQ(
		FIFTYONE_DEGREES_STATUS_INCORRECT_IP_ADDRESS_FORMAT,
		exception->status);
	EXPECT_EQ(0u, results->count);
	fiftyoneDegreesResultsIpiFree(results);

	ConfigIpi config;
	RequiredPropertiesConfig properties;
	EngineIpi engine(
		data.data(),
		(fiftyoneDegreesFileOffset)data.size(),
		&config,
		&properties);
	std::vector<unsigned char> address(1, 8);
	address.shrink_to_fit();
	const std::unique_ptr<FiftyoneDegrees::IpIntelligence::ResultsIpi> none(
		engine.process(address.data(), -1, FIFTYONE_DEGREES_IP_TYPE_IPV4));
	EXPECT_FALSE(none->getValueAsString(0).hasValue());
}

/** Text of a property's values with no separator. */
TEST_F(IpiChangedDataTests, NoSeparator) {
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	ASSERT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, loadMemory(exception));
	fiftyoneDegreesResultsIpi * const results =
		fiftyoneDegreesResultsIpiCreate(&manager);
	fiftyoneDegreesResultsIpiFromIpAddressString(
		results,
		changedDataAddress,
		sizeof(changedDataAddress) - 1,
		exception);
	char buffer[256];
	EXPECT_GT(
		fiftyoneDegreesResultsIpiGetValuesString(
			results, "AsnName", buffer, sizeof(buffer), nullptr, exception),
		0u);
	EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
	fiftyoneDegreesResultsIpiFree(results);
}

/** Values after the last one of a property and of a profile. */
TEST_F(IpiChangedDataTests, MetaDataIndex) {
	FIFTYONE_DEGREES_EXCEPTION_CREATE;
	(void)exception;
	ASSERT_EQ(
		FIFTYONE_DEGREES_STATUS_SUCCESS,
		fiftyoneDegreesFileWrite(path.c_str(), data.data(), data.size()));
	ConfigIpi config;
	config.setLowMemory();
	RequiredPropertiesConfig required;
	EngineIpi engine(path.c_str(), &config, &required);
	MetaData * const metaData = engine.getMetaData();
	const std::unique_ptr<Collection<uint32_t, ProfileMetaData>> profiles(
		metaData->getProfiles());
	// The first profile can have no values.
	std::unique_ptr<ProfileMetaData> profile;
	for (uint32_t i = 0; i < 100 && i < profiles->getSize(); i++) {
		profile.reset(profiles->getByIndex(i));
		const std::unique_ptr<Collection<ValueMetaDataKey, ValueMetaData>> any(
			metaData->getValuesForProfile(profile.get()));
		if (any->getSize() > 0) {
			break;
		}
	}
	const std::unique_ptr<Collection<ValueMetaDataKey, ValueMetaData>> values(
		metaData->getValuesForProfile(profile.get()));
	const std::unique_ptr<Collection<string, PropertyMetaData>> properties(
		metaData->getProperties());
	const std::unique_ptr<PropertyMetaData> property(
		properties->getByIndex(0));
	const std::unique_ptr<Collection<ValueMetaDataKey, ValueMetaData>>
		propertyValues(metaData->getValuesForProperty(property.get()));
	for (Collection<ValueMetaDataKey, ValueMetaData> * const collection : {
		values.get(), propertyValues.get() }) {
		ASSERT_GT(collection->getSize(), 0u);
		const std::unique_ptr<ValueMetaData> last(
			collection->getByIndex(collection->getSize() - 1));
		EXPECT_NE(nullptr, last);
		for (const uint32_t past : { 0u, 100000u, 100000000u }) {
			const std::unique_ptr<ValueMetaData> none(
				collection->getByIndex(collection->getSize() + past));
			EXPECT_EQ(nullptr, none) << past;
		}
	}
}
