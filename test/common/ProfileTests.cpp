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

#include "../../src/common/fiftyone.h"
#include "../../src/common/string.h"
#include "../../src/common/profile.h"
#include "../../src/common/value.h"

#include "Base.hpp"
#include "limits.h"
#include "StringCollection.hpp"
#include "FixedSizeCollection.hpp"
#include "VariableSizeCollection.hpp"
#include "ShiftedCollection.hpp"
#include <algorithm>

constexpr int N_PROPERTIES = 15;

//in fact because each our profile has a fixed size and has a fixed number of properties - we can construct
//a fixed width element collection - in the generic case this would not be possible, for some profiles
//may miss values - so the arrays of valueIndices would be of variadic length
#pragma pack(push, 1)
typedef struct {
    fiftyoneDegreesProfile profile;
    uint32_t valueIndices[N_PROPERTIES];
} ProfileContainer;
#pragma pack(pop)

class ProfileTests : public Base {
public:
    ProfileTests();
    virtual ~ProfileTests();
    virtual void SetUp();
    virtual void TearDown();
    void CreateObjects();
    void assessProperty(const fiftyoneDegreesProperty *property, int i);
    void assessValue(const fiftyoneDegreesValue *value, int i);
    
    int valueNameStringIndexFromValueIndex(int i);
    uint32_t profileIdFromProfileIndex(int i);
    uint32_t profileIndexFromProfileId(int id);
    fiftyoneDegreesPropertyAvailableArray *createAvailableProperties(std::vector<std::string> &propertyNames);
    int propertyIndexFromPropertyName(string &propertyName);
    void indicesLookup(std::vector<std::string> &propertyNames);
    void iterateValueIndicesForAvailableProperties(std::vector<std::string> &propertyNames);
#ifndef FIFTYONE_DEGREES_REDUCED_FILE
    void iterateValueIndicesForEachAvailableProperty(std::vector<std::string> &propertyNames);
#endif
    fiftyoneDegreesCollectionItem item;
    
    StringCollection *stringsCollectionHelper;
    FixedSizeCollection<fiftyoneDegreesProperty> *propertiesCollectionHelper;
    VariableSizeCollection<ProfileContainer> *profilesCollectionHelper;
    FixedSizeCollection<fiftyoneDegreesProfileOffset> *profileOffsetsCollectionHelper;
    FixedSizeCollection<fiftyoneDegreesValue> *valuesCollectionHelper;
    
    fiftyoneDegreesCollection *stringsCollection;
    fiftyoneDegreesCollection *propertiesCollection;
    fiftyoneDegreesCollection *profilesCollection;
    fiftyoneDegreesCollection *valuesCollection;
    fiftyoneDegreesCollection *profileOffsetsCollection;
    
    
    static constexpr int N_PER_PROPERTY = 6;
    static constexpr int N_PROFILES = 5;
    static const char *strings[N_PROPERTIES * (N_PER_PROPERTY + 1)];
    static const char *profileValueNames[][N_PROPERTIES];
};

//NOTE: each property name is in the beginning of the line, followed by values
//NOTE: both properties and values within a property must be alphabetically sorted 
// for the binary search is able to search within the values collection between the property first and last values

const char *ProfileTests::strings[] = {
    "Brightness",   "Bright", "Dim", "Dull", "Glowing", "Shiny", //0
    "Color",        "Black", "Blue", "Green", "Red", "Yellow",   //6
    "Condition",    "Broken", "New", "Old", "Pristine", "Worn",  //12
    "Flexibility",  "Bendable", "Flexible", "Pliable", "Rigid", "Stiff", //18
    "Material",     "Fabric", "Glass", "Metal", "Plastic", "Wood", //24
    "Opacity",      "Opaque", "Semi-opaque", "Semi-transparent", "Translucent", "Transparent", //30
    "Pattern",      "Checkered", "Dotted", "Floral", "Plain", "Striped", //36
    "Position",     "Diagonal", "Horizontal", "Tilted", "Upside-down", "Vertical", //42
    "Shape",        "Oval", "Rectangular", "Round", "Square", "Triangular",  //48
    "Size",         "Enormous", "Large", "Medium", "Small", "Tiny",  //54
    "Taste",        "Bitter", "Salty", "Savory", "Sour", "Sweet", //60
    "Temperature",  "Cold", "Cool", "Freezing", "Hot", "Warm",  //66
    "Texture",      "Hard", "Rough", "Smooth", "Soft", "Sticky", //72
    "Volume",       "Loud", "Moderate", "Mute", "Quiet", "Silent", //78
    "Weight",       "Dense", "Heavy", "Light", "Lightweight", "Moderate" //84
};

//each profile is actually a set of indices of the property values in the valuesCollection array,
//but to make it more human readable - we compute those indices from value names
//for each profile value indices need to be
//strictly increasing for the binary search to work, this is achieved, by the fact that
//properties are sorted alphabetically and index of each value increases in the valuesCollection

const char *ProfileTests::profileValueNames[][N_PROPERTIES] = {
    {
        "Bright", "Black", "Broken", "Bendable", "Fabric", "Opaque",
        "Checkered", "Diagonal", "Oval", "Enormous", "Bitter",
        "Cold", "Hard", "Loud", "Dense"
    },
    {
        "Dim", "Blue", "New", "Flexible", "Glass", "Semi-opaque",
        "Dotted", "Horizontal", "Rectangular", "Large", "Salty",
        "Cool", "Rough", "Moderate", "Heavy"
    },
    {
        "Dull", "Green", "Old", "Pliable", "Metal", "Semi-transparent",
        "Floral", "Tilted", "Round", "Medium", "Savory",
        "Freezing", "Smooth", "Mute", "Light"
    },
    {
        "Glowing", "Red", "Pristine", "Rigid", "Plastic", "Translucent",
        "Plain", "Upside-down", "Square", "Small", "Sour",
        "Hot", "Soft", "Quiet", "Lightweight"
    },
    {
        "Shiny", "Yellow", "Worn", "Stiff", "Wood", "Transparent",
        "Striped", "Vertical", "Triangular", "Tiny", "Sweet",
        "Warm", "Sticky", "Silent", "Moderate"
    }
};

ProfileTests::ProfileTests() {
    CreateObjects();
}

ProfileTests::~ProfileTests() {
    delete propertiesCollectionHelper;
    delete valuesCollectionHelper;
    delete stringsCollectionHelper;
    delete profilesCollectionHelper;
    delete profileOffsetsCollectionHelper;
}

void ProfileTests::CreateObjects() {
    stringsCollectionHelper = new StringCollection(strings, sizeof(strings)/sizeof(strings[0]));
    stringsCollection = stringsCollectionHelper->getState()->collection;
    uint32_t *offsets = stringsCollectionHelper->getState()->offsets;
    
    std::vector<fiftyoneDegreesValue> values;
    for (int i=0;i<N_PROPERTIES;i++) {
        for (int j=1;j<N_PER_PROPERTY;j++) {
            int valueNameIdx = i * N_PER_PROPERTY + j;
            values.push_back({
                (int16_t) i, // propertyIndex
                (int32_t) offsets[valueNameIdx], // nameOffset
#ifndef FIFTYONE_DEGREES_REDUCED_FILE
                (int32_t) offsets[valueNameIdx], // descriptionOffset - pointing to the same location as name for now
#endif
                (int32_t) offsets[valueNameIdx], // urlOffset - pointing to the same location as name for now
            });
        }
    }
    
    valuesCollectionHelper = new FixedSizeCollection<fiftyoneDegreesValue>(values);
    valuesCollection = valuesCollectionHelper->getState()->collection;
    
    std::vector<fiftyoneDegreesProperty> tempProperties;
    for (byte i=0;i<N_PROPERTIES;++i) {
        int propIdx = i * N_PER_PROPERTY;
        uint32_t valueIdx = i * (N_PER_PROPERTY - 1); //there are 1 less values than properties in the valuesCollection
        tempProperties.push_back({
            0, // componentIndex
            i, // displayOrder
            1, // isMandatory
            0, // isList
            1, // showValues
            0, // isObsolete
            1, // show
            FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING, // valueType
            valueIdx, // defaultValueIndex;
            offsets[propIdx + 0], // nameOffset
            offsets[propIdx + 1], // descriptionOffset
            offsets[propIdx + 2], // categoryOffset
            offsets[propIdx + 3], // urlOffset
            valueIdx , // firstValueIndex
            valueIdx + N_PER_PROPERTY - 2, // lastValueIndex
            4, // mapCount
            0 // firstMapIndex
        });
    }
    propertiesCollectionHelper = new FixedSizeCollection<fiftyoneDegreesProperty>(tempProperties);
    propertiesCollection = propertiesCollectionHelper->getState()->collection;
    
    std::vector<ProfileContainer> tempProfiles;
    for (int i=0; i<N_PROFILES;++i) {
        ProfileContainer cont = {{
            0, //componentIndex
#ifndef FIFTYONE_DEGREES_REDUCED_FILE
            profileIdFromProfileIndex(i), //profileId
#endif
            N_PROPERTIES
        }, {}} ;
        for (int j=0;j<N_PROPERTIES;++j) {
            EXCEPTION_CREATE
            fiftyoneDegreesProperty *property = fiftyoneDegreesPropertyGet(propertiesCollection, j, &item, exception);
            COLLECTION_RELEASE(item.collection, &item);
            uint32_t valueIndex = (uint32_t) fiftyoneDegreesValueGetIndexByName(valuesCollection, stringsCollection, property, profileValueNames[i][j], exception);
            EXCEPTION_THROW
            cont.valueIndices[j] = valueIndex;
        }
        tempProfiles.push_back(cont);
    }
    profilesCollectionHelper = new VariableSizeCollection<ProfileContainer>(tempProfiles);
    profilesCollection = profilesCollectionHelper->getState()->collection;
    uint32_t *profileOffsets = profilesCollectionHelper->getState()->offsets;
    
    std::vector<fiftyoneDegreesProfileOffset> tempProfileOffsets;
    for (int i=0;i<N_PROFILES;++i) {
        tempProfileOffsets.push_back({
#ifndef FIFTYONE_DEGREES_REDUCED_FILE
            tempProfiles[i].profile.profileId,
#endif
            profileOffsets[i]
        });
    }

    profileOffsetsCollectionHelper = new FixedSizeCollection<fiftyoneDegreesProfileOffset>(tempProfileOffsets);
    profileOffsetsCollection = profileOffsetsCollectionHelper->getState()->collection;
}

void ProfileTests::SetUp() {
    Base::SetUp();
}

void ProfileTests::TearDown() {
    Base::TearDown();
}

// projects value collection index onto the strings array index
int ProfileTests::valueNameStringIndexFromValueIndex(int i) {
    int propertyIdx = i / (N_PER_PROPERTY - 1);
    int propertyNameIdx = propertyIdx * N_PER_PROPERTY;
    int valueNameIdx = propertyNameIdx + i % (N_PER_PROPERTY - 1) + 1;
    return valueNameIdx;
}

// compute unique profile Id from profile index in the collection
uint32_t ProfileTests::profileIdFromProfileIndex(int i) {
    return 101 * i + 1;
}

uint32_t ProfileTests::profileIndexFromProfileId(int id) {
    return (id - 1) / 101;
}

void ProfileTests::assessValue(const fiftyoneDegreesValue *value, int i) {
    EXCEPTION_CREATE
    int valueNameIdx = valueNameStringIndexFromValueIndex(i);
    
    EXPECT_STREQ(&fiftyoneDegreesValueGetName(stringsCollection, value, &item, exception)->value, strings[valueNameIdx]);
    COLLECTION_RELEASE(item.collection, &item);

    const String* description = fiftyoneDegreesValueGetDescription(stringsCollection, value, &item, exception);
#ifndef FIFTYONE_DEGREES_REDUCED_FILE
    EXPECT_STREQ(&description->value, strings[valueNameIdx]);
    COLLECTION_RELEASE(item.collection, &item);
#else
    EXPECT_EQ(description, nullptr);
    ASSERT_EQ(NOT_IMPLEMENTED, exceptionStatusOr(exception, NOT_IMPLEMENTED));
    EXCEPTION_CLEAR;
#endif

    EXPECT_STREQ(&fiftyoneDegreesValueGetUrl(stringsCollection, value, &item, exception)->value, strings[valueNameIdx]);
    COLLECTION_RELEASE(item.collection, &item);
}

#ifndef FIFTYONE_DEGREES_REDUCED_FILE
/**
 * Check a value with no description gives an empty string rather than the
 * string at offset 0, and that the item can be released through either
 * collection afterwards.
 */
TEST_F(ProfileTests, ValueWithNoDescription) {
    const int32_t offsets[] = { 0, -1 };
    for (const int32_t offset : offsets) {
        EXCEPTION_CREATE
        const fiftyoneDegreesValue value = {
            0, // propertyIndex
            0, // nameOffset
            offset, // descriptionOffset
            -1, // urlOffset
        };
        DataReset(&item.data);
        const String *description = fiftyoneDegreesValueGetDescription(
            stringsCollection, &value, &item, exception);
        ASSERT_TRUE(EXCEPTION_OKAY);
        ASSERT_NE(description, nullptr);
        EXPECT_EQ(1, (int)description->size);
        EXPECT_STREQ("", &description->value);
        EXPECT_EQ(stringsCollection, item.collection);
        COLLECTION_RELEASE(item.collection, &item);
        COLLECTION_RELEASE(stringsCollection, &item);
    }
}
#endif

/**
 * Check a value with no URL gives an empty string rather than the string at
 * offset 0, and that a field holding a masked weight is not read as a URL and
 * still gives its weight.
 */
TEST_F(ProfileTests, ValueWithNoUrl) {
    EXCEPTION_CREATE
    const fiftyoneDegreesValue noUrl = {
        0, // propertyIndex
        0, // nameOffset
#ifndef FIFTYONE_DEGREES_REDUCED_FILE
        0, // descriptionOffset
#endif
        0, // urlOffset
    };
    DataReset(&item.data);
    const String *url = fiftyoneDegreesValueGetUrl(
        stringsCollection, &noUrl, &item, exception);
    ASSERT_TRUE(EXCEPTION_OKAY);
    ASSERT_NE(url, nullptr);
    EXPECT_STREQ("", &url->value);
    COLLECTION_RELEASE(item.collection, &item);

    const fiftyoneDegreesValue weighted = {
        0, // propertyIndex
        0, // nameOffset
#ifndef FIFTYONE_DEGREES_REDUCED_FILE
        0, // descriptionOffset
#endif
        (int32_t)0xFF001234, // masked weight
    };
    DataReset(&item.data);
    url = fiftyoneDegreesValueGetUrl(
        stringsCollection, &weighted, &item, exception);
    ASSERT_TRUE(EXCEPTION_OKAY);
    EXPECT_EQ(url, nullptr);
    EXPECT_TRUE(fiftyoneDegreesValueIsWeighted(&weighted));
    EXPECT_EQ(0x1234, (int)fiftyoneDegreesValueGetWeight(&weighted));
}

TEST_F(ProfileTests, Values) {
    for (int i=0;i<(N_PER_PROPERTY-1) * N_PROPERTIES;i++) {
        EXCEPTION_CREATE

        const fiftyoneDegreesValue *value = fiftyoneDegreesValueGet(valuesCollection, i, &item, exception);
        COLLECTION_RELEASE(item.collection, &item);
        assessValue(value, i);
        
        int propertyIdx = i / (N_PER_PROPERTY - 1);
        int valueNameIdx = valueNameStringIndexFromValueIndex(i);

        fiftyoneDegreesProperty *property = fiftyoneDegreesPropertyGet(propertiesCollection, propertyIdx, &item, exception);
        COLLECTION_RELEASE(item.collection, &item);
        value = fiftyoneDegreesValueGetByName(valuesCollection, stringsCollection, property, strings[valueNameIdx], &item, exception);
        COLLECTION_RELEASE(item.collection, &item);

        assessValue(value, i);
    
        EXPECT_EQ(i, fiftyoneDegreesValueGetIndexByName(valuesCollection, stringsCollection, property, strings[valueNameIdx], exception));
        COLLECTION_RELEASE(item.collection, &item);

        EXPECT_EQ(-1, fiftyoneDegreesValueGetIndexByName(valuesCollection, stringsCollection, property, "NonExistantName", exception));
        COLLECTION_RELEASE(item.collection, &item);
    }
}

/**
 * Each property's default value index is its first value, so the default is
 * that value's name and is found at that index. These data sets hold only
 * strings, so there are no property types.
 */
TEST_F(ProfileTests, DefaultValues) {
    for (int i = 0; i < N_PROPERTIES; i++) {
        EXCEPTION_CREATE
        const fiftyoneDegreesProperty *property = fiftyoneDegreesPropertyGet(
            propertiesCollection, i, &item, exception);
        EXCEPTION_THROW
        char buffer[8];
        char *text = fiftyoneDegreesValueGetDefaultText(
            valuesCollection,
            stringsCollection,
            nullptr,
            property,
            buffer,
            sizeof(buffer),
            exception);
        EXCEPTION_THROW
        EXPECT_STREQ(strings[i * N_PER_PROPERTY + 1], text);
        if (text != buffer) {
            fiftyoneDegreesFree(text);
        }
        EXPECT_EQ(
            (long)i * (N_PER_PROPERTY - 1),
            fiftyoneDegreesValueGetDefaultIndex(
                valuesCollection,
                stringsCollection,
                nullptr,
                property,
                exception));
        EXCEPTION_THROW
        COLLECTION_RELEASE(item.collection, &item);
    }
}

/**
 * Compare two profiles for equality. All fields in the profiles are compared
 * using the EXPECT_EQ macro. The value arrays are compared element by element.
 */
void compareProfiles(ProfileContainer* expected, Profile* actual) {
    EXPECT_EQ(expected->profile.componentIndex, actual->componentIndex);
#ifndef FIFTYONE_DEGREES_REDUCED_FILE
    EXPECT_EQ(
        (uint32_t)expected->profile.profileId,
        (uint32_t)actual->profileId);
#endif
    EXPECT_EQ((fiftyoneDegreesProfileValuesCountType)N_PROPERTIES,
        (fiftyoneDegreesProfileValuesCountType)actual->valueCount);
    const byte* actualValues = (const byte*)(actual + 1);
    for (int i=0; i<N_PROPERTIES; i++) {
		EXPECT_EQ(
			(uint32_t)expected->valueIndices[i],
			fiftyoneDegreesUnalignedReadUint32(
				actualValues + i * sizeof(uint32_t)));
	}
}

TEST_F(ProfileTests, ProfileGetBy) {
    EXCEPTION_CREATE
    for (int i=0; i<N_PROFILES;++i) {
        ProfileContainer* expected = profilesCollectionHelper->getItem(i);
        Profile* profile;
#ifndef FIFTYONE_DEGREES_REDUCED_FILE
        uint32_t id = profileIdFromProfileIndex(i);
        profile = fiftyoneDegreesProfileGetByProfileId(profileOffsetsCollection, profilesCollection, id, &item, exception);
        COLLECTION_RELEASE(item.collection, &item);
        compareProfiles(expected, profile);
#endif
        profile = fiftyoneDegreesProfileGetByIndex(profileOffsetsCollection, profilesCollection, i, &item, exception);
        COLLECTION_RELEASE(item.collection, &item);
        compareProfiles(expected, profile);
    }
}

bool iterateValuesCallback(void *state, fiftyoneDegreesCollectionItem *item) {
    std::vector<fiftyoneDegreesValue *> *values = (std::vector<fiftyoneDegreesValue *> *)state;
    values->push_back((fiftyoneDegreesValue *)item->data.ptr);
    return true;
}

bool iterateValueIndices(void *state, uint32_t valueIndex) {
    std::vector<uint32_t> *indices = (std::vector<uint32_t> *)state;
    indices->push_back(valueIndex);
    return true;
}

TEST_F(ProfileTests, ProfileIterateValues) {
    EXCEPTION_CREATE
    for (int i=0;i<N_PROFILES;++i) {
        fiftyoneDegreesProfile *profile = fiftyoneDegreesProfileGetByIndex(profileOffsetsCollection, profilesCollection, i, &item, exception);
        COLLECTION_RELEASE(item.collection, &item);
        for (int j=0;j<N_PROPERTIES;++j) {
            fiftyoneDegreesProperty *property = fiftyoneDegreesPropertyGet(propertiesCollection, j, &item, exception);
            COLLECTION_RELEASE(item.collection, &item);
            std::vector<fiftyoneDegreesValue *> values;
            fiftyoneDegreesProfileIterateValuesForProperty(valuesCollection, profile, property, &values, iterateValuesCallback, exception);
            EXPECT_GT(values.size(), 0u);
            for(auto v: values) {
                EXPECT_EQ(v->propertyIndex, j);
            }
        }
    }
    EXPECT_TRUE(EXCEPTION_OKAY);
}

int ProfileTests::propertyIndexFromPropertyName(std::string &propertyName) {
    EXCEPTION_CREATE
    for (int i=0;i<N_PROPERTIES;++i) {
        const fiftyoneDegreesProperty *property = fiftyoneDegreesPropertyGet(propertiesCollection, i, &item, exception);
        COLLECTION_RELEASE(item.collection, &item);
        const fiftyoneDegreesString *name = fiftyoneDegreesPropertyGetName(stringsCollection, property, &item, exception);
        COLLECTION_RELEASE(item.collection, &item);
        if (0 == strcmp(propertyName.c_str(), &name->value)) {
            return i;
        }
    }
    return -1;
}

fiftyoneDegreesPropertyAvailableArray *ProfileTests::createAvailableProperties(std::vector<std::string> &propertyNames) {
    //random set of 5 available properties
    fiftyoneDegreesPropertyAvailableArray * FIFTYONE_DEGREES_ARRAY_CREATE(fiftyoneDegreesPropertyAvailable, propertiesAvailable, N_PROPERTIES);
    for (size_t j=0;j<propertyNames.size();++j) {
        string &propertyName = propertyNames[j];
        int propIdx = propertyIndexFromPropertyName(propertyName);
        getStringValue(stringsCollectionHelper->getState(), N_PER_PROPERTY * propIdx, &item);
        COLLECTION_RELEASE(item.collection, &item);
        propertiesAvailable->items[j].propertyIndex = propIdx;
        propertiesAvailable->items[j].name = item;
        propertiesAvailable->items[j].evidenceProperties = NULL;
        propertiesAvailable->items[j].delayExecution = false;
        propertiesAvailable->count++;
    }
    return propertiesAvailable;
}

void ProfileTests::iterateValueIndicesForAvailableProperties(std::vector<std::string> &propertyNames) {
    fiftyoneDegreesPropertiesAvailable *propertiesAvailable = createAvailableProperties(propertyNames);
    
    for (int i=0;i<N_PROFILES;++i) {
        EXCEPTION_CREATE
        fiftyoneDegreesProfile *profile = fiftyoneDegreesProfileGetByIndex(profileOffsetsCollection, profilesCollection, i, &item, exception);
        COLLECTION_RELEASE(item.collection, &item);
        EXPECT_TRUE(EXCEPTION_OKAY);
        
        std::vector<uint32_t> valueIndices;
        EXCEPTION_CLEAR
        fiftyoneDegreesProfileIterateValueIndexes(profile, propertiesAvailable, valuesCollection, &valueIndices, iterateValueIndices, exception);
        EXPECT_EQ(valueIndices.size(), propertiesAvailable->count);
        for (auto index: valueIndices) {
            const fiftyoneDegreesValue *value = fiftyoneDegreesValueGet(valuesCollection, index, &item, exception);
            COLLECTION_RELEASE(item.collection, &item);
            const fiftyoneDegreesString *s = fiftyoneDegreesStringGet(stringsCollection, value->nameOffset, &item, exception);
            COLLECTION_RELEASE(item.collection, &item);
            const char **found = std::find_if(&profileValueNames[i][0], &profileValueNames[i][0] + N_PROPERTIES, [s](const char *p){ return 0 == strcmp(&s->value, p); });
            EXPECT_NE(&profileValueNames[i][0] + N_PROPERTIES, found);  //belongs to current profile
        }
        EXPECT_TRUE(EXCEPTION_OKAY);
    }
    
    fiftyoneDegreesFree(propertiesAvailable);
}

TEST_F(ProfileTests, ProfileIterateValueIndices) {
    std::vector<std::string> propertyNamesNonRepetitive {"Material","Position","Opacity","Shape","Weight"};
    std::vector<std::string> propertyNamesRepetitive {"Material","Material","Opacity","Shape","Weight"};
    iterateValueIndicesForAvailableProperties(propertyNamesNonRepetitive);
    //repetitive are not supported:
    //iterateValueIndicesForAvailableProperties(propertyNamesRepetitive);
}

bool iterateProfiles(void *state, fiftyoneDegreesCollectionItem *item) {
    std::vector<fiftyoneDegreesProfile *> *profiles = (std::vector<fiftyoneDegreesProfile *> *)state;
    profiles->push_back((fiftyoneDegreesProfile *) item->data.ptr);
    return true;
}

TEST_F(ProfileTests, profileIterateForPropertyAndValue) {
    std::vector<fiftyoneDegreesProfile *> profiles;
    EXCEPTION_CREATE
    fiftyoneDegreesProfileIterateProfilesForPropertyAndValue(stringsCollection, propertiesCollection, valuesCollection, profilesCollection, profileOffsetsCollection, "Size", "Enormous", &profiles, iterateProfiles, exception);
    compareProfiles(profilesCollectionHelper->getItem(0), profiles[0]);
    EXPECT_TRUE(EXCEPTION_OKAY);
    
    profiles.clear();
    fiftyoneDegreesProfileIterateProfilesForPropertyAndValue(stringsCollection, propertiesCollection, valuesCollection, profilesCollection, profileOffsetsCollection, "Position", "Horizontal", &profiles, iterateProfiles, exception);
    compareProfiles(profilesCollectionHelper->getItem(1), profiles[0]);
    
    profiles.clear();
    fiftyoneDegreesProfileIterateProfilesForPropertyAndValue(stringsCollection, propertiesCollection, valuesCollection, profilesCollection, profileOffsetsCollection, "Material", "Metal", &profiles, iterateProfiles, exception);
    compareProfiles(profilesCollectionHelper->getItem(2), profiles[0]);
    
    profiles.clear();
    fiftyoneDegreesProfileIterateProfilesForPropertyAndValue(stringsCollection, propertiesCollection, valuesCollection, profilesCollection, profileOffsetsCollection, "Brightness", "Glowing", &profiles, iterateProfiles, exception);
    compareProfiles(profilesCollectionHelper->getItem(3), profiles[0]);
    
    profiles.clear();
    fiftyoneDegreesProfileIterateProfilesForPropertyAndValue(stringsCollection, propertiesCollection, valuesCollection, profilesCollection, profileOffsetsCollection, "Weight", "Moderate", &profiles, iterateProfiles, exception);
    compareProfiles(profilesCollectionHelper->getItem(4), profiles[0]);
}

/**
 * A property that isn't in the data has no profiles, whether or not the data
 * has the types its values are stored as.
 */
TEST_F(ProfileTests, profileIterateForUnknownProperty) {
    std::vector<fiftyoneDegreesPropertyTypeRecord> records;
    for (uint32_t i = 0; i < N_PROPERTIES; i++) {
        records.push_back({
            stringsCollectionHelper->getState()->offsets[i * N_PER_PROPERTY],
            FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING });
    }
    FixedSizeCollection<fiftyoneDegreesPropertyTypeRecord> types(records);
    fiftyoneDegreesCollection * const typeCollections[] = {
        NULL, types.getState()->collection };
    for (fiftyoneDegreesCollection * const propertyTypes : typeCollections) {
        for (const char * const name : { "Material", "Missing", "" }) {
            EXCEPTION_CREATE
            std::vector<fiftyoneDegreesProfile *> profiles;
            EXPECT_EQ(
                strcmp(name, "Material") == 0 ? 1u : 0u,
                fiftyoneDegreesProfileIterateProfilesForPropertyWithTypeAndValueAndOffsetExtractor(
                    stringsCollection,
                    propertiesCollection,
                    propertyTypes,
                    valuesCollection,
                    profilesCollection,
                    profileOffsetsCollection,
                    fiftyoneDegreesProfileOffsetToPureOffset,
                    name,
                    "Metal",
                    &profiles,
                    iterateProfiles,
                    exception)) << "Property '" << name << "'";
            EXPECT_TRUE(EXCEPTION_OKAY) << "Property '" << name << "'";
        }
    }
}

/**
 * A stored type past the end of the types is a string, as a property with no
 * type is, and the exception is set when there is one.
 */
TEST_F(ProfileTests, storedTypePastTheEndIsAString) {
    SKIP_WITHOUT_EXCEPTIONS();
    std::vector<fiftyoneDegreesPropertyTypeRecord> records;
    records.push_back({ 0, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB });
    FixedSizeCollection<fiftyoneDegreesPropertyTypeRecord> types(records);
    fiftyoneDegreesCollection * const collection =
        types.getState()->collection;
    EXCEPTION_CREATE
    EXPECT_EQ(
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB,
        fiftyoneDegreesPropertyGetStoredTypeByIndex(collection, 0, exception));
    EXPECT_TRUE(EXCEPTION_OKAY);
    EXPECT_EQ(
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        fiftyoneDegreesPropertyGetStoredTypeByIndex(collection, 1, NULL));
    EXPECT_EQ(
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        fiftyoneDegreesPropertyGetStoredTypeByIndex(collection, 1, exception));
    EXPECT_TRUE(EXCEPTION_FAILED);
}

/**
 * The profile iteration IP Intelligence uses, with plain 32 bit profile
 * offsets read through ProfileOffsetAsPureOffset, finds the same profiles
 * when the offsets start at every byte offset.
 */
TEST_F(ProfileTests, profileIterateWithPlainOffsetsAtAnyOffset) {
    const uint32_t *profileOffsets = profilesCollectionHelper->getState()->offsets;
    std::vector<byte> records(N_PROFILES * sizeof(uint32_t));
    memcpy(records.data(), profileOffsets, records.size());
    for (size_t shift = 0; shift <= MAX_SHIFT_BYTES; shift++) {
        // The shift is added to each message rather than with SCOPED_TRACE,
        // whose memory the base class's memory check counts.
        EXCEPTION_CREATE
        ShiftedCollection offsets(records, sizeof(uint32_t), shift);
        std::vector<fiftyoneDegreesProfile *> profiles;
        const uint32_t count =
            fiftyoneDegreesProfileIterateProfilesForPropertyWithTypeAndValueAndOffsetExtractor(
                stringsCollection,
                propertiesCollection,
                NULL,
                valuesCollection,
                profilesCollection,
                offsets.collection,
                fiftyoneDegreesProfileOffsetAsPureOffset,
                "Material",
                "Metal",
                &profiles,
                iterateProfiles,
                exception);
        EXPECT_TRUE(EXCEPTION_OKAY) << "shift " << shift;
        ASSERT_EQ(1u, count) << "shift " << shift;
        compareProfiles(profilesCollectionHelper->getItem(2), profiles[0]);
        ASSERT_FALSE(HasFailure()) << "shift " << shift;
    }
}

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY

/**
 * Reads a collection's items and counts the reads and the releases. One read
 * can return an error.
 */
class CountedCollection {
public:
    /** The collection to give the library. It is first so it can be cast. */
    fiftyoneDegreesCollection collection;
    /** The reads made so far. */
    int reads = 0;
    /** The reads that gave an item, less the releases. */
    int difference = 0;

    /** The read given, counting from one, returns an error, or none if zero. */
    CountedCollection(
        const fiftyoneDegreesCollection * const source,
        const int errorOn) :
        collection(*source), source(source), errorOn(errorOn) {
        collection.get = get;
        collection.release = release;
    }
private:
    const fiftyoneDegreesCollection * const source;
    const int errorOn;

    static void* get(
        const fiftyoneDegreesCollection *collection,
        const fiftyoneDegreesCollectionKey *key,
        fiftyoneDegreesCollectionItem *item,
        fiftyoneDegreesException *exception) {
        CountedCollection * const counted = (CountedCollection*)collection;
        if (++counted->reads == counted->errorOn) {
            FIFTYONE_DEGREES_EXCEPTION_SET(
                FIFTYONE_DEGREES_STATUS_COLLECTION_FILE_READ_FAIL);
            return nullptr;
        }
        void * const data =
            counted->source->get(counted->source, key, item, exception);
        if (data != nullptr) {
            counted->difference++;
            item->collection = collection;
        }
        return data;
    }

    static void release(fiftyoneDegreesCollectionItem *item) {
        CountedCollection * const counted =
            (CountedCollection*)item->collection;
        counted->difference--;
        item->collection = counted->source;
        counted->source->release(item);
    }
};

/**
 * Finding the profiles with a value returns the status of a read, and makes as
 * many releases as reads that gave an item.
 */
TEST_F(ProfileTests, profileIterateCountsReadsAndReleases) {
    SKIP_WITHOUT_EXCEPTIONS();
    std::vector<fiftyoneDegreesPropertyTypeRecord> records;
    for (uint32_t i = 0; i < N_PROPERTIES; i++) {
        records.push_back({
            stringsCollectionHelper->getState()->offsets[i * N_PER_PROPERTY],
            FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING });
    }
    FixedSizeCollection<fiftyoneDegreesPropertyTypeRecord> typeRecords(
        records);
    // Each read of each collection in turn returns the error.
    const int collectionCount = 6;
    for (int chosen = 0; chosen < collectionCount; chosen++) {
        int reads = 1;
        for (int read = 0; read <= reads; read++) {
            const auto errorOn = [chosen, read](const int index) {
                return index == chosen ? read : 0;
            };
            CountedCollection countedStrings(
                stringsCollection, errorOn(0));
            CountedCollection properties(propertiesCollection, errorOn(1));
            CountedCollection types(
                typeRecords.getState()->collection, errorOn(2));
            CountedCollection values(valuesCollection, errorOn(3));
            CountedCollection profiles(profilesCollection, errorOn(4));
            CountedCollection offsets(profileOffsetsCollection, errorOn(5));
            const CountedCollection * const all[] = {
                &countedStrings,
                &properties,
                &types,
                &values,
                &profiles,
                &offsets };
            std::vector<fiftyoneDegreesProfile *> found;
            EXCEPTION_CREATE
            const uint32_t count =
                fiftyoneDegreesProfileIterateProfilesForPropertyWithTypeAndValueAndOffsetExtractor(
                    &countedStrings.collection,
                    &properties.collection,
                    &types.collection,
                    &values.collection,
                    &profiles.collection,
                    &offsets.collection,
                    fiftyoneDegreesProfileOffsetToPureOffset,
                    "Material",
                    "Metal",
                    &found,
                    iterateProfiles,
                    exception);
            EXPECT_EQ(found.size(), (size_t)count);
            if (read == 0) {
                EXPECT_TRUE(EXCEPTION_OKAY);
                EXPECT_EQ(1u, count);
                reads = all[chosen]->reads;
                EXPECT_LT(0, reads) << "collection " << chosen;
            }
            else {
                EXPECT_EQ(
                    FIFTYONE_DEGREES_STATUS_COLLECTION_FILE_READ_FAIL,
                    exceptionStatus(exception)) <<
                    "collection " << chosen << " read " << read;
                EXPECT_EQ(read, all[chosen]->reads) <<
                    "collection " << chosen << " reads";
            }
            for (int i = 0; i < collectionCount; i++) {
                EXPECT_EQ(0, all[i]->difference) << "collection " << i <<
                    ", with read " << read << " of collection " << chosen;
            }
        }
    }
}

#endif

/** Reads a plain offset, as ProfileOffsetAsPureOffset does. */
static uint32_t plainOffset(const void * const raw) {
    uint32_t offset;
    memcpy(&offset, raw, sizeof(offset));
    return offset;
}

/**
 * Plain offsets can also be read by a method that isn't the library's.
 */
TEST_F(ProfileTests, profileIterateWithAnotherExtractor) {
    const uint32_t *profileOffsets =
        profilesCollectionHelper->getState()->offsets;
    std::vector<byte> records(N_PROFILES * sizeof(uint32_t));
    memcpy(records.data(), profileOffsets, records.size());
    ShiftedCollection offsets(records, sizeof(uint32_t), 0);
    std::vector<fiftyoneDegreesProfile *> profiles;
    EXCEPTION_CREATE
    EXPECT_EQ(
        1u,
        fiftyoneDegreesProfileIterateProfilesForPropertyWithTypeAndValueAndOffsetExtractor(
            stringsCollection,
            propertiesCollection,
            NULL,
            valuesCollection,
            profilesCollection,
            offsets.collection,
            plainOffset,
            "Material",
            "Metal",
            &profiles,
            iterateProfiles,
            exception));
    EXPECT_TRUE(EXCEPTION_OKAY);
}

/**
 * Records too small for what the extractor reads from them are corrupt data.
 */
TEST_F(ProfileTests, profileIterateWithSmallOffsetRecords) {
    SKIP_WITHOUT_EXCEPTIONS();
    const std::pair<fiftyoneDegreesProfileOffsetValueExtractor, size_t>
        extractors[] = {
            { fiftyoneDegreesProfileOffsetToPureOffset,
                sizeof(fiftyoneDegreesProfileOffset) },
            { plainOffset, sizeof(uint32_t) } };
    for (const auto &extractor : extractors) {
        for (size_t bytes = 1; bytes < extractor.second; bytes++) {
            const std::vector<byte> records(N_PROFILES * bytes);
            ShiftedCollection offsets(records, (uint32_t)bytes, 0);
            std::vector<fiftyoneDegreesProfile *> profiles;
            EXCEPTION_CREATE
            fiftyoneDegreesProfileIterateProfilesForPropertyWithTypeAndValueAndOffsetExtractor(
                stringsCollection,
                propertiesCollection,
                NULL,
                valuesCollection,
                profilesCollection,
                offsets.collection,
                extractor.first,
                "Material",
                "Metal",
                &profiles,
                iterateProfiles,
                exception);
            EXPECT_EQ(
                FIFTYONE_DEGREES_STATUS_CORRUPT_DATA,
                exceptionStatus(exception))
                << bytes << " of " << extractor.second << " bytes";
        }
    }
}

// A profile with many values of one property. Its size is 9 + 4 * 40 = 169
// bytes, or 3 + 4 * 40 = 163 bytes in a reduced file. Both are odd, so 16 of
// them one after another put their value indexes at every byte position
// modulo 16.
constexpr int N_WIDE_VALUES = 40;
constexpr int N_WIDE_PROFILES = 16;
#pragma pack(push, 1)
typedef struct {
    fiftyoneDegreesProfile profile;
    uint32_t valueIndices[N_WIDE_VALUES];
} WideProfileContainer;
#pragma pack(pop)

static bool countItems(void *state, fiftyoneDegreesCollectionItem *item) {
    (void)item;
    (*(int*)state)++;
    return true;
}

/**
 * The value indexes of a profile follow the packed profile structure, so
 * they can be at any byte. Profiles whose value indexes are at every byte
 * position modulo 16 are searched for the first, a middle and the last value
 * of a property with many values, which runs the binary search, the walk back
 * to the property's first value and the scan forward over the values. A build
 * that reads the value indexes as 4 byte aligned faults here when the compiler
 * vectorizes those loops, as GCC 15 does for x86-64-v2 and later.
 */
TEST_F(ProfileTests, profileValuesAtAnyAlignment) {
    EXCEPTION_CREATE
    std::vector<std::string> names;
    names.push_back("Many");
    for (int i = 0; i < N_WIDE_VALUES; i++) {
        names.push_back("v" + std::to_string(100 + i));
    }
    std::vector<const char*> namePointers;
    for (const std::string &name : names) {
        namePointers.push_back(name.c_str());
    }
    StringCollection wideStrings(namePointers.data(), (int)namePointers.size());
    const uint32_t *offsets = wideStrings.getState()->offsets;

    std::vector<fiftyoneDegreesValue> wideValues;
    for (int i = 0; i < N_WIDE_VALUES; i++) {
        wideValues.push_back({
            (int16_t)0, // propertyIndex
            (int32_t)offsets[i + 1], // nameOffset
#ifndef FIFTYONE_DEGREES_REDUCED_FILE
            (int32_t)offsets[i + 1], // descriptionOffset
#endif
            (int32_t)offsets[i + 1], // urlOffset
        });
    }
    FixedSizeCollection<fiftyoneDegreesValue> valuesHelper(wideValues);

    std::vector<fiftyoneDegreesProperty> wideProperties;
    wideProperties.push_back({
        0, // componentIndex
        0, // displayOrder
        1, // isMandatory
        1, // isList
        1, // showValues
        0, // isObsolete
        1, // show
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING, // valueType
        0, // defaultValueIndex
        offsets[0], // nameOffset
        offsets[0], // descriptionOffset
        offsets[0], // categoryOffset
        offsets[0], // urlOffset
        0, // firstValueIndex
        N_WIDE_VALUES - 1, // lastValueIndex
        0, // mapCount
        0 // firstMapIndex
    });
    FixedSizeCollection<fiftyoneDegreesProperty> propertiesHelper(
        wideProperties);

    std::vector<WideProfileContainer> wideProfiles;
    for (int i = 0; i < N_WIDE_PROFILES; i++) {
        WideProfileContainer container = {{
            0, // componentIndex
#ifndef FIFTYONE_DEGREES_REDUCED_FILE
            (uint32_t)(i + 1), // profileId
#endif
            N_WIDE_VALUES
        }, {}};
        for (int j = 0; j < N_WIDE_VALUES; j++) {
            container.valueIndices[j] = (uint32_t)j;
        }
        wideProfiles.push_back(container);
    }
    VariableSizeCollection<WideProfileContainer> profilesHelper(wideProfiles);
    const uint32_t *profileOffsets = profilesHelper.getState()->offsets;

    // Check the value indexes really are at every position modulo 16.
    std::vector<bool> positions(16, false);
    for (int i = 0; i < N_WIDE_PROFILES; i++) {
        const fiftyoneDegreesProfile *profile =
            &profilesHelper.getItem(i)->profile;
        positions[(uintptr_t)(profile + 1) % 16] = true;
    }
    EXPECT_EQ(16, std::count(positions.begin(), positions.end(), true));

    std::vector<fiftyoneDegreesProfileOffset> wideOffsets;
    for (int i = 0; i < N_WIDE_PROFILES; i++) {
        wideOffsets.push_back({
#ifndef FIFTYONE_DEGREES_REDUCED_FILE
            (uint32_t)(i + 1),
#endif
            profileOffsets[i]
        });
    }
    FixedSizeCollection<fiftyoneDegreesProfileOffset> offsetsHelper(
        wideOffsets);

    for (int i : { 0, N_WIDE_VALUES / 2, N_WIDE_VALUES - 1 }) {
        int found = 0;
        fiftyoneDegreesProfileIterateProfilesForPropertyAndValue(
            wideStrings.getState()->collection,
            propertiesHelper.getState()->collection,
            valuesHelper.getState()->collection,
            profilesHelper.getState()->collection,
            offsetsHelper.getState()->collection,
            "Many",
            names[i + 1].c_str(),
            &found,
            countItems,
            exception);
        EXPECT_TRUE(EXCEPTION_OKAY);
        EXPECT_EQ(N_WIDE_PROFILES, found) << names[i + 1];
    }

    // Every value of the property is returned for every profile.
    const fiftyoneDegreesProperty *property = &wideProperties[0];
    for (int i = 0; i < N_WIDE_PROFILES; i++) {
        int found = 0;
        fiftyoneDegreesProfileIterateValuesForProperty(
            valuesHelper.getState()->collection,
            &profilesHelper.getItem(i)->profile,
            property,
            &found,
            countItems,
            exception);
        EXPECT_TRUE(EXCEPTION_OKAY);
        EXPECT_EQ(N_WIDE_VALUES, found) << "profile " << i;
    }
}

void ProfileTests::indicesLookup(std::vector<std::string> &propertyNames) {
    EXCEPTION_CREATE
    fiftyoneDegreesPropertiesAvailable *availableProperties = createAvailableProperties(propertyNames);
    fiftyoneDegreesIndicesPropertyProfile *index = fiftyoneDegreesIndicesPropertyProfileCreate(profilesCollection, profileOffsetsCollection, availableProperties, valuesCollection, exception);
    
    for (int i=0;i<N_PROFILES;++i) {
        uint32_t profileId = profileIdFromProfileIndex(i);
        fiftyoneDegreesProfile *profile = fiftyoneDegreesProfileGetByProfileId(profileOffsetsCollection, profilesCollection, profileId, &item, exception);
        COLLECTION_RELEASE(item.collection, &item);
        for (uint32_t j=0;j<availableProperties->count;j++) {
            fiftyoneDegreesPropertyAvailable property = availableProperties->items[j];
            //lookup property value Index within the profile with profileId for the available property indexed at j in the array of availableProperties
            uint32_t valueIdxIdxWithinProfile = fiftyoneDegreesIndicesPropertyProfileLookup(index, profileId, j);
            //convert valueIdxIdxWithinProfile to the valueIndex in the actual values collection by looking it up with the profile collection
            const byte *first = (const byte*)(profile + 1);
            uint32_t valueIdx = fiftyoneDegreesUnalignedReadUint32(
                first + valueIdxIdxWithinProfile * sizeof(uint32_t));
            //now retrieve value and check that it belongs to the property above
            const fiftyoneDegreesValue *value = fiftyoneDegreesValueGet(valuesCollection, valueIdx, &item, exception);
            ASSERT_GE(value->propertyIndex, 0);
            EXPECT_EQ(
                (uint32_t)value->propertyIndex,
                property.propertyIndex);
            COLLECTION_RELEASE(item.collection, &item);
        }
    }

    fiftyoneDegreesIndicesPropertyProfileFree(index);
    fiftyoneDegreesFree(availableProperties);
}

#ifndef FIFTYONE_DEGREES_REDUCED_FILE
TEST_F(ProfileTests, indicesLookup) {
    std::vector<std::string> propertyNamesNonRepetitive {"Volume","Position","Texture","Flexibility","Weight", "Brightness"};
    std::vector<std::string> propertyNamesRepetitive {"Material","Position","Shape","Shape","Weight"};
    
    indicesLookup(propertyNamesNonRepetitive);
    //repetitive are not supported:
    //indicesLookup(propertyNamesRepetitive);
}
#endif

bool collectValues(void *state, fiftyoneDegreesCollectionItem *item) {
    std::vector<fiftyoneDegreesValue *> *values = (std::vector<fiftyoneDegreesValue *> *)state;
    values->push_back((fiftyoneDegreesValue *)item->data.ptr);
    return true;
}

#ifndef FIFTYONE_DEGREES_REDUCED_FILE
void ProfileTests::iterateValueIndicesForEachAvailableProperty(std::vector<std::string> &propertyNames) {
    EXCEPTION_CREATE
    fiftyoneDegreesPropertiesAvailable *availableProperties = createAvailableProperties(propertyNames);
    fiftyoneDegreesIndicesPropertyProfile *index = fiftyoneDegreesIndicesPropertyProfileCreate(profilesCollection, profileOffsetsCollection, availableProperties, valuesCollection, exception);

    for (int i=0;i<N_PROFILES;++i) {
        fiftyoneDegreesProfile *profile = fiftyoneDegreesProfileGetByIndex(profileOffsetsCollection, profilesCollection, i, &item, exception);
        COLLECTION_RELEASE(item.collection, &item);
        
        for (size_t j=0;j<propertyNames.size();++j) {
            const fiftyoneDegreesProperty *property = fiftyoneDegreesPropertyGetByName(propertiesCollection, stringsCollection, propertyNames[j].c_str(), &item, exception);
            COLLECTION_RELEASE(item.collection, &item);
            
            std::vector<fiftyoneDegreesValue *> values;
            fiftyoneDegreesProfileIterateValuesForPropertyWithIndex(valuesCollection, index, (uint32_t) j, profile, property, &values, collectValues, exception);
            EXPECT_EQ(values.size(), 1u);
            const fiftyoneDegreesValue *expectedValue = NULL;
            const byte *first = (const byte *) (profile + 1);
            for (uint32_t k=0;k<profile->valueCount;++k) {
                uint32_t valueIdx = fiftyoneDegreesUnalignedReadUint32(
                    first + k * sizeof(uint32_t));
                const fiftyoneDegreesValue *candidate = fiftyoneDegreesValueGet(valuesCollection, valueIdx, &item, exception);
                COLLECTION_RELEASE(item.collection, &item);
                if ((uint32_t) candidate->propertyIndex == availableProperties->items[j].propertyIndex) {
                    expectedValue = candidate;
                    break;
                }
            }
            EXPECT_NE(expectedValue, (fiftyoneDegreesValue *) NULL);
            EXPECT_EQ(values[0], expectedValue);
            EXPECT_EQ(values[0]->propertyIndex, expectedValue->propertyIndex);
            EXPECT_TRUE(EXCEPTION_OKAY);
        }
    }

    fiftyoneDegreesIndicesPropertyProfileFree(index);
    fiftyoneDegreesFree(availableProperties);
}

TEST_F(ProfileTests, iterateValueForPropertyWithIndex) {
    std::vector<std::string> propertyNamesNonRepetitive {"Taste","Position","Material","Size","Color", "Temperature"};
    iterateValueIndicesForEachAvailableProperty(propertyNamesNonRepetitive);
}
#endif

TEST_F(ProfileTests, unhappyPaths) {
    SKIP_WITHOUT_EXCEPTIONS();
    //NULL profileId
    uint32_t profileOffset;
    EXCEPTION_CREATE
    uint32_t *profileOffsetPtr = fiftyoneDegreesProfileGetOffsetForProfileId(profileOffsetsCollection, 0, &profileOffset, exception);
    EXPECT_FALSE(EXCEPTION_OKAY);
#ifdef FIFTYONE_DEGREES_REDUCED_FILE
    EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_CHECK(FIFTYONE_DEGREES_STATUS_NOT_IMPLEMENTED));
#else
    EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_CHECK(FIFTYONE_DEGREES_STATUS_PROFILE_EMPTY));
#endif
    // No offset is written for profile id 0, so no pointer to it is returned.
    EXPECT_EQ(profileOffsetPtr, (uint32_t *) NULL);

    // NULL profileId through the profile lookup
    EXCEPTION_CLEAR
    fiftyoneDegreesProfile *profile = fiftyoneDegreesProfileGetByProfileId(profileOffsetsCollection, profilesCollection, 0, &item, exception);
    EXPECT_EQ(profile, (fiftyoneDegreesProfile *) NULL);
    EXPECT_FALSE(EXCEPTION_OKAY);
#ifdef FIFTYONE_DEGREES_REDUCED_FILE
    EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_CHECK(FIFTYONE_DEGREES_STATUS_NOT_IMPLEMENTED));
#else
    EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_CHECK(FIFTYONE_DEGREES_STATUS_PROFILE_EMPTY));
#endif

    // non-existent profileId
    EXCEPTION_CLEAR
    profileOffsetPtr = fiftyoneDegreesProfileGetOffsetForProfileId(profileOffsetsCollection, 20003, &profileOffset, exception);
#ifdef FIFTYONE_DEGREES_REDUCED_FILE
    EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_CHECK(FIFTYONE_DEGREES_STATUS_NOT_IMPLEMENTED));
#endif
    EXPECT_EQ(profileOffsetPtr, (uint32_t *) NULL);
}
