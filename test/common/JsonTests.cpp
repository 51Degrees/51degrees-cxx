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

#include "Base.hpp"
#include "StringCollection.hpp"
#include "FixedSizeCollection.hpp"
#include "../../src/common/fiftyone.h"

class JsonTests : public Base {
public:
    JsonTests();
    virtual ~JsonTests();
    void CreateObjects();
    
    StringCollection *stringsCollectionHelper;
    FixedSizeCollection<fiftyoneDegreesProperty> *propertiesCollectionHelper;
    FixedSizeCollection<fiftyoneDegreesValue> *valuesCollectionHelper;
    fiftyoneDegreesCollection *stringsCollection;
    fiftyoneDegreesCollection *propertiesCollection;
    fiftyoneDegreesCollection *valuesCollection;
    
    fiftyoneDegreesCollectionItem item;

    static constexpr size_t BUFFER_SIZE = 512;
    static constexpr int N_PROPERTIES = 15;
    static constexpr int N_PER_PROPERTY = 6;
    static const char *strings[N_PROPERTIES * (N_PER_PROPERTY + 1)];
};

const char *JsonTests::strings[] = {
    "Brightness",   "Bright", "Dim", "Dull", "Glowing", "Shiny", //0
    "Color",        "Black", "Blue", "Green", "Red", "Yellow",   //6
    "Condition",    "\"Bro\\ken\"", "New", "Old", "Pristine", "Worn",  //12
    "Flexibility",  "\t\r\f\bBendable\n", "Flexible", "Pliable", "Rigid", "Stiff", //18 - some special characters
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

JsonTests::JsonTests() {
    CreateObjects();
}

JsonTests::~JsonTests() {
    delete propertiesCollectionHelper;
    delete valuesCollectionHelper;
    delete stringsCollectionHelper;
}

void JsonTests::CreateObjects() {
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
        byte isList = i == 1 ? 1 : 0;
        tempProperties.push_back({
            0, // componentIndex
            i, // displayOrder
            1, // isMandatory
            isList, // isList - make the 1st property (after 0th) a list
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
}

TEST_F(JsonTests, basicJsonForming) {
    FIFTYONE_DEGREES_EXCEPTION_CREATE;
    fiftyoneDegreesStringBuilder builder {(char *)fiftyoneDegreesMalloc(BUFFER_SIZE), BUFFER_SIZE, nullptr, 0, 0, false};
    
    fiftyoneDegreesJson json {
        builder, /**< Output buffer */
        stringsCollection, /**< Collection of strings */
        NULL, /**< The property being added */
        NULL, /**< The values for the property */
        exception, /**< Exception */
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING, /**< Stored property type */
    };
    
    fiftyoneDegreesJsonDocumentStart(&json);
        for (uint32_t propIdx = 0; propIdx < 4; ++propIdx) {
            fiftyoneDegreesProperty *property =  fiftyoneDegreesPropertyGet(propertiesCollection, propIdx, &item, exception);
            fiftyoneDegreesList valuesList;
            fiftyoneDegreesListInit(&valuesList, 4);
            
            fiftyoneDegreesCollectionItem valueItem;
            fiftyoneDegreesCollectionItem valueItem2;
            
            const fiftyoneDegreesValue *value = fiftyoneDegreesValueGet(valuesCollection, propIdx * (N_PER_PROPERTY - 1), &valueItem, exception);
            fiftyoneDegreesValueGetName(stringsCollection, value, &valueItem, exception);
            fiftyoneDegreesListAdd(&valuesList, &valueItem);
            
            if (property->isList) {
                const fiftyoneDegreesValue *value2 = fiftyoneDegreesValueGet(valuesCollection, propIdx * (N_PER_PROPERTY - 1) + 1, &valueItem2, exception);
                fiftyoneDegreesValueGetName(stringsCollection, value2, &valueItem2, exception);
                fiftyoneDegreesListAdd(&valuesList, &valueItem2);
            }
            
            json.property = property;
            json.values = &valuesList;
            
            if (propIdx > 0) {
                fiftyoneDegreesJsonPropertySeparator(&json);
            }
            
            fiftyoneDegreesJsonPropertyStart(&json);
                fiftyoneDegreesJsonPropertyValues(&json);
            fiftyoneDegreesJsonPropertyEnd(&json);
            fiftyoneDegreesListFree(&valuesList);
        }

    fiftyoneDegreesJsonDocumentEnd(&json);

    EXPECT_STREQ(json.builder.ptr, "{\"Brightness\":\"Bright\",\"Color\":[\"Black\",\"Blue\"],\"Condition\":\"\\\"Bro\\\\ken\\\"\",\"Flexibility\":\"\\t\\r\\f\\bBendable\\n\"}");

    fiftyoneDegreesFree(builder.ptr);
}

// Every character RFC 8259 says must be escaped is, and every other byte is
// written as it is.
TEST_F(JsonTests, everyCharacterIsEscapedWhereItMustBe) {
    static const char * const shortForms[] = {
        "\\b", "\\t", "\\n", "\\f", "\\r", "\\\"", "\\\\" };
    static const char shortFormCharacters[] = "\b\t\n\f\r\"\\";
    for (int character = 1; character < 256; character++) {
        FIFTYONE_DEGREES_EXCEPTION_CREATE;
        const char text[] = { 'a', (char)character, 'z', '\0' };
        std::string expected(1, (char)character);
        const char * const found = strchr(shortFormCharacters, character);
        if (found != NULL) {
            expected = shortForms[found - shortFormCharacters];
        }
        else if (character < 0x20) {
            char escaped[7];
            snprintf(escaped, sizeof(escaped), "\\u%04x", character);
            expected = escaped;
        }
        const char *values[] = { text };
        StringCollection helper(values, 1);
        std::vector<char> buffer(BUFFER_SIZE);
        fiftyoneDegreesProperty property =
            *(fiftyoneDegreesProperty*)fiftyoneDegreesPropertyGet(
                propertiesCollection, 0, &item, exception);
        fiftyoneDegreesList list;
        fiftyoneDegreesListInit(&list, 1);
        fiftyoneDegreesCollectionItem value;
        fiftyoneDegreesDataReset(&value.data);
        fiftyoneDegreesStringGet(
            helper.getState()->collection,
            helper.getState()->offsets[0],
            &value,
            exception);
        value.handle = NULL;
        fiftyoneDegreesListAdd(&list, &value);
        fiftyoneDegreesJson json {
            { buffer.data(), buffer.size(), nullptr, 0, 0, false },
            stringsCollection,
            &property,
            &list,
            exception,
            FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        };
        fiftyoneDegreesJsonDocumentStart(&json);
        fiftyoneDegreesJsonPropertyStart(&json);
        fiftyoneDegreesJsonPropertyValues(&json);
        fiftyoneDegreesJsonPropertyEnd(&json);
        fiftyoneDegreesJsonDocumentEnd(&json);
        EXPECT_TRUE(EXCEPTION_OKAY);
        EXPECT_EQ(
            "{\"Brightness\":\"a" + expected + "z\"}",
            std::string(buffer.data())) << "Character " << character;
        fiftyoneDegreesListFree(&list);
    }
}

// The size of a string counts its terminating null, so a string of size 1 is
// empty, and one of size 0 holds nothing at all. Both are written as an empty
// value, and what follows the string in memory is not.
TEST_F(JsonTests, emptyStringsWriteNothing) {
    for (const uint16_t size : { 0, 1 }) {
        FIFTYONE_DEGREES_EXCEPTION_CREATE;
        std::vector<char> buffer(BUFFER_SIZE);
        // In a block of its own, so that nothing after it can be read.
        const size_t blockBytes = sizeof(uint16_t) + size;
        byte * const block = (byte*)fiftyoneDegreesMalloc(blockBytes);
        memset(block, 0, blockBytes);
        memcpy(block, &size, sizeof(size));
        fiftyoneDegreesJson json {
            { buffer.data(), buffer.size(), nullptr, 0, 0, false },
            stringsCollection,
            fiftyoneDegreesPropertyGet(propertiesCollection, 0, &item, exception),
            NULL,
            exception,
            FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        };
        fiftyoneDegreesList values;
        fiftyoneDegreesListInit(&values, 1);
        fiftyoneDegreesCollectionItem value;
        fiftyoneDegreesDataReset(&value.data);
        value.data.ptr = block;
        value.handle = NULL;
        value.collection = stringsCollection;
        fiftyoneDegreesListAdd(&values, &value);
        json.values = &values;

        fiftyoneDegreesJsonDocumentStart(&json);
        fiftyoneDegreesJsonPropertyStart(&json);
        fiftyoneDegreesJsonPropertyValues(&json);
        fiftyoneDegreesJsonPropertyEnd(&json);
        fiftyoneDegreesJsonDocumentEnd(&json);

        EXPECT_TRUE(EXCEPTION_OKAY);
        EXPECT_STREQ("{\"Brightness\":\"\"}", buffer.data()) <<
            "Size " << size;
        EXPECT_FALSE(json.builder.full);
        fiftyoneDegreesListFree(&values);
        fiftyoneDegreesFree(block);
    }
}

TEST_F(JsonTests, unhappyPaths) {
    FIFTYONE_DEGREES_EXCEPTION_CREATE;
    fiftyoneDegreesStringBuilder builder {(char *)fiftyoneDegreesMalloc(BUFFER_SIZE), BUFFER_SIZE, nullptr, 0, 0, false};
    
    fiftyoneDegreesJson json {
        builder, /**< Output buffer */
        stringsCollection, /**< Collection of strings */
        NULL, /**< The property being added */
        NULL, /**< The values for the property */
        exception, /**< Exception */
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING, /**< Stored property type */
    };
    {
        EXCEPTION_CLEAR;
        fiftyoneDegreesJsonDocumentStart(&json);
        EXPECT_TRUE(EXCEPTION_OKAY);
        
        EXCEPTION_CLEAR;
        fiftyoneDegreesJsonPropertyStart(&json);
        EXPECT_TRUE(EXCEPTION_CHECK(FIFTYONE_DEGREES_STATUS_NULL_POINTER));
            
        EXCEPTION_CLEAR;
        fiftyoneDegreesJsonPropertyValues(&json);
        EXPECT_TRUE(EXCEPTION_CHECK(FIFTYONE_DEGREES_STATUS_NULL_POINTER));
    
        EXCEPTION_CLEAR;
        fiftyoneDegreesJsonPropertyEnd(&json);
        EXPECT_TRUE(EXCEPTION_CHECK(FIFTYONE_DEGREES_STATUS_NULL_POINTER));
        
        EXCEPTION_CLEAR;
        fiftyoneDegreesJsonDocumentEnd(&json);
        EXPECT_TRUE(EXCEPTION_OKAY);
        
        EXPECT_STREQ(builder.ptr, "{}");
    }
    
    fiftyoneDegreesFree(builder.ptr);
}
