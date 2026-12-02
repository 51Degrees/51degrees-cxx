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
 * @file HashMetaDataTests.cpp
 * @brief Checks the metadata the Hash C functions give for every property,
 * value, component and profile of each data file found against the data
 * set's own records, and that the C++ metadata gives the same answers.
 *
 * Each text is read twice, into a buffer that holds it and into one too
 * small, so both the written and the allocated text are checked.
 */

#include <algorithm>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include "../Constants.hpp"
#include "../../common/Base.hpp"
#include "../../../src/dd/hash/EngineHash.hpp"
#include "../../../src/dd/hash/ComponentMetaDataBuilderHash.hpp"
#include "../../../src/dd/hash/ProfileMetaDataBuilderHash.hpp"
#include "../../../src/dd/hash/fiftyone.h"

using std::string;
using std::unique_ptr;
using std::vector;
namespace Hash = FiftyoneDegrees::DeviceDetection::Hash;
namespace Common = FiftyoneDegrees::Common;

using Properties = Common::Collection<string, Common::PropertyMetaData>;
using Values =
	Common::Collection<Common::ValueMetaDataKey, Common::ValueMetaData>;
using Components = Common::Collection<::byte, Common::ComponentMetaData>;
using Profiles = Common::Collection<uint32_t, Common::ProfileMetaData>;

/** Bytes that hold most texts, so the C functions write them in place. */
static const size_t hashMetaDataTextBytes = 1024;

/** Bytes too few for most texts, so the C functions allocate the text. */
static const size_t hashMetaDataShortBytes = 2;

/** Every value of a property with at most this many is checked. */
static const uint32_t hashMetaDataAllValues = 2000;

/** The values of a larger property checked, spread across them. */
static const uint32_t hashMetaDataSampledValues = 500;

/** The profiles checked, spread across them. */
static const uint32_t hashMetaDataSampledProfiles = 2000;

/**
 * The profiles whose values are each found by name, spread across them, as
 * well as every profile holding a value a search by name order misses.
 */
static const uint32_t hashMetaDataSampledProfileValues = 500;

/** A name no property or value has. */
static const char *hashMetaDataNoName = "NoSuchName51Degrees";

/**
 * A manager over every property of a data file, with the least memory so the
 * collections read the file, which the metadata shares and which is freed
 * with it.
 */
static std::shared_ptr<fiftyoneDegreesResourceManager> openHashMetaData(
	const string &path,
	const char *requiredProperties,
	uint32_t profileCacheCapacity = 0) {
	fiftyoneDegreesConfigHash config = fiftyoneDegreesHashLowMemoryConfig;
	if (profileCacheCapacity > 0) {
		config.profiles.capacity = profileCacheCapacity;
		config.profiles.concurrency = 1;
	}
	fiftyoneDegreesPropertiesRequired properties =
		fiftyoneDegreesPropertiesDefault;
	properties.string = requiredProperties;
	fiftyoneDegreesResourceManager *manager =
		new fiftyoneDegreesResourceManager();
	EXCEPTION_CREATE;
	const fiftyoneDegreesStatusCode status =
		fiftyoneDegreesHashInitManagerFromFile(
			manager,
			&config,
			&properties,
			path.c_str(),
			exception);
	if (status != FIFTYONE_DEGREES_STATUS_SUCCESS || EXCEPTION_FAILED) {
		delete manager;
		throw Common::StatusCodeException(status);
	}
	return std::shared_ptr<fiftyoneDegreesResourceManager>(
		manager,
		[](fiftyoneDegreesResourceManager *m) {
			fiftyoneDegreesResourceManagerFree(m);
			delete m;
		});
}

/** The data set of a manager for the length of a scope. */
class HashMetaDataDataSet {
public:
	explicit HashMetaDataDataSet(fiftyoneDegreesResourceManager *manager)
		: dataSet(fiftyoneDegreesDataSetHashGet(manager)) {}
	~HashMetaDataDataSet() {
		fiftyoneDegreesDataSetHashRelease(dataSet);
	}
	fiftyoneDegreesDataSetHash *dataSet;
};

/**
 * A text a C function gave, freed when it is not the buffer. The exception
 * must not be set when the text is not NULL.
 */
static string hashMetaDataTake(
	char *text,
	const char *buffer,
	fiftyoneDegreesException *exception) {
	EXPECT_TRUE(text == nullptr || EXCEPTION_OKAY);
	string result = text == nullptr ? string("<null>") : string(text);
	if (text != nullptr && text != buffer) {
		fiftyoneDegreesFree(text);
	}
	return result;
}

/** The string at the offset in the strings collection, as stored. */
static string hashMetaDataStored(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t offset) {
	EXCEPTION_CREATE;
	fiftyoneDegreesCollectionItem item;
	fiftyoneDegreesDataReset(&item.data);
	const fiftyoneDegreesString *value = fiftyoneDegreesStringGet(
		dataSet->strings,
		offset,
		&item,
		exception);
	EXCEPTION_THROW;
	string result = value == nullptr ? string() : string(&value->value);
	if (value != nullptr) {
		FIFTYONE_DEGREES_COLLECTION_RELEASE(dataSet->strings, &item);
	}
	return result;
}

/** A copy of the property at the index, as stored. */
static fiftyoneDegreesProperty hashMetaDataStoredProperty(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t index) {
	EXCEPTION_CREATE;
	fiftyoneDegreesCollectionItem item;
	fiftyoneDegreesDataReset(&item.data);
	const fiftyoneDegreesProperty *stored = fiftyoneDegreesPropertyGet(
		dataSet->properties,
		index,
		&item,
		exception);
	EXCEPTION_THROW;
	const fiftyoneDegreesProperty property = *stored;
	FIFTYONE_DEGREES_COLLECTION_RELEASE(dataSet->properties, &item);
	return property;
}

/** A copy of the value at the index, as stored. */
static fiftyoneDegreesValue hashMetaDataStoredValue(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t index) {
	EXCEPTION_CREATE;
	fiftyoneDegreesCollectionItem item;
	fiftyoneDegreesDataReset(&item.data);
	const fiftyoneDegreesValue *stored = fiftyoneDegreesValueGet(
		dataSet->values,
		index,
		&item,
		exception);
	EXCEPTION_THROW;
	const fiftyoneDegreesValue value = *stored;
	FIFTYONE_DEGREES_COLLECTION_RELEASE(dataSet->values, &item);
	return value;
}

/** A text of the property, read with a buffer of the length given. */
static string hashMetaDataPropertyText(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t index,
	fiftyoneDegreesPropertyText text,
	size_t length) {
	EXCEPTION_CREATE;
	vector<char> buffer(length);
	char *result = fiftyoneDegreesHashGetPropertyText(
		dataSet,
		index,
		text,
		buffer.data(),
		buffer.size(),
		exception);
	return hashMetaDataTake(result, buffer.data(), exception);
}

/** The name of a map of the property, read with a buffer of the length. */
static string hashMetaDataMapText(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t index,
	uint32_t mapIndex,
	size_t length) {
	EXCEPTION_CREATE;
	vector<char> buffer(length);
	char *result = fiftyoneDegreesHashGetPropertyMapText(
		dataSet,
		index,
		mapIndex,
		buffer.data(),
		buffer.size(),
		exception);
	return hashMetaDataTake(result, buffer.data(), exception);
}

/** The texts a value gives its method, in the order they were given. */
struct HashMetaDataValueTexts {
	vector<fiftyoneDegreesValueText> order;
	vector<string> texts;
};

/** Records a text of a value in the HashMetaDataValueTexts given. */
static void hashMetaDataAddText(
	void *state,
	fiftyoneDegreesValueText text,
	const char *value) {
	HashMetaDataValueTexts * const texts = (HashMetaDataValueTexts*)state;
	texts->order.push_back(text);
	texts->texts.push_back(value);
}

/** A text of the value, read with a buffer of the length given. */
static string hashMetaDataValueText(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t index,
	fiftyoneDegreesValueText text,
	size_t length) {
	EXCEPTION_CREATE;
	vector<char> buffer(length);
	char *result = fiftyoneDegreesHashGetValueText(
		dataSet,
		index,
		text,
		buffer.data(),
		buffer.size(),
		exception);
	return hashMetaDataTake(result, buffer.data(), exception);
}

/** The name of the component, read with a buffer of the length given. */
static string hashMetaDataComponentName(
	fiftyoneDegreesDataSetHash *dataSet,
	uint32_t index,
	size_t length) {
	EXCEPTION_CREATE;
	vector<char> buffer(length);
	char *result = fiftyoneDegreesHashGetComponentName(
		dataSet,
		index,
		buffer.data(),
		buffer.size(),
		exception);
	return hashMetaDataTake(result, buffer.data(), exception);
}

/** The default value text the C library writes for the property. */
static string hashMetaDataDefaultText(
	fiftyoneDegreesDataSetHash *dataSet,
	const fiftyoneDegreesProperty &property) {
	EXCEPTION_CREATE;
	vector<char> buffer(hashMetaDataTextBytes);
	// Hash data sets have no property types.
	char *result = fiftyoneDegreesValueGetDefaultText(
		dataSet->values,
		dataSet->strings,
		nullptr,
		&property,
		buffer.data(),
		buffer.size(),
		exception);
	return hashMetaDataTake(result, buffer.data(), exception);
}

class HashMetaDataTests : public Base {
protected:
	/** Runs the check on each data file found, or skips the test. */
	template <typename Check>
	void eachDataFile(Check check) {
		bool any = false;
		for (int i = 0; i < _HashFileNamesLength; i++) {
			const string path = GetFilePath(
				_dataFolderName,
				_HashFileNames[i]);
			if (path.empty()) {
				continue;
			}
			any = true;
			// The file is printed rather than added with SCOPED_TRACE, whose
			// memory the base class's memory check counts.
			printf("Checking %s\n", path.c_str());
			check(path);
		}
		if (any == false) {
			GTEST_SKIP() << "No Device Detection data file was found.";
		}
	}

	/** Checks every property's fields, texts and maps. */
	void checkProperties(const string &path) {
		const auto manager = openHashMetaData(path, nullptr);
		Hash::MetaDataHash metaData(manager);
		HashMetaDataDataSet scope(manager.get());
		fiftyoneDegreesDataSetHash *dataSet = scope.dataSet;
		unique_ptr<Properties> properties(metaData.getProperties());
		const uint32_t count = fiftyoneDegreesHashGetPropertyCount(dataSet);
		EXPECT_EQ(
			fiftyoneDegreesCollectionGetCount(dataSet->properties),
			count);
		EXPECT_EQ(count, properties->getSize());
		for (uint32_t i = 0; i < count; i++) {
			EXCEPTION_CREATE;
			const fiftyoneDegreesProperty stored =
				hashMetaDataStoredProperty(dataSet, i);
			const string name = hashMetaDataStored(
				dataSet,
				stored.nameOffset);

			uint8_t valueType = 0, componentId = 0, displayOrder = 0;
			bool isMandatory = false, isList = false, isObsolete = false;
			bool show = false, showValues = false, isAvailable = false;
			uint32_t mapCount = 0;
			int requiredIndex = -2;
			ASSERT_TRUE(fiftyoneDegreesHashGetProperty(
				dataSet,
				i,
				&valueType,
				&componentId,
				&displayOrder,
				&isMandatory,
				&isList,
				&isObsolete,
				&show,
				&showValues,
				&mapCount,
				&isAvailable,
				&requiredIndex,
				exception)) << name;
			ASSERT_TRUE(EXCEPTION_OKAY) << name;
			EXPECT_EQ(stored.valueType, valueType) << name;
			EXPECT_EQ(
				((fiftyoneDegreesComponent*)dataSet->componentsList.items[
					stored.componentIndex].data.ptr)->componentId,
				componentId) << name;
			EXPECT_EQ(stored.displayOrder, displayOrder) << name;
			EXPECT_EQ(stored.isMandatory != 0, isMandatory) << name;
			EXPECT_EQ(stored.isList != 0, isList) << name;
			EXPECT_EQ(stored.isObsolete != 0, isObsolete) << name;
			EXPECT_EQ(stored.show != 0, show) << name;
			EXPECT_EQ(stored.showValues != 0, showValues) << name;
			EXPECT_EQ(stored.mapCount, mapCount) << name;
			EXPECT_EQ(
				fiftyoneDegreesPropertiesGetPropertyIndexFromName(
					dataSet->b.b.available,
					name.c_str()) >= 0,
				isAvailable) << name;
			EXPECT_EQ(
				fiftyoneDegreesPropertiesGetRequiredPropertyIndexFromName(
					dataSet->b.b.available,
					name.c_str()),
				requiredIndex) << name;

			// The first property with the name is found by it.
			const int found = fiftyoneDegreesHashGetPropertyIndex(
				dataSet,
				name.c_str(),
				exception);
			EXPECT_TRUE(EXCEPTION_OKAY) << name;
			ASSERT_GE(found, 0) << name;
			EXPECT_LE((uint32_t)found, i) << name;
			EXPECT_EQ(name, hashMetaDataStored(
				dataSet,
				hashMetaDataStoredProperty(
					dataSet,
					(uint32_t)found).nameOffset)) << name;

			const string description =
				(int32_t)stored.descriptionOffset == -1
				? string()
				: hashMetaDataStored(dataSet, stored.descriptionOffset);
			const string category = (int32_t)stored.categoryOffset == -1
				? string()
				: hashMetaDataStored(dataSet, stored.categoryOffset);
			const string url = (int32_t)stored.urlOffset <= 0
				? string()
				: hashMetaDataStored(dataSet, stored.urlOffset);
			const string defaultValue =
				hashMetaDataDefaultText(dataSet, stored);
			for (size_t length : {
				hashMetaDataTextBytes,
				hashMetaDataShortBytes }) {
				EXPECT_EQ(name, hashMetaDataPropertyText(
					dataSet,
					i,
					FIFTYONE_DEGREES_PROPERTY_TEXT_NAME,
					length)) << name;
				EXPECT_EQ(description, hashMetaDataPropertyText(
					dataSet,
					i,
					FIFTYONE_DEGREES_PROPERTY_TEXT_DESCRIPTION,
					length)) << name;
				EXPECT_EQ(category, hashMetaDataPropertyText(
					dataSet,
					i,
					FIFTYONE_DEGREES_PROPERTY_TEXT_CATEGORY,
					length)) << name;
				EXPECT_EQ(url, hashMetaDataPropertyText(
					dataSet,
					i,
					FIFTYONE_DEGREES_PROPERTY_TEXT_URL,
					length)) << name;
				EXPECT_EQ(defaultValue, hashMetaDataPropertyText(
					dataSet,
					i,
					FIFTYONE_DEGREES_PROPERTY_TEXT_DEFAULT_VALUE,
					length)) << name;
			}

			vector<string> maps;
			for (uint32_t m = 0; m < stored.mapCount; m++) {
				const uint32_t offset =
					(uint32_t)fiftyoneDegreesCollectionGetInteger32(
						dataSet->maps,
						stored.firstMapIndex + m,
						exception);
				EXCEPTION_THROW;
				const string map = hashMetaDataStored(dataSet, offset);
				maps.push_back(map);
				EXPECT_EQ(map, hashMetaDataMapText(
					dataSet,
					i,
					m,
					hashMetaDataTextBytes)) << name;
				EXPECT_EQ(map, hashMetaDataMapText(
					dataSet,
					i,
					m,
					hashMetaDataShortBytes)) << name;
			}

			uint32_t firstValueIndex = 0, valueCount = 0;
			long defaultValueIndex = -2;
			ASSERT_TRUE(fiftyoneDegreesHashGetPropertyValueIndexes(
				dataSet,
				i,
				&firstValueIndex,
				&valueCount,
				&defaultValueIndex,
				exception)) << name;
			EXPECT_EQ(stored.firstValueIndex, firstValueIndex) << name;
			EXPECT_EQ(
				(int32_t)stored.firstValueIndex == -1
				? 0
				: stored.lastValueIndex - stored.firstValueIndex + 1,
				valueCount) << name;
			// Hash data sets have no property types.
			EXPECT_EQ(
				fiftyoneDegreesValueGetDefaultIndex(
					dataSet->values,
					dataSet->strings,
					nullptr,
					&stored,
					exception),
				defaultValueIndex) << name;

			// The C++ metadata gives the same answers.
			unique_ptr<Common::PropertyMetaData> property(
				properties->getByIndex(i));
			ASSERT_TRUE(property != nullptr) << name;
			EXPECT_EQ(name, property->getName());
			EXPECT_EQ(description, property->getDescription()) << name;
			EXPECT_EQ(category, property->getCategory()) << name;
			EXPECT_EQ(url, property->getUrl()) << name;
			EXPECT_EQ(defaultValue, property->getDefaultValue()) << name;
			EXPECT_EQ(isAvailable, property->getAvailable()) << name;
			EXPECT_EQ(componentId, property->getComponentId()) << name;
			EXPECT_EQ(maps, property->getDataFilesWherePresent()) << name;
			unique_ptr<Common::PropertyMetaData> byName(
				properties->getByKey(name));
			ASSERT_TRUE(byName != nullptr) << name;
			EXPECT_EQ(name, byName->getName());
		}
	}

	/** Checks the values of every property. */
	void checkValues(const string &path) {
		const auto manager = openHashMetaData(path, nullptr);
		Hash::MetaDataHash metaData(manager);
		HashMetaDataDataSet scope(manager.get());
		fiftyoneDegreesDataSetHash *dataSet = scope.dataSet;
		unique_ptr<Properties> properties(metaData.getProperties());
		const uint32_t count = fiftyoneDegreesHashGetPropertyCount(dataSet);
		for (uint32_t i = 0; i < count; i++) {
			EXCEPTION_CREATE;
			uint32_t first = 0, valueCount = 0;
			ASSERT_TRUE(fiftyoneDegreesHashGetPropertyValueIndexes(
				dataSet,
				i,
				&first,
				&valueCount,
				nullptr,
				exception));
			unique_ptr<Common::PropertyMetaData> property(
				properties->getByIndex(i));
			const string &name = property->getName();
			unique_ptr<Values> values(
				metaData.getValuesForProperty(property.get()));
			EXPECT_EQ(valueCount, values->getSize()) << name;
			const uint32_t step = valueCount <= hashMetaDataAllValues
				? 1
				: valueCount / hashMetaDataSampledValues;
			for (uint32_t v = 0; v < valueCount; v += step) {
				const uint32_t valueIndex = first + v;
				const fiftyoneDegreesValue stored =
					hashMetaDataStoredValue(dataSet, valueIndex);
				uint32_t propertyIndex = UINT32_MAX;
				HashMetaDataValueTexts texts;
				ASSERT_TRUE(fiftyoneDegreesHashGetValue(
					dataSet,
					valueIndex,
					&propertyIndex,
					&texts,
					hashMetaDataAddText,
					exception)) << name;
				EXPECT_EQ((uint32_t)stored.propertyIndex, propertyIndex);
				EXPECT_EQ(i, propertyIndex) << name;
				uint32_t indexOnly = UINT32_MAX;
				ASSERT_TRUE(fiftyoneDegreesHashGetValue(
					dataSet,
					valueIndex,
					&indexOnly,
					nullptr,
					nullptr,
					exception)) << name;
				EXPECT_EQ(i, indexOnly) << name;
				const string valueName = hashMetaDataStored(
					dataSet,
					(uint32_t)stored.nameOffset);
				const string description = stored.descriptionOffset <= 0
					? string()
					: hashMetaDataStored(
						dataSet,
						(uint32_t)stored.descriptionOffset);
				const string url = stored.urlOffsetOrWeight <= 0
					? string()
					: hashMetaDataStored(
						dataSet,
						(uint32_t)stored.urlOffsetOrWeight);
				// The three texts from one read are the texts read one by one.
				const vector<fiftyoneDegreesValueText> order = {
					FIFTYONE_DEGREES_VALUE_TEXT_NAME,
					FIFTYONE_DEGREES_VALUE_TEXT_DESCRIPTION,
					FIFTYONE_DEGREES_VALUE_TEXT_URL };
				EXPECT_EQ(order, texts.order) << name;
				EXPECT_EQ(
					vector<string>({ valueName, description, url }),
					texts.texts) << name;
				for (size_t length : {
					hashMetaDataTextBytes,
					hashMetaDataShortBytes }) {
					EXPECT_EQ(valueName, hashMetaDataValueText(
						dataSet,
						valueIndex,
						FIFTYONE_DEGREES_VALUE_TEXT_NAME,
						length)) << name;
					EXPECT_EQ(description, hashMetaDataValueText(
						dataSet,
						valueIndex,
						FIFTYONE_DEGREES_VALUE_TEXT_DESCRIPTION,
						length)) << name;
					EXPECT_EQ(url, hashMetaDataValueText(
						dataSet,
						valueIndex,
						FIFTYONE_DEGREES_VALUE_TEXT_URL,
						length)) << name;
				}
				EXPECT_EQ(
					(long)valueIndex,
					fiftyoneDegreesHashGetValueIndex(
						dataSet,
						i,
						valueName.c_str(),
						exception)) << name << " " << valueName;
				EXPECT_TRUE(EXCEPTION_OKAY) << name;

				// The C++ metadata gives the same answers.
				unique_ptr<Common::ValueMetaData> value(
					values->getByIndex(v));
				ASSERT_TRUE(value != nullptr) << name;
				EXPECT_EQ(name, value->getKey().getPropertyName());
				EXPECT_EQ(valueName, value->getName()) << name;
				EXPECT_EQ(description, value->getDescription()) << name;
				EXPECT_EQ(url, value->getUrl()) << name;
				unique_ptr<Common::ValueMetaData> byKey(
					values->getByKey(value->getKey()));
				ASSERT_TRUE(byKey != nullptr) << name << " " << valueName;
				EXPECT_EQ(valueName, byKey->getName()) << name;
			}
		}
	}

	/** Checks the components and the profiles. */
	void checkComponentsAndProfiles(const string &path) {
		const auto manager = openHashMetaData(path, nullptr);
		Hash::MetaDataHash metaData(manager);
		HashMetaDataDataSet scope(manager.get());
		fiftyoneDegreesDataSetHash *dataSet = scope.dataSet;
		unique_ptr<Components> components(metaData.getComponents());
		const uint32_t count = fiftyoneDegreesHashGetComponentCount(dataSet);
		EXPECT_EQ(dataSet->componentsList.count, count);
		EXPECT_EQ(count, components->getSize());
		for (uint32_t c = 0; c < count; c++) {
			EXCEPTION_CREATE;
			fiftyoneDegreesComponent *stored = (fiftyoneDegreesComponent*)
				dataSet->componentsList.items[c].data.ptr;
			uint8_t componentId = 0;
			uint32_t defaultProfileId = 0;
			ASSERT_TRUE(fiftyoneDegreesHashGetComponent(
				dataSet,
				c,
				&componentId,
				&defaultProfileId,
				exception));
			EXPECT_EQ(stored->componentId, componentId);
			EXPECT_EQ(
				fiftyoneDegreesComponentGetDefaultProfileId(
					dataSet->profiles,
					stored,
					exception),
				defaultProfileId);
			const string name = hashMetaDataStored(
				dataSet,
				(uint32_t)stored->nameOffset);
			EXPECT_EQ(name, hashMetaDataComponentName(
				dataSet,
				c,
				hashMetaDataTextBytes));
			EXPECT_EQ(name, hashMetaDataComponentName(
				dataSet,
				c,
				hashMetaDataShortBytes));
			unique_ptr<Common::ComponentMetaData> component(
				components->getByIndex(c));
			ASSERT_TRUE(component != nullptr) << name;
			EXPECT_EQ(componentId, component->getComponentId()) << name;
			EXPECT_EQ(name, component->getName());
			EXPECT_EQ(defaultProfileId, component->getDefaultProfileId());
			// The deprecated builder taking the component gives the same.
			unique_ptr<Common::ComponentMetaData> fromStored(
				Hash::ComponentMetaDataBuilderHash::build(dataSet, stored));
			ASSERT_TRUE(fromStored != nullptr) << name;
			EXPECT_EQ(componentId, fromStored->getComponentId()) << name;
			EXPECT_EQ(name, fromStored->getName());
			EXPECT_EQ(defaultProfileId, fromStored->getDefaultProfileId());
			unique_ptr<Common::ComponentMetaData> byKey(
				components->getByKey(componentId));
			ASSERT_TRUE(byKey != nullptr) << name;
			EXPECT_EQ(name, byKey->getName());
		}

		unique_ptr<Profiles> profiles(metaData.getProfiles());
		const uint32_t profileCount =
			fiftyoneDegreesHashGetProfileCount(dataSet);
		EXPECT_EQ(
			fiftyoneDegreesCollectionGetCount(dataSet->profileOffsets),
			profileCount);
		EXPECT_EQ(profileCount, profiles->getSize());
		const uint32_t step =
			profileCount / hashMetaDataSampledProfiles + 1;
		for (uint32_t p = 0; p < profileCount; p += step) {
			EXCEPTION_CREATE;
			fiftyoneDegreesCollectionItem item;
			fiftyoneDegreesDataReset(&item.data);
			const fiftyoneDegreesProfile *stored =
				fiftyoneDegreesProfileGetByIndex(
					dataSet->profileOffsets,
					dataSet->profiles,
					p,
					&item,
					exception);
			EXCEPTION_THROW;
			const uint32_t storedId = stored->profileId;
			const uint8_t storedComponentId =
				((fiftyoneDegreesComponent*)dataSet->componentsList.items[
					stored->componentIndex].data.ptr)->componentId;
			// The deprecated builder taking the profile gives the same.
			unique_ptr<Common::ProfileMetaData> fromStored(
				Hash::ProfileMetaDataBuilderHash::build(
					dataSet,
					(fiftyoneDegreesProfile*)stored));
			EXPECT_EQ(storedId, fromStored->getProfileId());
			EXPECT_EQ(storedComponentId, fromStored->getComponentId());
			FIFTYONE_DEGREES_COLLECTION_RELEASE(dataSet->profiles, &item);
			uint32_t profileId = 0;
			uint8_t componentId = 0;
			ASSERT_TRUE(fiftyoneDegreesHashGetProfile(
				dataSet,
				p,
				&profileId,
				&componentId,
				exception));
			EXPECT_EQ(storedId, profileId);
			EXPECT_EQ(storedComponentId, componentId);
			uint8_t byIdComponentId = 0;
			ASSERT_TRUE(fiftyoneDegreesHashGetProfileById(
				dataSet,
				profileId,
				&byIdComponentId,
				exception));
			EXPECT_EQ(storedComponentId, byIdComponentId);
			unique_ptr<Common::ProfileMetaData> profile(
				profiles->getByIndex(p));
			ASSERT_TRUE(profile != nullptr);
			EXPECT_EQ(profileId, profile->getProfileId());
			EXPECT_EQ(componentId, profile->getComponentId());
			unique_ptr<Common::ProfileMetaData> byKey(
				profiles->getByKey(profileId));
			ASSERT_TRUE(byKey != nullptr);
			EXPECT_EQ(componentId, byKey->getComponentId());
		}
	}

	/**
	 * Reads the value indexes the profile at the index holds, in the order
	 * the data file holds them.
	 */
	static void readProfileValueIndexes(
		fiftyoneDegreesDataSetHash *dataSet,
		uint32_t profileIndex,
		vector<uint32_t> &valueIndexes) {
		EXCEPTION_CREATE;
		fiftyoneDegreesCollectionItem item;
		fiftyoneDegreesDataReset(&item.data);
		const fiftyoneDegreesProfile *stored =
			fiftyoneDegreesProfileGetByIndex(
				dataSet->profileOffsets,
				dataSet->profiles,
				profileIndex,
				&item,
				exception);
		EXCEPTION_THROW;
		// The value indexes can start at any byte, so their bytes are copied.
		valueIndexes.resize(stored->valueCount);
		if (valueIndexes.empty() == false) {
			memcpy(
				valueIndexes.data(),
				stored + 1,
				valueIndexes.size() * sizeof(uint32_t));
		}
		FIFTYONE_DEGREES_COLLECTION_RELEASE(dataSet->profiles, &item);
	}

	/**
	 * Marks each value that a search of its property's values by name does
	 * not find at its own index. A search that relies on the byte order of
	 * the names can only miss in a property whose values are not in that
	 * order, so only those properties are searched.
	 * @return the number of values marked
	 */
	static uint32_t markValuesMissedByName(
		fiftyoneDegreesDataSetHash *dataSet,
		vector<bool> &missed) {
		uint32_t count = 0;
		const uint32_t properties =
			fiftyoneDegreesHashGetPropertyCount(dataSet);
		for (uint32_t i = 0; i < properties; i++) {
			EXCEPTION_CREATE;
			uint32_t first = 0, valueCount = 0;
			if (fiftyoneDegreesHashGetPropertyValueIndexes(
				dataSet,
				i,
				&first,
				&valueCount,
				nullptr,
				exception) == false) {
				EXCEPTION_THROW;
				continue;
			}
			vector<string> names;
			names.reserve(valueCount);
			bool ordered = true;
			for (uint32_t v = 0; v < valueCount; v++) {
				names.push_back(hashMetaDataStored(
					dataSet,
					(uint32_t)hashMetaDataStoredValue(
						dataSet,
						first + v).nameOffset));
				if (v > 0 &&
					strcmp(names[v - 1].c_str(), names[v].c_str()) > 0) {
					ordered = false;
				}
			}
			if (ordered) {
				continue;
			}
			for (uint32_t v = 0; v < valueCount; v++) {
				const long found = fiftyoneDegreesHashGetValueIndex(
					dataSet,
					i,
					names[v].c_str(),
					exception);
				EXCEPTION_THROW;
				if (found != (long)(first + v)) {
					missed[first + v] = true;
					count++;
				}
			}
		}
		return count;
	}

	/**
	 * Checks that each value a profile holds is found by its name among the
	 * profile's values. Every profile holding a value that a search by name
	 * order misses is checked, as are profiles spread across the rest, so
	 * the check is quick on any data file and covers the values a data file
	 * holds out of order. Each profile holding such a value is printed with
	 * whether its value indexes are in ascending order, because a profile can
	 * hold one property's values out of index order, and a value not found
	 * says whether the search by name order misses it.
	 */
	void checkProfileValuesByName(const string &path) {
		const auto manager = openHashMetaData(path, nullptr);
		Hash::MetaDataHash metaData(manager);
		HashMetaDataDataSet scope(manager.get());
		fiftyoneDegreesDataSetHash *dataSet = scope.dataSet;
		vector<bool> missed(
			fiftyoneDegreesCollectionGetCount(dataSet->values),
			false);
		const uint32_t missedCount = markValuesMissedByName(dataSet, missed);
		unique_ptr<Profiles> profiles(metaData.getProfiles());
		const uint32_t profileCount =
			fiftyoneDegreesHashGetProfileCount(dataSet);
		const uint32_t step =
			profileCount / hashMetaDataSampledProfileValues + 1;
		uint32_t checkedProfiles = 0, holdingMissed = 0, checkedValues = 0;
		for (uint32_t p = 0; p < profileCount; p++) {
			if (missedCount == 0 && p % step != 0) {
				continue;
			}
			vector<uint32_t> valueIndexes;
			readProfileValueIndexes(dataSet, p, valueIndexes);
			bool holds = false;
			for (const uint32_t valueIndex : valueIndexes) {
				holds = holds ||
					(valueIndex < missed.size() && missed[valueIndex]);
			}
			if (holds == false && p % step != 0) {
				continue;
			}
			checkedProfiles++;
			holdingMissed += holds ? 1 : 0;
			const bool ascending = std::is_sorted(
				valueIndexes.begin(),
				valueIndexes.end());
			unique_ptr<Common::ProfileMetaData> profile(
				profiles->getByIndex(p));
			ASSERT_TRUE(profile != nullptr);
			const uint32_t profileId = profile->getProfileId();
			if (holds) {
				printf("Profile %u holds a value a search by name order "
					"misses, and its %u value indexes are %sin ascending "
					"order\n",
					profileId,
					(uint32_t)valueIndexes.size(),
					ascending ? "" : "not ");
			}
			unique_ptr<Values> values(
				metaData.getValuesForProfile(profile.get()));
			const uint32_t valueCount = values->getSize();
			ASSERT_EQ((uint32_t)valueIndexes.size(), valueCount) << profileId;
			for (uint32_t v = 0; v < valueCount; v++) {
				unique_ptr<Common::ValueMetaData> value(values->getByIndex(v));
				ASSERT_TRUE(value != nullptr) << profileId;
				const string propertyName = value->getKey().getPropertyName();
				const uint32_t valueIndex = valueIndexes[v];
				const bool missedByName =
					valueIndex < missed.size() && missed[valueIndex];
				unique_ptr<Common::ValueMetaData> byKey(
					values->getByKey(value->getKey()));
				checkedValues++;
				EXPECT_TRUE(byKey != nullptr) << "Profile " << profileId <<
					" does not find its " << propertyName << " value '" <<
					value->getName() << "' at index " << valueIndex <<
					" by name. A search of the property's values by name " <<
					(missedByName ? "misses" : "finds") << " it, and the " <<
					"profile's value indexes are " <<
					(ascending ? "" : "not ") << "in ascending order.";
				if (byKey == nullptr) {
					continue;
				}
				EXPECT_EQ(propertyName, byKey->getKey().getPropertyName()) <<
					profileId;
				EXPECT_EQ(value->getName(), byKey->getName()) << profileId;
			}
		}
		printf("%u values a search by name order misses, %u profiles "
			"checked, %u of them holding such a value, %u values found\n",
			missedCount,
			checkedProfiles,
			holdingMissed,
			checkedValues);
		printf("%s: %u values checked\n", path.c_str(), checkedValues);
		EXPECT_GT(checkedProfiles, 0u);
	}
};

TEST_F(HashMetaDataTests, PropertiesOfEachDataFile) {
	eachDataFile([this](const string &path) { checkProperties(path); });
}

TEST_F(HashMetaDataTests, ValuesOfEachDataFile) {
	eachDataFile([this](const string &path) { checkValues(path); });
}

TEST_F(HashMetaDataTests, ComponentsAndProfilesOfEachDataFile) {
	eachDataFile([this](const string &path) {
		checkComponentsAndProfiles(path);
	});
}

/**
 * Each value a profile holds is found by its name among the profile's
 * values, including where the data file does not hold a property's values in
 * the byte order of their names, so every value checked that is missed fails.
 */
TEST_F(HashMetaDataTests, ProfileValuesByNameOfEachDataFile) {
	eachDataFile([this](const string &path) {
		checkProfileValuesByName(path);
	});
}

/**
 * Reading past the last property or map, or for a name the data file does
 * not have, gives no answer rather than one of another property.
 */
TEST_F(HashMetaDataTests, NoPropertyPastTheEnd) {
	eachDataFile([](const string &path) {
		const auto manager = openHashMetaData(path, nullptr);
		HashMetaDataDataSet scope(manager.get());
		fiftyoneDegreesDataSetHash *dataSet = scope.dataSet;
		const uint32_t count = fiftyoneDegreesHashGetPropertyCount(dataSet);
		{
			EXCEPTION_CREATE;
			EXPECT_FALSE(fiftyoneDegreesHashGetProperty(
				dataSet, count, nullptr, nullptr, nullptr, nullptr, nullptr,
				nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
				exception));
			EXPECT_FALSE(EXCEPTION_OKAY);
		}
		{
			EXCEPTION_CREATE;
			char buffer[8];
			EXPECT_EQ(nullptr, fiftyoneDegreesHashGetPropertyText(
				dataSet,
				count,
				FIFTYONE_DEGREES_PROPERTY_TEXT_NAME,
				buffer,
				sizeof(buffer),
				exception));
			EXPECT_FALSE(EXCEPTION_OKAY);
		}
		{
			EXCEPTION_CREATE;
			char buffer[8];
			EXPECT_EQ(nullptr, fiftyoneDegreesHashGetPropertyText(
				dataSet,
				0,
				(fiftyoneDegreesPropertyText)99,
				buffer,
				sizeof(buffer),
				exception));
			EXPECT_TRUE(EXCEPTION_CHECK(FIFTYONE_DEGREES_STATUS_INVALID_INPUT));
		}
		{
			EXCEPTION_CREATE;
			uint32_t mapCount = 0;
			ASSERT_TRUE(fiftyoneDegreesHashGetProperty(
				dataSet, 0, nullptr, nullptr, nullptr, nullptr, nullptr,
				nullptr, nullptr, nullptr, &mapCount, nullptr, nullptr,
				exception));
			char buffer[8];
			EXPECT_EQ(nullptr, fiftyoneDegreesHashGetPropertyMapText(
				dataSet,
				0,
				mapCount,
				buffer,
				sizeof(buffer),
				exception));
			EXPECT_TRUE(EXCEPTION_CHECK(
				FIFTYONE_DEGREES_STATUS_COLLECTION_INDEX_OUT_OF_RANGE));
		}
		{
			EXCEPTION_CREATE;
			EXPECT_EQ(-1, fiftyoneDegreesHashGetPropertyIndex(
				dataSet,
				hashMetaDataNoName,
				exception));
			EXPECT_TRUE(EXCEPTION_OKAY);
		}
	});
}

/**
 * Reading past the last value, or for a name the property does not have,
 * gives no answer rather than another value.
 */
TEST_F(HashMetaDataTests, NoValuePastTheEnd) {
	eachDataFile([](const string &path) {
		const auto manager = openHashMetaData(path, nullptr);
		HashMetaDataDataSet scope(manager.get());
		fiftyoneDegreesDataSetHash *dataSet = scope.dataSet;
		{
			EXCEPTION_CREATE;
			const int isMobile = fiftyoneDegreesHashGetPropertyIndex(
				dataSet,
				"IsMobile",
				exception);
			ASSERT_GE(isMobile, 0);
			EXPECT_EQ(-1, fiftyoneDegreesHashGetValueIndex(
				dataSet,
				(uint32_t)isMobile,
				hashMetaDataNoName,
				exception));
			EXPECT_TRUE(EXCEPTION_OKAY);
		}
		{
			EXCEPTION_CREATE;
			const uint32_t values =
				fiftyoneDegreesCollectionGetCount(dataSet->values);
			uint32_t propertyIndex = 0;
			HashMetaDataValueTexts texts;
			EXPECT_FALSE(fiftyoneDegreesHashGetValue(
				dataSet,
				values,
				&propertyIndex,
				&texts,
				hashMetaDataAddText,
				exception));
			EXPECT_FALSE(EXCEPTION_OKAY);
			EXPECT_TRUE(texts.texts.empty());
		}
	});
}

/**
 * Reading past the last component, or for a profile id the data file does
 * not have, gives no answer rather than another component or profile.
 */
TEST_F(HashMetaDataTests, NoComponentPastTheEnd) {
	eachDataFile([](const string &path) {
		const auto manager = openHashMetaData(path, nullptr);
		HashMetaDataDataSet scope(manager.get());
		fiftyoneDegreesDataSetHash *dataSet = scope.dataSet;
		{
			EXCEPTION_CREATE;
			const uint32_t components =
				fiftyoneDegreesHashGetComponentCount(dataSet);
			uint8_t componentId = 0;
			uint32_t defaultProfileId = 0;
			EXPECT_FALSE(fiftyoneDegreesHashGetComponent(
				dataSet,
				components,
				&componentId,
				&defaultProfileId,
				exception));
			EXPECT_TRUE(EXCEPTION_OKAY);
			char buffer[8];
			EXPECT_EQ(nullptr, fiftyoneDegreesHashGetComponentName(
				dataSet,
				components,
				buffer,
				sizeof(buffer),
				exception));
			EXPECT_TRUE(EXCEPTION_CHECK(
				FIFTYONE_DEGREES_STATUS_COLLECTION_INDEX_OUT_OF_RANGE));
		}
		{
			EXCEPTION_CREATE;
			uint8_t componentId = 0;
			// No profile has the id 0, which a device id gives for a
			// component with no profile.
			EXPECT_FALSE(fiftyoneDegreesHashGetProfileById(
				dataSet,
				0,
				&componentId,
				exception));
			EXPECT_FALSE(EXCEPTION_OKAY);
		}
	});
}

/**
 * A property's values have no value of a name the property does not have,
 * nor a value of another property, which the C++ collection read through a
 * null pointer for.
 */
TEST_F(HashMetaDataTests, ValueNotOfTheProperty) {
	eachDataFile([](const string &path) {
		const auto manager = openHashMetaData(path, nullptr);
		Hash::MetaDataHash metaData(manager);
		unique_ptr<Properties> properties(metaData.getProperties());
		unique_ptr<Common::PropertyMetaData> isMobile(
			properties->getByKey("IsMobile"));
		ASSERT_TRUE(isMobile != nullptr);
		unique_ptr<Common::PropertyMetaData> browser(
			properties->getByKey("BrowserName"));
		ASSERT_TRUE(browser != nullptr);
		unique_ptr<Values> isMobileValues(
			metaData.getValuesForProperty(isMobile.get()));
		unique_ptr<Values> browserValues(
			metaData.getValuesForProperty(browser.get()));
		ASSERT_GT(browserValues->getSize(), 0u);
		unique_ptr<Common::ValueMetaData> browserValue(
			browserValues->getByIndex(0));
		ASSERT_TRUE(browserValue != nullptr);

		unique_ptr<Common::ValueMetaData> none(isMobileValues->getByKey(
			Common::ValueMetaDataKey("IsMobile", hashMetaDataNoName)));
		EXPECT_TRUE(none == nullptr);
		unique_ptr<Common::ValueMetaData> other(isMobileValues->getByKey(
			browserValue->getKey()));
		EXPECT_TRUE(other == nullptr);
		unique_ptr<Common::ValueMetaData> unknown(isMobileValues->getByKey(
			Common::ValueMetaDataKey(hashMetaDataNoName, "True")));
		EXPECT_TRUE(unknown == nullptr);
		unique_ptr<Common::ValueMetaData> own(isMobileValues->getByKey(
			Common::ValueMetaDataKey("IsMobile", "True")));
		ASSERT_TRUE(own != nullptr);
		EXPECT_EQ("True", own->getName());
		unique_ptr<Common::ValueMetaData> mine(browserValues->getByKey(
			browserValue->getKey()));
		ASSERT_TRUE(mine != nullptr);
		EXPECT_EQ(browserValue->getName(), mine->getName());

		unique_ptr<Values> all(metaData.getValues());
		unique_ptr<Common::ValueMetaData> nowhere(all->getByKey(
			Common::ValueMetaDataKey("IsMobile", hashMetaDataNoName)));
		EXPECT_TRUE(nowhere == nullptr);
	});
}

/**
 * A data set created with some properties named gives those as available,
 * with their places among the names as their required property indexes, and
 * gives as available only the properties it holds.
 */
TEST_F(HashMetaDataTests, AvailableProperties) {
	eachDataFile([](const string &path) {
		const auto manager = openHashMetaData(path, "IsMobile,BrowserName");
		HashMetaDataDataSet scope(manager.get());
		fiftyoneDegreesDataSetHash *dataSet = scope.dataSet;
		uint32_t available = 0;
		const uint32_t count = fiftyoneDegreesHashGetPropertyCount(dataSet);
		for (uint32_t i = 0; i < count; i++) {
			EXCEPTION_CREATE;
			bool isAvailable = false;
			int requiredIndex = -2;
			ASSERT_TRUE(fiftyoneDegreesHashGetProperty(
				dataSet, i, nullptr, nullptr, nullptr, nullptr, nullptr,
				nullptr, nullptr, nullptr, nullptr, &isAvailable,
				&requiredIndex, exception));
			const string name = hashMetaDataPropertyText(
				dataSet,
				i,
				FIFTYONE_DEGREES_PROPERTY_TEXT_NAME,
				hashMetaDataTextBytes);
			EXPECT_EQ(
				fiftyoneDegreesPropertiesGetPropertyIndexFromName(
					dataSet->b.b.available,
					name.c_str()) >= 0,
				isAvailable) << name;
			if (name == "IsMobile") {
				EXPECT_TRUE(isAvailable);
				EXPECT_EQ(0, requiredIndex);
			}
			if (name == "BrowserName") {
				EXPECT_TRUE(isAvailable);
				EXPECT_EQ(1, requiredIndex);
			}
			if (isAvailable == false) {
				EXPECT_EQ(-1, requiredIndex) << name;
			}
			available += isAvailable ? 1 : 0;
		}
		EXPECT_EQ(dataSet->b.b.available->count, available);
		EXPECT_LT(available, count);
	});
}

/**
 * Each method that takes metadata throws invalid_argument for a null argument
 * rather than reading it.
 */
TEST_F(HashMetaDataTests, NullArgumentThrows) {
	eachDataFile([](const string &path) {
		const auto manager = openHashMetaData(path, nullptr);
		Hash::MetaDataHash metaData(manager);
		EXPECT_THROW(
			metaData.getValuesForProperty(nullptr),
			std::invalid_argument);
		EXPECT_THROW(
			metaData.getValuesForProfile(nullptr),
			std::invalid_argument);
		EXPECT_THROW(
			metaData.getComponentForProfile(nullptr),
			std::invalid_argument);
		EXPECT_THROW(
			metaData.getComponentForProperty(nullptr),
			std::invalid_argument);
		EXPECT_THROW(
			metaData.getDefaultProfileForComponent(nullptr),
			std::invalid_argument);
		EXPECT_THROW(
			metaData.getDefaultValueForProperty(nullptr),
			std::invalid_argument);
		EXPECT_THROW(
			metaData.getPropertiesForComponent(nullptr),
			std::invalid_argument);
		EXPECT_THROW(
			metaData.getEvidencePropertiesForProperty(nullptr),
			std::invalid_argument);
		EXPECT_THROW(
			metaData.getPropertyForValue(nullptr),
			std::invalid_argument);
	});
}

/**
 * Gets the profile at the index, or null when the collection gives null or
 * throws because it cannot load it.
 */
static Common::ProfileMetaData *getProfileOrNull(
	Profiles *profiles,
	uint32_t index) {
	try {
		return profiles->getByIndex(index);
	}
	catch (const Common::StatusCodeException &) {
		return nullptr;
	}
}

/**
 * A profile the full profiles cache cannot load is not given, and the
 * metadata throws invalid_argument when given null in its place. Once the
 * values collections are released, the same profile loads.
 */
TEST_F(HashMetaDataTests, ProfileFromAFullCache) {
	const uint32_t capacity = 4;
	eachDataFile([capacity](const string &path) {
		const auto manager = openHashMetaData(path, nullptr, capacity);
		Hash::MetaDataHash metaData(manager);
		unique_ptr<Profiles> profiles(metaData.getProfiles());
		ASSERT_GT(profiles->getSize(), capacity);
		vector<unique_ptr<Values>> held;
		uint32_t index = 0;
		for (; index < profiles->getSize(); index++) {
			unique_ptr<Common::ProfileMetaData> profile(
				getProfileOrNull(profiles.get(), index));
			if (profile == nullptr) {
				break;
			}
			held.emplace_back(metaData.getValuesForProfile(profile.get()));
		}
		EXPECT_EQ(capacity, index);
		unique_ptr<Common::ProfileMetaData> missing(
			getProfileOrNull(profiles.get(), index));
		ASSERT_TRUE(missing == nullptr);
		EXPECT_THROW(
			metaData.getValuesForProfile(missing.get()),
			std::invalid_argument);
		EXPECT_THROW(
			metaData.getComponentForProfile(missing.get()),
			std::invalid_argument);
		held.clear();
		unique_ptr<Common::ProfileMetaData> loaded(
			profiles->getByIndex(index));
		EXPECT_TRUE(loaded != nullptr);
	});
}

/**
 * The values of a profile that a full profiles cache cannot load are not
 * given, as the collection would have no profile to read. Getting them throws,
 * and they are given once the cache has room again.
 */
TEST_F(HashMetaDataTests, ValuesForProfileFromAFullCache) {
	const uint32_t capacity = 4;
	eachDataFile([capacity](const string &path) {
		const auto manager = openHashMetaData(path, nullptr, capacity);
		Hash::MetaDataHash metaData(manager);
		unique_ptr<Profiles> profiles(metaData.getProfiles());
		ASSERT_GT(profiles->getSize(), capacity);
		vector<unique_ptr<Common::ProfileMetaData>> loaded;
		for (uint32_t index = 0; index <= capacity; index++) {
			loaded.emplace_back(profiles->getByIndex(index));
			ASSERT_TRUE(loaded.back() != nullptr);
		}
		vector<unique_ptr<Values>> held;
		for (uint32_t index = 0; index < capacity; index++) {
			held.emplace_back(
				metaData.getValuesForProfile(loaded[index].get()));
		}
		EXPECT_THROW(
			unique_ptr<Values>(
				metaData.getValuesForProfile(loaded[capacity].get())),
			Common::StatusCodeException);
		held.clear();
		unique_ptr<Values> values(
			metaData.getValuesForProfile(loaded[capacity].get()));
		ASSERT_TRUE(values != nullptr);
		EXPECT_GT(values->getSize(), 0u);
	});
}
