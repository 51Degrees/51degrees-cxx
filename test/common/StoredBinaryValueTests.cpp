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

#include "../../src/common/fiftyone.h"
#include "../../src/common/string.h"
#include "Base.hpp"
#include "TestUtils_Pointers.hpp"
#include "FixedSizeCollection.hpp"
#include "../../src/common/collectionKeyTypes.h"
#include <cstdint>
#include <cstdlib>
#include <string>

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY
static void releaseFilePool(FilePool * const ptr) {
    if (ptr) {
        FilePoolRelease(ptr);
        delete ptr;
    }
}
using FilePoolPtr = std::unique_ptr<FilePool, decltype(&releaseFilePool)>;
using FileHandlePtr = std::unique_ptr<FileHandle, decltype(&FileHandleRelease)>;
#endif

typedef uint32_t Offset;
typedef std::vector<byte> ByteBuffer;

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY
static constexpr uint16_t requiredCollectionConcurrency = 11;

struct FileCollectionBox {
    fiftyoneDegreesCollectionConfig config = {
        false, // loaded
        0, // capacity
        requiredCollectionConcurrency, // concurrency
    };
    FileHandlePtr handle { nullptr, FileHandleRelease };
    CollectionPtr ptr { nullptr, freeCollection };
};
#endif

class StoredBinaryValues : public Base {
public:
    void SetUp() override;
    void TearDown() override;

    ByteBuffer rawStringsBuffer;
    byte *dataStart = nullptr;
    struct {
        Offset string1;
        Offset string2;
        Offset ipv4;
        Offset ipv6;
        Offset wkb;
        Offset shortValue;
        Offset floatValue;
        Offset intValue;
        Offset byteValue;
        Offset longValue;
        Offset longestValue;
    } offsets = {};

    // The payload lengths and point counts of the two values that are
    // longer than a signed 16 bit length can express.
    uint32_t longValuePoints = 2500;
    uint32_t longestValuePoints = 4095;
    size_t longValuePayload = 0;
    size_t longestValuePayload = 0;

#   ifndef FIFTYONE_DEGREES_MEMORY_ONLY
    struct FileProps {
        const uint16_t totalConcurrency = 2 * requiredCollectionConcurrency;
        FilePoolPtr pool { nullptr, releaseFilePool };
        CollectionHeader header = {};
    } file = {};
#   endif

    CollectionHeader header = {};
    struct {
        CollectionPtr memory { nullptr, freeCollection };
#       ifndef FIFTYONE_DEGREES_MEMORY_ONLY
        FileCollectionBox fileNoCache = {{ false, 0, requiredCollectionConcurrency }};
        FileCollectionBox fileCache = {
            {
                false,
                requiredCollectionConcurrency * requiredCollectionConcurrency,
                requiredCollectionConcurrency,
            }};
        FileCollectionBox fileLoadedNoCache = {{ true, 0, 0 }};
        FileCollectionBox fileLoadedCache = {{ true, requiredCollectionConcurrency, 0 }};
#       endif
    } collection;
};

static constexpr char string1_rawValueBytes[] = "\x12\0some-string-value";
static constexpr char string2_rawValueBytes[] = "\xE\0another-world";
static constexpr byte ipv4_rawValueBytes[] = {
    0x04, 0x00,
    0xD4, 0x0C, 0x00, 0x01,
};
static constexpr byte ipv6_rawValueBytes[] = {
    0x10, 0x00,
    0x20,0x01,0x0d,0xb8,
    0x85,0xa3,0x00,0x00,
    0x00,0x00,0x8a,0x2e,
    0x03,0x70,0x73,0x34,
};
static constexpr byte wkb_rawValueBytes[] = {
    0x15, 0x00,
    0x00,
    0x00, 0x00, 0x00, 0x01,
    0x40, 0x31, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x40, 0x8b, 0xe0, 0xc0, 0x00, 0x00, 0x00, 0x00,
};

static constexpr byte shortValue_rawValueBytes[] = {
    0x60, 0x60,
};
static constexpr int16_t shortValue_rawValue = 24672;
static constexpr double shortValue_azimuth = 135.53147984252449110385448774682;
static constexpr double shortValue_declination = 67.765739921262245551927243873409;

/*
 * How far an azimuth or declination read as a double may be from the expected
 * value, in degrees. A stored short gives steps of 180/32767 or 90/32767
 * degrees, so this is many orders of magnitude smaller than a step, and it is
 * larger than the rounding of a double. Some x86 builds keep the result of
 * the division at a greater precision than a double, so it can differ from
 * the expected value in its last bits.
 */
static constexpr double angleToleranceDegrees = 1e-9;

static constexpr byte floatValue_rawValueBytes[] = {
    0xCE, 0x2E, 0x88, 0x04,
};
static constexpr float floatValue_rawValue = 3.201642965935704e-36f;

static constexpr byte byteValue_rawValueBytes[] = {
    0x2f
};
static constexpr byte byteValue_rawValue = 0x2f;

static constexpr byte intValue_rawValueBytes[] = {
    0x65, 0x7A, 0x20, 0x52,
};
static constexpr int intValue_rawValue = 1377860197;

static CollectionPtr buildMemoryCollection(
    ByteBuffer &rawStringsBuffer,
    const uint16_t fileHeaderSize,
    const CollectionHeader &header) {
    byte * const ptr = rawStringsBuffer.data();
    fiftyoneDegreesMemoryReader reader = {
        ptr, // startByte
        ptr + fileHeaderSize, // current
        ptr + fileHeaderSize + header.length, // lastByte
        (FileOffset)header.length, // length
    };
    fiftyoneDegreesCollection * const collection = CollectionCreateFromMemory(
        &reader,
        header);
    CollectionPtr result(collection, freeCollection);
    return result;
}

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY
static const std::string fileNameValue =
    testProcessName("StoredBinaryValueTests_Data") + ".hex";
static const char *fileName = fileNameValue.c_str();

static void prepareFileProps(StoredBinaryValues::FileProps &fileProps) {
    EXCEPTION_CREATE;

    auto const pool = new FilePool();
    FilePoolInit(
        pool,
        fileName,
        fileProps.totalConcurrency,
        exception);
    EXCEPTION_THROW;
    fileProps.pool = FilePoolPtr(pool, releaseFilePool);
}

static void buildFileCollection(
    StoredBinaryValues::FileProps &fileProps,
    const CollectionHeader &header,
    FileCollectionBox &outBox) {
    EXCEPTION_CREATE;

    outBox.handle = FileHandlePtr(
        FileHandleGet(fileProps.pool.get(), exception),
        FileHandleRelease);
    EXCEPTION_THROW;

    fileProps.header = header;
    // fileProps.header = CollectionHeaderFromFile(
    //     outBox.handle->file,
    //     1,
    //     true);

    fiftyoneDegreesCollection * const collection = CollectionCreateFromFile(
        outBox.handle->file,
        fileProps.pool.get(),
        &outBox.config,
        fileProps.header,
        StoredBinaryValueRead);
    outBox.ptr = {collection, freeCollection};
}
#endif


// Appends a LINESTRING value of the given number of points to the buffer,
// with its length in front as an unsigned 16 bit number, and returns the
// offset it was written at. Used for values longer than a signed 16 bit
// length can express.
static Offset addLineStringValue(
    ByteBuffer &buffer,
    const size_t fileHeaderSize,
    const uint32_t points,
    size_t &payload) {
    const Offset offset = (Offset)(buffer.size() - fileHeaderSize);
    payload = 1 + 4 + 4 + (size_t)points * 16;
    const uint16_t storedLength = (uint16_t)payload;
    buffer.push_back((byte)(storedLength & 0xFF));
    buffer.push_back((byte)(storedLength >> 8));
    buffer.push_back(0); // big endian, as the WKB value above
    for (int i = 3; i >= 0; i--) {
        buffer.push_back((byte)((2u >> (i * 8)) & 0xFF)); // LINESTRING
    }
    for (int i = 3; i >= 0; i--) {
        buffer.push_back((byte)((points >> (i * 8)) & 0xFF));
    }
    for (uint32_t point = 0; point < points; point++) {
        const double coords[2] = {
            0.001 * (double)point,
            0.002 * (double)point,
        };
        for (int c = 0; c < 2; c++) {
            byte raw[sizeof(double)];
            memcpy(raw, &coords[c], sizeof(double));
            for (int i = (int)sizeof(double) - 1; i >= 0; i--) {
                buffer.push_back(raw[i]);
            }
        }
    }
    return offset;
}

void StoredBinaryValues::SetUp() {
    // add some junk into start to emulate file header
    const size_t fileHeaderSize = sizeof(uint32_t);
    rawStringsBuffer.assign(fileHeaderSize, 0);
    rawStringsBuffer.push_back(42);
    rawStringsBuffer.push_back(29);
    rawStringsBuffer.push_back(13);
    // add contents
#   define add_value_to_buffer(x) \
    offsets.x = (Offset)rawStringsBuffer.size() - fileHeaderSize; \
    for (size_t i = 0; i < sizeof(x##_rawValueBytes); i++) { \
        rawStringsBuffer.push_back(x##_rawValueBytes[i]); \
    }
    add_value_to_buffer(string1)
    add_value_to_buffer(string2)
    add_value_to_buffer(ipv4)
    add_value_to_buffer(ipv6)
    add_value_to_buffer(wkb)
    add_value_to_buffer(shortValue)
    add_value_to_buffer(floatValue)
    add_value_to_buffer(intValue)
    add_value_to_buffer(byteValue)
#   undef add_value_to_buffer

    // Values longer than a signed 16 bit length can express. The first is
    // the size a trimmed confidence area reaches, and the second is within
    // a few bytes of the largest an unsigned length can carry.
    offsets.longValue = addLineStringValue(
        rawStringsBuffer, fileHeaderSize, longValuePoints, longValuePayload);
    offsets.longestValue = addLineStringValue(
        rawStringsBuffer,
        fileHeaderSize,
        longestValuePoints,
        longestValuePayload);

    header = {
        fileHeaderSize, // startPosition
        (uint32_t)(rawStringsBuffer.size() - fileHeaderSize), // length
        (uint32_t)(rawStringsBuffer.size() - fileHeaderSize), // count
    };
    for (size_t i = 0; i < fileHeaderSize; i++) {
        rawStringsBuffer[i] = ((const byte*)&header.length)[i];
    }

    dataStart = rawStringsBuffer.data() + fileHeaderSize;
#   ifndef FIFTYONE_DEGREES_MEMORY_ONLY
    FileWrite(fileName, rawStringsBuffer.data(), rawStringsBuffer.size());
#   endif

    collection.memory = buildMemoryCollection(rawStringsBuffer, fileHeaderSize, header);
#   ifndef FIFTYONE_DEGREES_MEMORY_ONLY
    prepareFileProps(file);
    buildFileCollection(file, header, collection.fileNoCache);
    buildFileCollection(file, header, collection.fileCache);
    buildFileCollection(file, header, collection.fileLoadedNoCache);
    buildFileCollection(file, header, collection.fileLoadedCache);
#   endif
}

void StoredBinaryValues::TearDown() {
#   ifndef FIFTYONE_DEGREES_MEMORY_ONLY
    // The collections, their file handles and the file pool are freed first,
    // so that the file is closed before it is deleted.
    FileCollectionBox *const boxes[] = {
        &collection.fileNoCache,
        &collection.fileCache,
        &collection.fileLoadedNoCache,
        &collection.fileLoadedCache,
    };
    for (FileCollectionBox *const box : boxes) {
        box->ptr.reset();
        box->handle.reset();
    }
    file.pool.reset();
    EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS, FileDelete(fileName)) <<
        "The file " << fileName << " was not deleted.";
#   endif
}


// ============== StoredBinaryValueGet (from memory) ==============


TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String1_Direct_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const fiftyoneDegreesCollectionKey key {
        { offsets.string1 },
        CollectionKeyType_String,
    };
    auto * const value = (String *)collection.memory->get(
        collection.memory.get(),
        &key,
        *item,
        exception);
    ASSERT_EQ(dataStart + offsets.string1, (byte *)value);
    ASSERT_EQ(sizeof(string1_rawValueBytes) - 2, (uint16_t)value->size);
    for (size_t i = 0; i < sizeof(string1_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string1_rawValueBytes[i + 2], (&value->value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String1_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.string1,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        *item,
        exception);
    ASSERT_EQ(dataStart + offsets.string1, (byte *)value);
    ASSERT_EQ(sizeof(string1_rawValueBytes) - 2, (uint16_t)value->stringValue.size);
    for (size_t i = 0; i < sizeof(string1_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string1_rawValueBytes[i + 2], (&value->stringValue.value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String2_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.string2,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        *item,
        exception);
    ASSERT_EQ(dataStart + offsets.string2, (byte *)value);
    ASSERT_EQ(sizeof(string2_rawValueBytes) - 2, (uint16_t)value->stringValue.size);
    for (size_t i = 0; i < sizeof(string2_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string2_rawValueBytes[i + 2], (&value->stringValue.value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_IPv4_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.ipv4,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    ASSERT_EQ(dataStart + offsets.ipv4, (byte *)value);
    ASSERT_EQ(sizeof(ipv4_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(ipv4_rawValueBytes) - 2; i++) {
        ASSERT_EQ(ipv4_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_IPv6_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.ipv6,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    ASSERT_EQ(dataStart + offsets.ipv6, (byte *)value);
    ASSERT_EQ(sizeof(ipv6_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(ipv6_rawValueBytes) - 2; i++) {
        ASSERT_EQ(ipv6_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_WKB_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.wkb,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    ASSERT_EQ(dataStart + offsets.wkb, (byte *)value);
    ASSERT_EQ(sizeof(wkb_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(wkb_rawValueBytes) - 2; i++) {
        ASSERT_EQ(wkb_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Azimuth_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.shortValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
        *item,
        exception);
    ASSERT_EQ(dataStart + offsets.shortValue, (byte *)value);
    for (size_t i = 0; i < sizeof(shortValue_rawValueBytes); i++) {
        ASSERT_EQ(shortValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(shortValue_rawValue, value->shortValue);
    ASSERT_NEAR(shortValue_azimuth, StoredBinaryValueToDoubleOrDefault(
        value,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
        0),
        angleToleranceDegrees);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Declination_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.shortValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        *item,
        exception);
    ASSERT_EQ(dataStart + offsets.shortValue, (byte *)value);
    for (size_t i = 0; i < sizeof(shortValue_rawValueBytes); i++) {
        ASSERT_EQ(shortValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(shortValue_rawValue, value->shortValue);
    ASSERT_NEAR(shortValue_declination, StoredBinaryValueToDoubleOrDefault(
        value,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        0),
        angleToleranceDegrees);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Float_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.floatValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        *item,
        exception);
    ASSERT_EQ(dataStart + offsets.floatValue, (byte *)value);
    for (size_t i = 0; i < sizeof(floatValue_rawValueBytes); i++) {
        ASSERT_EQ(floatValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(floatValue_rawValue, FLOAT_TO_NATIVE(value->floatValue));
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Integer_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.intValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        *item,
        exception);
    ASSERT_EQ(dataStart + offsets.intValue, (byte *)value);
    for (size_t i = 0; i < sizeof(intValue_rawValueBytes); i++) {
        ASSERT_EQ(intValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(intValue_rawValue, value->intValue);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Byte_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.byteValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_BYTE,
        *item,
        exception);
    ASSERT_EQ(dataStart + offsets.byteValue, (byte*)value);
    for (size_t i = 0; i < sizeof(byteValue_rawValueBytes); i++) {
        ASSERT_EQ(byteValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(byteValue_rawValue, value->byteValue);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Object_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.intValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_OBJECT,
        *item,
        exception);
    // In-Memory collection does NOT care about property type
    // => no exception
    ASSERT_TRUE(EXCEPTION_OKAY);
    ASSERT_EQ(dataStart + offsets.intValue, (byte *)value);
    for (size_t i = 0; i < sizeof(intValue_rawValueBytes); i++) {
        ASSERT_EQ(intValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(intValue_rawValue, value->intValue);
}


// ========== 289 review coverage: StoredBinaryValueToText ==========
// Added for PR 289 (IP Intelligence value text through a string builder). The
// readers 289 changes reach fiftyoneDegreesStoredBinaryValueToText, which the
// tests above do not cover (they only read with StoredBinaryValueGet). These
// pass at rc and at rc with 289 merged.

// A null value is rejected with NULL_POINTER, whatever type is asked for, and
// nothing is written. Checks the status code only, not the message text.
TEST(StoredBinaryValueToText289, NullValueGivesNullPointer) {
    EXCEPTION_CREATE;
    char buffer[64];
    char* const text = StoredBinaryValueToText(
        nullptr,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        0,
        buffer,
        sizeof(buffer),
        exception);
    EXPECT_EQ(nullptr, text);
    EXPECT_FALSE(EXCEPTION_OKAY);
    EXPECT_EQ(FIFTYONE_DEGREES_STATUS_NULL_POINTER, exception->status);
}

// Builds a STRING StoredBinaryValue of the given content into storage, laid out
// as the stored form is: a uint16 size (which counts the terminating NUL)
// followed by the content bytes and a NUL. The content may hold any bytes.
static const fiftyoneDegreesStoredBinaryValue* makeStringStoredValue(
    ByteBuffer& storage, const std::string& content) {
    const uint16_t size = (uint16_t)(content.size() + 1);
    storage.clear();
    storage.push_back((byte)(size & 0xFF));
    storage.push_back((byte)(size >> 8));
    for (const char c : content) {
        storage.push_back((byte)c);
    }
    storage.push_back(0);
    return (const fiftyoneDegreesStoredBinaryValue*)storage.data();
}

// A string value is written to the buffer when it fits and to the heap when it
// does not, and the text is the same bytes either way. The heap path is the one
// 289 adds and the one the readers above never exercise: a reader that cut the
// text at the stack buffer would pass every test above but fail here.
TEST(StoredBinaryValueToText289, StringBufferAndHeapPaths) {
    const size_t bufferBytes = 128;
    const size_t lengths[] = { 0, 1, 100, 127, 128, 129, 200 };
    for (const size_t n : lengths) {
        EXCEPTION_CREATE;
        const std::string content(n, 'x');
        ByteBuffer storage;
        const StoredBinaryValue* const value =
            makeStringStoredValue(storage, content);
        char buffer[bufferBytes];
        char* const text = StoredBinaryValueToText(
            value, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING, 0,
            buffer, sizeof(buffer), exception);
        ASSERT_TRUE(EXCEPTION_OKAY) << "n=" << n;
        ASSERT_NE(nullptr, text) << "n=" << n;
        EXPECT_EQ(content, std::string(text)) << "n=" << n;
        if (text != buffer) {
            // Written to the heap, so it must be freed.
            Free(text);
        }
    }
    // A short value uses the caller's buffer; a value longer than the buffer is
    // put on the heap, so the two paths are both proven above.
    {
        EXCEPTION_CREATE;
        ByteBuffer shortStorage, longStorage;
        char buffer[bufferBytes];
        char* const shortText = StoredBinaryValueToText(
            makeStringStoredValue(shortStorage, std::string(1, 'a')),
            FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING, 0,
            buffer, sizeof(buffer), exception);
        EXPECT_EQ(buffer, shortText) << "a short value should use the buffer";
        char* const longText = StoredBinaryValueToText(
            makeStringStoredValue(longStorage, std::string(bufferBytes * 2, 'a')),
            FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING, 0,
            buffer, sizeof(buffer), exception);
        EXPECT_NE(buffer, longText) << "a long value should use the heap";
        if (longText != nullptr && longText != buffer) {
            Free(longText);
        }
    }
}

// A multi-byte UTF-8 value is carried through byte for byte.
TEST(StoredBinaryValueToText289, Utf8ValueBytesArePreserved) {
    EXCEPTION_CREATE;
    const std::string content = "caf\xC3\xA9 \xE2\x86\x92 \xF0\x9F\x8C\x8D";
    ByteBuffer storage;
    const StoredBinaryValue* const value =
        makeStringStoredValue(storage, content);
    char buffer[128];
    char* const text = StoredBinaryValueToText(
        value, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING, 0,
        buffer, sizeof(buffer), exception);
    ASSERT_TRUE(EXCEPTION_OKAY);
    ASSERT_NE(nullptr, text);
    EXPECT_EQ(content, std::string(text));
    if (text != buffer) {
        Free(text);
    }
}


#ifndef FIFTYONE_DEGREES_MEMORY_ONLY


// ============== StoredBinaryValueGet (from file loaded no cache) ==============


TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String1_Direct_FromFileLoadedNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const fiftyoneDegreesCollectionKey key {
        { offsets.string1 },
        CollectionKeyType_String,
    };
    auto * const value = (String *)collection.fileLoadedNoCache.ptr->get(
        collection.fileLoadedNoCache.ptr.get(),
        &key,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    ASSERT_EQ(sizeof(string1_rawValueBytes) - 2, (uint16_t)value->size);
    for (size_t i = 0; i < sizeof(string1_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string1_rawValueBytes[i + 2], (&value->value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String1_FromFileLoadedNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedNoCache.ptr.get(),
        offsets.string1,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    ASSERT_EQ(sizeof(string1_rawValueBytes) - 2, (uint16_t)value->stringValue.size);
    for (size_t i = 0; i < sizeof(string1_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string1_rawValueBytes[i + 2], (&value->stringValue.value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String2_FromFileLoadedNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedNoCache.ptr.get(),
        offsets.string2,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    ASSERT_EQ(sizeof(string2_rawValueBytes) - 2, (uint16_t)value->stringValue.size);
    for (size_t i = 0; i < sizeof(string2_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string2_rawValueBytes[i + 2], (&value->stringValue.value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_IPv4_FromFileLoadedNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedNoCache.ptr.get(),
        offsets.ipv4,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    ASSERT_EQ(sizeof(ipv4_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(ipv4_rawValueBytes) - 2; i++) {
        ASSERT_EQ(ipv4_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_IPv6_FromFileLoadedNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedNoCache.ptr.get(),
        offsets.ipv6,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    ASSERT_EQ(sizeof(ipv6_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(ipv6_rawValueBytes) - 2; i++) {
        ASSERT_EQ(ipv6_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_WKB_FromFileLoadedNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedNoCache.ptr.get(),
        offsets.wkb,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    ASSERT_EQ(sizeof(wkb_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(wkb_rawValueBytes) - 2; i++) {
        ASSERT_EQ(wkb_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Azimuth_FromFileLoadedNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedNoCache.ptr.get(),
        offsets.shortValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    for (size_t i = 0; i < sizeof(shortValue_rawValueBytes); i++) {
        ASSERT_EQ(shortValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(shortValue_rawValue, value->shortValue);
    ASSERT_NEAR(shortValue_azimuth, StoredBinaryValueToDoubleOrDefault(
        value,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
        0),
        angleToleranceDegrees);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Declination_FromFileLoadedNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedNoCache.ptr.get(),
        offsets.shortValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    for (size_t i = 0; i < sizeof(shortValue_rawValueBytes); i++) {
        ASSERT_EQ(shortValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(shortValue_rawValue, value->shortValue);
    ASSERT_NEAR(shortValue_declination, StoredBinaryValueToDoubleOrDefault(
        value,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        0),
        angleToleranceDegrees);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Float_FromFileLoadedNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedNoCache.ptr.get(),
        offsets.floatValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    for (size_t i = 0; i < sizeof(floatValue_rawValueBytes); i++) {
        ASSERT_EQ(floatValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(floatValue_rawValue, FLOAT_TO_NATIVE(value->floatValue));
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Integer_FromFileLoadedNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedNoCache.ptr.get(),
        offsets.intValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    for (size_t i = 0; i < sizeof(intValue_rawValueBytes); i++) {
        ASSERT_EQ(intValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(intValue_rawValue, value->intValue);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Byte_FromFileLoadedNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedNoCache.ptr.get(),
        offsets.byteValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_BYTE,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    for (size_t i = 0; i < sizeof(byteValue_rawValueBytes); i++) {
        ASSERT_EQ(byteValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(byteValue_rawValue, value->byteValue);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Object_FromFileLoadedNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedNoCache.ptr.get(),
        offsets.intValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_OBJECT,
        *item,
        exception);
    // In-Memory collection does NOT care about property type
    // => no exception
    ASSERT_TRUE(EXCEPTION_OKAY);
    ASSERT_EQ(0u, item->data.allocated);
    for (size_t i = 0; i < sizeof(intValue_rawValueBytes); i++) {
        ASSERT_EQ(intValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(intValue_rawValue, value->intValue);
}


// ============== StoredBinaryValueGet (from file loaded cache) ==============


TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String1_Direct_FromFileLoadedCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const fiftyoneDegreesCollectionKey key {
        { offsets.string1 },
        CollectionKeyType_String,
    };
    auto * const value = (String *)collection.fileLoadedCache.ptr->get(
        collection.fileLoadedCache.ptr.get(),
        &key,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    ASSERT_EQ(sizeof(string1_rawValueBytes) - 2, (uint16_t)value->size);
    for (size_t i = 0; i < sizeof(string1_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string1_rawValueBytes[i + 2], (&value->value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String1_FromFileLoadedCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedCache.ptr.get(),
        offsets.string1,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    ASSERT_EQ(sizeof(string1_rawValueBytes) - 2, (uint16_t)value->stringValue.size);
    for (size_t i = 0; i < sizeof(string1_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string1_rawValueBytes[i + 2], (&value->stringValue.value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String2_FromFileLoadedCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedCache.ptr.get(),
        offsets.string2,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    ASSERT_EQ(sizeof(string2_rawValueBytes) - 2, (uint16_t)value->stringValue.size);
    for (size_t i = 0; i < sizeof(string2_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string2_rawValueBytes[i + 2], (&value->stringValue.value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_IPv4_FromFileLoadedCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedCache.ptr.get(),
        offsets.ipv4,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    ASSERT_EQ(sizeof(ipv4_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(ipv4_rawValueBytes) - 2; i++) {
        ASSERT_EQ(ipv4_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_IPv6_FromFileLoadedCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedCache.ptr.get(),
        offsets.ipv6,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    ASSERT_EQ(sizeof(ipv6_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(ipv6_rawValueBytes) - 2; i++) {
        ASSERT_EQ(ipv6_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_WKB_FromFileLoadedCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedCache.ptr.get(),
        offsets.wkb,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    ASSERT_EQ(sizeof(wkb_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(wkb_rawValueBytes) - 2; i++) {
        ASSERT_EQ(wkb_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Azimuth_FromFileLoadedCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedCache.ptr.get(),
        offsets.shortValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    for (size_t i = 0; i < sizeof(shortValue_rawValueBytes); i++) {
        ASSERT_EQ(shortValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(shortValue_rawValue, value->shortValue);
    ASSERT_NEAR(shortValue_azimuth, StoredBinaryValueToDoubleOrDefault(
        value,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
        0),
        angleToleranceDegrees);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Declination_FromFileLoadedCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedCache.ptr.get(),
        offsets.shortValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    for (size_t i = 0; i < sizeof(shortValue_rawValueBytes); i++) {
        ASSERT_EQ(shortValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(shortValue_rawValue, value->shortValue);
    ASSERT_NEAR(shortValue_declination, StoredBinaryValueToDoubleOrDefault(
        value,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        0),
        angleToleranceDegrees);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Float_FromFileLoadedCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedCache.ptr.get(),
        offsets.floatValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    for (size_t i = 0; i < sizeof(floatValue_rawValueBytes); i++) {
        ASSERT_EQ(floatValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(floatValue_rawValue, FLOAT_TO_NATIVE(value->floatValue));
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Integer_FromFileLoadedCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedCache.ptr.get(),
        offsets.intValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    for (size_t i = 0; i < sizeof(intValue_rawValueBytes); i++) {
        ASSERT_EQ(intValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(intValue_rawValue, value->intValue);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Byte_FromFileLoadedCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedCache.ptr.get(),
        offsets.byteValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_BYTE,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(0u, item->data.allocated);
    for (size_t i = 0; i < sizeof(byteValue_rawValueBytes); i++) {
        ASSERT_EQ(byteValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(byteValue_rawValue, value->byteValue);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Object_FromFileLoadedCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedCache.ptr.get(),
        offsets.intValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_OBJECT,
        *item,
        exception);
    // In-Memory collection does NOT care about property type
    // => no exception
    ASSERT_TRUE(EXCEPTION_OKAY);
    ASSERT_EQ(0u, item->data.allocated);
    for (size_t i = 0; i < sizeof(intValue_rawValueBytes); i++) {
        ASSERT_EQ(intValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(intValue_rawValue, value->intValue);
}


// ============== StoredBinaryValueGet (from file cache) ==============


TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String1_Direct_FromFileCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const fiftyoneDegreesCollectionKey key {
        { offsets.string1 },
        CollectionKeyType_String,
    };
    auto * const value = (String *)collection.fileCache.ptr->get(
        collection.fileCache.ptr.get(),
        &key,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(string1_rawValueBytes), item->data.allocated);
    ASSERT_EQ(sizeof(string1_rawValueBytes) - 2, (uint16_t)value->size);
    for (size_t i = 0; i < sizeof(string1_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string1_rawValueBytes[i + 2], (&value->value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String1_FromFileCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileCache.ptr.get(),
        offsets.string1,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(string1_rawValueBytes), item->data.allocated);
    ASSERT_EQ(sizeof(string1_rawValueBytes) - 2, (uint16_t)value->stringValue.size);
    for (size_t i = 0; i < sizeof(string1_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string1_rawValueBytes[i + 2], (&value->stringValue.value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String2_FromFileCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileCache.ptr.get(),
        offsets.string2,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(string2_rawValueBytes), item->data.allocated);
    ASSERT_EQ(sizeof(string2_rawValueBytes) - 2, (uint16_t)value->stringValue.size);
    for (size_t i = 0; i < sizeof(string2_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string2_rawValueBytes[i + 2], (&value->stringValue.value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_IPv4_FromFileCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileCache.ptr.get(),
        offsets.ipv4,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(ipv4_rawValueBytes), item->data.allocated);
    ASSERT_EQ(sizeof(ipv4_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(ipv4_rawValueBytes) - 2; i++) {
        ASSERT_EQ(ipv4_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_IPv6_FromFileCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileCache.ptr.get(),
        offsets.ipv6,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(ipv6_rawValueBytes), item->data.allocated);
    ASSERT_EQ(sizeof(ipv6_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(ipv6_rawValueBytes) - 2; i++) {
        ASSERT_EQ(ipv6_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_WKB_FromFileCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileCache.ptr.get(),
        offsets.wkb,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(wkb_rawValueBytes), item->data.allocated);
    ASSERT_EQ(sizeof(wkb_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(wkb_rawValueBytes) - 2; i++) {
        ASSERT_EQ(wkb_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Azimuth_FromFileCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileCache.ptr.get(),
        offsets.shortValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(shortValue_rawValueBytes), item->data.allocated);
    for (size_t i = 0; i < sizeof(shortValue_rawValueBytes); i++) {
        ASSERT_EQ(shortValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(shortValue_rawValue, value->shortValue);
    ASSERT_NEAR(shortValue_azimuth, StoredBinaryValueToDoubleOrDefault(
        value,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
        0),
        angleToleranceDegrees);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Declination_FromFileCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileCache.ptr.get(),
        offsets.shortValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(shortValue_rawValueBytes), item->data.allocated);
    for (size_t i = 0; i < sizeof(shortValue_rawValueBytes); i++) {
        ASSERT_EQ(shortValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(shortValue_rawValue, value->shortValue);
    ASSERT_NEAR(shortValue_declination, StoredBinaryValueToDoubleOrDefault(
        value,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        0),
        angleToleranceDegrees);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Float_FromFileCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileCache.ptr.get(),
        offsets.floatValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(floatValue_rawValueBytes), item->data.allocated);
    for (size_t i = 0; i < sizeof(floatValue_rawValueBytes); i++) {
        ASSERT_EQ(floatValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(floatValue_rawValue, FLOAT_TO_NATIVE(value->floatValue));
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Integer_FromFileCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileCache.ptr.get(),
        offsets.intValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(intValue_rawValueBytes), item->data.allocated);
    for (size_t i = 0; i < sizeof(intValue_rawValueBytes); i++) {
        ASSERT_EQ(intValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(intValue_rawValue, value->intValue);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Byte_FromFileCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileCache.ptr.get(),
        offsets.byteValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_BYTE,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(byteValue_rawValueBytes), item->data.allocated);
    for (size_t i = 0; i < sizeof(byteValue_rawValueBytes); i++) {
        ASSERT_EQ(byteValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(byteValue_rawValue, value->byteValue);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Object_FromFileCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileCache.ptr.get(),
        offsets.intValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_OBJECT,
        *item,
        exception);
    ASSERT_FALSE(EXCEPTION_OKAY);
    ASSERT_EQ(UNSUPPORTED_STORED_VALUE_TYPE, exception->status);
    ASSERT_FALSE(value);
}


// ============== StoredBinaryValueGet (from file no cache) ==============


TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String1_Direct_FromFileNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const fiftyoneDegreesCollectionKey key {
        { offsets.string1 },
        CollectionKeyType_String,
    };
    auto * const value = (String *)collection.fileNoCache.ptr->get(
        collection.fileNoCache.ptr.get(),
        &key,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(string1_rawValueBytes), item->data.allocated);
    ASSERT_EQ(sizeof(string1_rawValueBytes) - 2, (uint16_t)value->size);
    for (size_t i = 0; i < sizeof(string1_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string1_rawValueBytes[i + 2], (&value->value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String1_FromFileNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileNoCache.ptr.get(),
        offsets.string1,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(string1_rawValueBytes), item->data.allocated);
    ASSERT_EQ(sizeof(string1_rawValueBytes) - 2, (uint16_t)value->stringValue.size);
    for (size_t i = 0; i < sizeof(string1_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string1_rawValueBytes[i + 2], (&value->stringValue.value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_String2_FromFileNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileNoCache.ptr.get(),
        offsets.string2,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(string2_rawValueBytes), item->data.allocated);
    ASSERT_EQ(sizeof(string2_rawValueBytes) - 2, (uint16_t)value->stringValue.size);
    for (size_t i = 0; i < sizeof(string2_rawValueBytes) - 2; i++) {
        ASSERT_EQ(string2_rawValueBytes[i + 2], (&value->stringValue.value)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_IPv4_FromFileNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileNoCache.ptr.get(),
        offsets.ipv4,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(ipv4_rawValueBytes), item->data.allocated);
    ASSERT_EQ(sizeof(ipv4_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(ipv4_rawValueBytes) - 2; i++) {
        ASSERT_EQ(ipv4_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_IPv6_FromFileNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileNoCache.ptr.get(),
        offsets.ipv6,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(ipv6_rawValueBytes), item->data.allocated);
    ASSERT_EQ(sizeof(ipv6_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(ipv6_rawValueBytes) - 2; i++) {
        ASSERT_EQ(ipv6_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_WKB_FromFileNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileNoCache.ptr.get(),
        offsets.wkb,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(wkb_rawValueBytes), item->data.allocated);
    ASSERT_EQ(sizeof(wkb_rawValueBytes) - 2, (uint16_t)value->byteArrayValue.size);
    for (size_t i = 0; i < sizeof(wkb_rawValueBytes) - 2; i++) {
        ASSERT_EQ(wkb_rawValueBytes[i + 2], (&value->byteArrayValue.firstByte)[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Azimuth_FromFileNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileNoCache.ptr.get(),
        offsets.shortValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(shortValue_rawValueBytes), item->data.allocated);
    for (size_t i = 0; i < sizeof(shortValue_rawValueBytes); i++) {
        ASSERT_EQ(shortValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(shortValue_rawValue, value->shortValue);
    ASSERT_NEAR(shortValue_azimuth, StoredBinaryValueToDoubleOrDefault(
        value,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
        0),
        angleToleranceDegrees);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Declination_FromFileNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileNoCache.ptr.get(),
        offsets.shortValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(shortValue_rawValueBytes), item->data.allocated);
    for (size_t i = 0; i < sizeof(shortValue_rawValueBytes); i++) {
        ASSERT_EQ(shortValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(shortValue_rawValue, value->shortValue);
    ASSERT_NEAR(shortValue_declination, StoredBinaryValueToDoubleOrDefault(
        value,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        0),
        angleToleranceDegrees);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Float_FromFileNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileNoCache.ptr.get(),
        offsets.floatValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(floatValue_rawValueBytes), item->data.allocated);
    for (size_t i = 0; i < sizeof(floatValue_rawValueBytes); i++) {
        ASSERT_EQ(floatValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(floatValue_rawValue, FLOAT_TO_NATIVE(value->floatValue));
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Integer_FromFileNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileNoCache.ptr.get(),
        offsets.intValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(intValue_rawValueBytes), item->data.allocated);
    for (size_t i = 0; i < sizeof(intValue_rawValueBytes); i++) {
        ASSERT_EQ(intValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(intValue_rawValue, value->intValue);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Byte_FromFileNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileNoCache.ptr.get(),
        offsets.byteValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_BYTE,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(sizeof(byteValue_rawValueBytes), item->data.allocated);
    for (size_t i = 0; i < sizeof(byteValue_rawValueBytes); i++) {
        ASSERT_EQ(byteValue_rawValueBytes[i], ((const byte *)value)[i]);
    }
    ASSERT_EQ(byteValue_rawValue, value->byteValue);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_Object_FromFileNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileNoCache.ptr.get(),
        offsets.intValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_OBJECT,
        *item,
        exception);
    ASSERT_FALSE(EXCEPTION_OKAY);
    ASSERT_EQ(UNSUPPORTED_STORED_VALUE_TYPE, exception->status);
    ASSERT_FALSE(value);
}


#endif


// ============== StoredBinaryValueToIntOrDefault ==============


TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_String_DoubleZero) {
    const char rawBytes[] = { 3, 0, '0', '0', 0 };
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        -1);
    EXPECT_EQ(0, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_String_x7) {
    const char rawBytes[] = { 3, 0, 'x', '7', 0 };
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        -1);
    EXPECT_EQ(0, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_String_7x4) {
    const char rawBytes[] = { 4, 0, '7', 'x', '4', 0 };
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        -1);
    EXPECT_EQ(7, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_String_15) {
    const char rawBytes[] = { 3, 0, '1', '5', 0 };
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        -1);
    EXPECT_EQ(15, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_String_minus827) {
    const char rawBytes[] = { 5, 0, '-', '8', '2', '7', 0 };
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        -1);
    EXPECT_EQ(-827, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_String_3_95) {
    const char rawBytes[] = { 5, 0, '3', '.', '9', '5', 0 };
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        -1);
    EXPECT_EQ(3, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_Byte_0) {
    const byte rawByte = 0;
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)&rawByte,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_BYTE,
        -1);
    EXPECT_EQ(0, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_Byte_7) {
    const byte rawByte = 7;
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)&rawByte,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_BYTE,
        -1);
    EXPECT_EQ(7, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_Integer_0) {
    const char rawBytes[] = { 0, 0, 0, 0 };
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        -1);
    EXPECT_EQ(0, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_Integer_Positive) {
    const unsigned char rawBytes[] = { 0x50, 0xBE, 0x09, 0x1B };
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        -1);
    EXPECT_EQ(453623376, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_Integer_Negative) {
    const unsigned char rawBytes[] = { 0xB0, 0x41, 0xF6, 0xE4 };
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        -1);
    EXPECT_EQ(-453623376, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_Float_Zero) {
    const unsigned char rawBytes[] = { 0, 0, 0, 0 }; // 0.0
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        -1);
    EXPECT_EQ(0, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_Float_Positive) {
    const unsigned char rawBytes[] = { 0xCD, 0x5A, 0x34, 0x43 };
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        -1);
    EXPECT_EQ(180, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_Float_LargePositive) {
    const unsigned char rawBytes[] = { 0x5F, 0x43, 0xC2, 0x47 };
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        -1);
    EXPECT_EQ(99462, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_Float_Negative) {
    const unsigned char rawBytes[] = { 0x9E, 0x86, 0x90, 0xC2 };
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        -1);
    EXPECT_EQ(-72, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_Float_LargeNegative) {
    const unsigned char rawBytes[] = { 0xA6, 0x0B, 0xA0, 0xC7 };
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        -1);
    EXPECT_EQ(-81943, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_Azimuth) {
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)shortValue_rawValueBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
        -1);
    EXPECT_EQ((int)shortValue_azimuth, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_Declination) {
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)shortValue_rawValueBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        -1);
    EXPECT_EQ((int)shortValue_declination, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_Default_minus1) {
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)shortValue_rawValueBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_OBJECT,
        -1);
    EXPECT_EQ(-1, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToInt_Default_542) {
    const int result = StoredBinaryValueToIntOrDefault(
        (const StoredBinaryValue *)shortValue_rawValueBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_OBJECT,
        542);
    EXPECT_EQ(542, result);
}


// ============== StoredBinaryValueToDoubleOrDefault ==============


TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_String_DoubleZero) {
    const char rawBytes[] = { 3, 0, '0', '0', 0 };
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        -1);
    EXPECT_EQ(0, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_String_x7) {
    const char rawBytes[] = { 3, 0, 'x', '7', 0 };
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        -1);
    EXPECT_EQ(0, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_String_7x4) {
    const char rawBytes[] = { 4, 0, '7', 'x', '4', 0 };
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        -1);
    EXPECT_EQ(7, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_String_15) {
    const char rawBytes[] = { 3, 0, '1', '5', 0 };
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        -1);
    EXPECT_EQ(15, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_String_minus827) {
    const char rawBytes[] = { 5, 0, '-', '8', '2', '7', 0 };
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        -1);
    EXPECT_EQ(-827, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_String_3_95) {
    const char rawBytes[] = { 5, 0, '3', '.', '9', '5', 0 };
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        -1);
    EXPECT_EQ(3.95, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_Byte_0) {
    const byte rawByte = 0;
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)&rawByte,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_BYTE,
        -1);
    EXPECT_EQ(0, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_Byte_7) {
    const byte rawByte = 7;
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)&rawByte,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_BYTE,
        -1);
    EXPECT_EQ(7, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_Integer_0) {
    const char rawBytes[] = { 0, 0, 0, 0 };
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        -1);
    EXPECT_EQ(0, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_Integer_Positive) {
    const unsigned char rawBytes[] = { 0x50, 0xBE, 0x09, 0x1B };
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        -1);
    EXPECT_EQ(453623376, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_Integer_Negative) {
    const unsigned char rawBytes[] = { 0xB0, 0x41, 0xF6, 0xE4 };
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        -1);
    EXPECT_EQ(-453623376, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_Float_Zero) {
    const unsigned char rawBytes[] = { 0, 0, 0, 0 }; // 0.0
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        -1);
    EXPECT_EQ(0, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_Float_Positive) {
    const unsigned char rawBytes[] = { 0xCD, 0x5A, 0x34, 0x43 };
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        -1);
    EXPECT_EQ(180.3546905517578125, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_Float_LargePositive) {
    const unsigned char rawBytes[] = { 0x5F, 0x43, 0xC2, 0x47 };
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        -1);
    EXPECT_EQ(99462.7421875, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_Float_Negative) {
    const unsigned char rawBytes[] = { 0x9E, 0x86, 0x90, 0xC2 };
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        -1);
    EXPECT_EQ(-72.2629241943359375, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_Float_LargeNegative) {
    const unsigned char rawBytes[] = { 0xA6, 0x0B, 0xA0, 0xC7 };
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        -1);
    EXPECT_EQ(-81943.296875, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_Azimuth) {
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)shortValue_rawValueBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
        -1);
    EXPECT_NEAR(shortValue_azimuth, result, angleToleranceDegrees);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_Declination) {
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)shortValue_rawValueBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        -1);
    EXPECT_NEAR(shortValue_declination, result, angleToleranceDegrees);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_Default_minus1) {
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)shortValue_rawValueBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_OBJECT,
        -1);
    EXPECT_EQ(-1, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToDouble_Default_54_2) {
    const double result = StoredBinaryValueToDoubleOrDefault(
        (const StoredBinaryValue *)shortValue_rawValueBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_OBJECT,
        54.2);
    EXPECT_EQ(54.2, result);
}


// ============== StoredBinaryValueToBoolOrDefault ==============


TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_String_True) {
    const char rawBytes[] = { 5, 0, 't', 'r', 'u', 'e', 0 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        false);
    EXPECT_EQ(false, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_String_TrueCapitalized) {
    const char rawBytes[] = { 5, 0, 'T', 'r', 'u', 'e', 0 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        false);
    EXPECT_EQ(true, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_String_TrueAllCaps) {
    const char rawBytes[] = { 5, 0, 'T', 'R', 'U', 'E', 0 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        false);
    EXPECT_EQ(false, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_String_TrueMixed) {
    const char rawBytes[] = { 5, 0, 't', 'R', 'U', 'e', 0 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        false);
    EXPECT_EQ(false, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_String_Trueish) {
    const char rawBytes[] = { 8, 0, 't', 'r', 'u', 'e', 'i', 's', 'h', 0 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        false);
    EXPECT_EQ(false, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_String_DoubleZero) {
    const char rawBytes[] = { 3, 0, '0', '0', 0 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        false);
    EXPECT_EQ(false, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_String_x7) {
    const char rawBytes[] = { 3, 0, 'x', '7', 0 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        false);
    EXPECT_EQ(false, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_String_7x4) {
    const char rawBytes[] = { 4, 0, '7', 'x', '4', 0 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        false);
    EXPECT_EQ(false, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_String_15) {
    const char rawBytes[] = { 3, 0, '1', '5', 0 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        false);
    EXPECT_EQ(false, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_String_minus827) {
    const char rawBytes[] = { 5, 0, '-', '8', '2', '7', 0 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        false);
    EXPECT_EQ(false, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_String_3_95) {
    const char rawBytes[] = { 5, 0, '3', '.', '9', '5', 0 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        false);
    EXPECT_EQ(false, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_Integer_0) {
    const char rawBytes[] = { 0, 0, 0, 0 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        false);
    EXPECT_EQ(false, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_Byte_0) {
    const byte rawByte = 0;
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)&rawByte,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_BYTE,
        false);
    EXPECT_EQ(false, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_Byte_7) {
    const byte rawByte = 7;
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)&rawByte,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_BYTE,
        false);
    EXPECT_EQ(true, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_Integer_Positive) {
    const unsigned char rawBytes[] = { 0x50, 0xBE, 0x09, 0x1B };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        false);
    EXPECT_EQ(true, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_Integer_Negative) {
    const unsigned char rawBytes[] = { 0xB0, 0x41, 0xF6, 0xE4 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        false);
    EXPECT_EQ(true, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_Float_Zero) {
    const unsigned char rawBytes[] = { 0, 0, 0, 0 }; // 0.0
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        false);
    EXPECT_EQ(false, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_Float_Positive) {
    const unsigned char rawBytes[] = { 0xCD, 0x5A, 0x34, 0x43 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        false);
    EXPECT_EQ(true, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_Float_LargePositive) {
    const unsigned char rawBytes[] = { 0x5F, 0x43, 0xC2, 0x47 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        false);
    EXPECT_EQ(true, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_Float_Negative) {
    const unsigned char rawBytes[] = { 0x9E, 0x86, 0x90, 0xC2 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        false);
    EXPECT_EQ(true, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_Float_LargeNegative) {
    const unsigned char rawBytes[] = { 0xA6, 0x0B, 0xA0, 0xC7 };
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)rawBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT,
        false);
    EXPECT_EQ(true, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_Azimuth) {
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)shortValue_rawValueBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
        false);
    EXPECT_EQ(true, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_Declination) {
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)shortValue_rawValueBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        false);
    EXPECT_EQ(true, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_Default_minus1) {
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)shortValue_rawValueBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_OBJECT,
        false);
    EXPECT_EQ(false, result);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToBool_Default_54_2) {
    const byte result = StoredBinaryValueToBoolOrDefault(
        (const StoredBinaryValue *)shortValue_rawValueBytes,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_OBJECT,
        true);
    EXPECT_EQ(true, result);
}


// ============== Values longer than a signed 16 bit length ==============
// A value of more than 32,767 bytes used to read back with a negative
// size. From memory the bytes were all present and only the size was
// wrong, and from a file backed collection the read used that size to
// work out how many bytes to fetch and crashed with an access violation.


TEST_F(StoredBinaryValues, StoredBinaryValue_Get_LongValue_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.longValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ(dataStart + offsets.longValue, (const byte *)value);
    ASSERT_EQ((int)longValuePayload, (int)value->byteArrayValue.size);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_LongValue_ToText_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.longValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);

    std::vector<char> buffer(1024 * 1024);
    StringBuilder builder = { buffer.data(), buffer.size(), nullptr, 0, 0, false };
    StringBuilderInit(&builder);
    StringBuilderAddStringValue(
        &builder,
        value,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB,
        6,
        exception);
    StringBuilderComplete(&builder);
    EXCEPTION_THROW;

    // Every point of the geometry is in the text, so the value was not
    // cut short by the length in front of it.
    const char * const text = buffer.data();
    size_t commas = 0;
    for (size_t i = 0; text[i] != '\0'; i++) {
        if (text[i] == ',') {
            commas++;
        }
    }
    ASSERT_EQ(longValuePoints - 1, (uint32_t)commas);
    ASSERT_EQ(0, strncmp(text, "LINESTRING(", 11));
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_LongestValue_FromMemory) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.longestValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ((int)longestValuePayload, (int)value->byteArrayValue.size);
}

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY
TEST_F(StoredBinaryValues, StoredBinaryValue_Get_LongValue_FromFileNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileNoCache.ptr.get(),
        offsets.longValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ((int)longValuePayload, (int)value->byteArrayValue.size);
    // The whole value was fetched from the file, not just its start.
    const byte * const stored = dataStart + offsets.longValue + 2;
    const byte * const read = &value->byteArrayValue.firstByte;
    for (size_t i = 0; i < longValuePayload; i++) {
        ASSERT_EQ(stored[i], read[i]);
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_LongestValue_FromFileNoCache) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileNoCache.ptr.get(),
        offsets.longestValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ((int)longestValuePayload, (int)value->byteArrayValue.size);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_Get_LongValue_FromFileLoaded) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.fileLoadedNoCache.ptr.get(),
        offsets.longValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB,
        *item,
        exception);
    EXCEPTION_THROW;
    ASSERT_NE(nullptr, value);
    ASSERT_EQ((int)longValuePayload, (int)value->byteArrayValue.size);
}
#endif


// ============== StoredBinaryValueToText ==============


/**
 * The text StringBuilderAddStringValue writes for the value into a buffer it
 * fits, which is what StoredBinaryValueToText must give.
 */
static std::string expectedText(
    const StoredBinaryValue * const value,
    const PropertyValueType type,
    const uint8_t places) {
    EXCEPTION_CREATE;
    std::vector<char> buffer(1024 * 1024);
    StringBuilder builder = { buffer.data(), buffer.size(), nullptr, 0, 0, false };
    StringBuilderInit(&builder);
    StringBuilderAddStringValue(&builder, value, type, places, exception);
    StringBuilderComplete(&builder);
    EXCEPTION_THROW;
    return std::string(buffer.data());
}

/**
 * The text StoredBinaryValueToText gives with a buffer of `bufferLength`
 * bytes, or with no buffer when that is 0, and whether it was written into
 * the buffer. Memory it allocated is freed.
 */
static std::string toText(
    const StoredBinaryValue * const value,
    const PropertyValueType type,
    const uint8_t places,
    const size_t bufferLength,
    bool &inBuffer) {
    EXCEPTION_CREATE;
    std::vector<char> buffer(bufferLength);
    char * const start = bufferLength > 0 ? buffer.data() : nullptr;
    char * const text = StoredBinaryValueToText(
        value,
        type,
        places,
        start,
        bufferLength,
        exception);
    EXCEPTION_THROW;
    EXPECT_NE(nullptr, text);
    std::string result(text == nullptr ? "" : text);
    inBuffer = text == start;
    if (text != nullptr && text != start) {
        Free(text);
    }
    return result;
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToText_EachType_FromMemory) {
    const struct {
        Offset offset;
        PropertyValueType type;
        const char *text;
    } cases[] = {
        { offsets.string1, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
            "some-string-value" },
        { offsets.ipv4, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
            "212.12.0.1" },
        { offsets.ipv6, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
            "2001:0db8:85a3:0000:0000:8a2e:0370:7334" },
        { offsets.wkb, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB,
            "POINT(17.25 892.094)" },
        { offsets.shortValue, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
            "135.531" },
        { offsets.shortValue,
            FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION, "67.766" },
        { offsets.floatValue,
            FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT, "0" },
        { offsets.intValue, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
            "1377860197" },
        { offsets.byteValue, FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_BYTE,
            "47" },
    };
    for (const auto &c : cases) {
        EXCEPTION_CREATE;
        ItemBox item;
        const StoredBinaryValue * const value = StoredBinaryValueGet(
            collection.memory.get(),
            c.offset,
            c.type,
            *item,
            exception);
        EXCEPTION_THROW;
        ASSERT_NE(nullptr, value);
        bool inBuffer = false;
        EXPECT_EQ(c.text, toText(value, c.type, 3, 128, inBuffer));
        EXPECT_EQ(expectedText(value, c.type, 3), c.text);
        EXPECT_TRUE(inBuffer) << c.text << " fits the buffer";
        EXPECT_EQ(c.text, toText(value, c.type, 3, 0, inBuffer));
        EXPECT_FALSE(inBuffer) << c.text << " has no buffer to go in";
    }
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToText_DecimalPlaces) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.wkb,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB,
        *item,
        exception);
    EXCEPTION_THROW;
    const PropertyValueType type = FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB;
    bool inBuffer = false;
    EXPECT_EQ(
        "POINT(17.25 892.09375)",
        toText(value, type, MAX_DOUBLE_DECIMAL_PLACES, 128, inBuffer));
    EXPECT_EQ("POINT(17 892)", toText(value, type, 0, 128, inBuffer));
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToText_StringAtTheBufferLength) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.string1,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        *item,
        exception);
    EXCEPTION_THROW;
    const std::string expected = "some-string-value";
    const PropertyValueType type = FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING;
    bool inBuffer = false;
    // Room for the characters and the terminating null.
    EXPECT_EQ(expected, toText(value, type, 0, expected.size() + 1, inBuffer));
    EXPECT_TRUE(inBuffer);
    EXPECT_EQ(expected, toText(value, type, 0, expected.size(), inBuffer));
    EXPECT_FALSE(inBuffer);
    EXPECT_EQ(expected, toText(value, type, 0, 1, inBuffer));
    EXPECT_FALSE(inBuffer);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToText_NumberLongerThanTheBuffer) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.intValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER,
        *item,
        exception);
    EXCEPTION_THROW;
    const PropertyValueType type = FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER;
    bool inBuffer = false;
    // A number's length is only known by writing it, so one longer than the
    // buffer is written again into memory that holds it.
    EXPECT_EQ("1377860197", toText(value, type, 0, 4, inBuffer));
    EXPECT_FALSE(inBuffer);
    EXPECT_EQ("1377860197", toText(value, type, 0, 11, inBuffer));
    EXPECT_TRUE(inBuffer);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToText_LongArea) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const value = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.longValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB,
        *item,
        exception);
    EXCEPTION_THROW;
    const PropertyValueType type = FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB;
    const std::string expected = expectedText(value, type, 3);
    ASSERT_GT(expected.size(), (size_t)REASONABLE_WKT_STRING_LENGTH);
    ASSERT_EQ(0, strncmp(expected.c_str(), "LINESTRING(", 11));
    bool inBuffer = true;
    EXPECT_EQ(
        expected,
        toText(value, type, 3, REASONABLE_WKT_STRING_LENGTH, inBuffer));
    EXPECT_FALSE(inBuffer);
}

TEST_F(StoredBinaryValues, StoredBinaryValue_ToText_NoValue) {
    EXCEPTION_CREATE;
    char buffer[REASONABLE_WKT_STRING_LENGTH];
    EXPECT_EQ(nullptr, StoredBinaryValueToText(
        nullptr,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING,
        0,
        buffer,
        sizeof(buffer),
        exception));
    EXPECT_TRUE(EXCEPTION_CHECK(FIFTYONE_DEGREES_STATUS_NULL_POINTER));
}


// ============== ValueGetText and the default value ==============


/**
 * The property each value belongs to and the type that property is stored
 * as, by the value's index. Each property's values are in order of their
 * text, as the search needs.
 */
static const struct {
    int16_t property;
    PropertyValueType type;
} valueRows[] = {
    { 0, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION }, // shortValue
    { 1, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB }, // wkb
    { 2, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER }, // intValue
    { 3, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING }, // string2
    { 3, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING }, // string1
    { 4, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS }, // ipv4
    { 5, FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_PRECISION_FLOAT }, // float
    { 6, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING }, // string2
    { 7, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING }, // string2
};

/**
 * The offset the first property's name is given, which no string uses, as
 * the type of a property is found by the offset of its name and the name is
 * never read.
 */
static constexpr uint32_t propertyNameOffset = 1000;

/**
 * Values, properties and property types over the stored values, as an IP
 * Intelligence data set holds them. Property 6 has no default value index,
 * and the default value index of property 7 is a value of property 3.
 */
class StoredBinaryValueDefaults : public StoredBinaryValues {
public:
    static constexpr uint32_t propertyCount = 8;

    void SetUp() override {
        StoredBinaryValues::SetUp();
        const Offset names[] = {
            offsets.shortValue,
            offsets.wkb,
            offsets.intValue,
            offsets.string2,
            offsets.string1,
            offsets.ipv4,
            offsets.floatValue,
            offsets.string2,
            offsets.string2,
        };
        std::vector<fiftyoneDegreesValue> rows;
        for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
            rows.push_back({
                valueRows[i].property, // propertyIndex
                (int32_t)names[i], // nameOffset
#ifndef FIFTYONE_DEGREES_REDUCED_FILE
                0, // descriptionOffset
#endif
                0, // urlOffsetOrWeight
            });
        }
        values.reset(new FixedSizeCollection<fiftyoneDegreesValue>(rows));
        std::vector<fiftyoneDegreesPropertyTypeRecord> types;
        for (uint32_t i = 0; i < propertyCount; i++) {
            types.push_back({ propertyNameOffset + i, (byte)typeOf(i) });
        }
        propertyTypes.reset(
            new FixedSizeCollection<fiftyoneDegreesPropertyTypeRecord>(types));
    }

    void TearDown() override {
        values.reset();
        propertyTypes.reset();
        StoredBinaryValues::TearDown();
    }

    /** The type the property is stored as. */
    static PropertyValueType typeOf(const uint32_t property) {
        for (const auto &row : valueRows) {
            if ((uint32_t)row.property == property) {
                return row.type;
            }
        }
        return FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING;
    }

    /**
     * The property at `index`, with the default value index given and the
     * values from `first` to `last`.
     */
    static fiftyoneDegreesProperty property(
        const uint32_t index,
        const uint32_t defaultValueIndex,
        const uint32_t first,
        const uint32_t last) {
        return {
            0, // componentIndex
            0, // displayOrder
            0, // isMandatory
            0, // isList
            0, // showValues
            0, // isObsolete
            0, // show
            (byte)typeOf(index), // valueType
            defaultValueIndex, // defaultValueIndex
            propertyNameOffset + index, // nameOffset
            0, // descriptionOffset
            0, // categoryOffset
            0, // urlOffset
            first, // firstValueIndex
            last, // lastValueIndex
            0, // mapCount
            0, // firstMapIndex
        };
    }

    /** Each property with its default value index and its values. */
    static std::vector<fiftyoneDegreesProperty> properties() {
        return {
            property(0, 0, 0, 0),
            property(1, 1, 1, 1),
            property(2, 2, 2, 2),
            property(3, 4, 3, 4),
            property(4, 5, 5, 5),
            property(5, 6, 6, 6),
            property(6, UINT32_MAX, 7, 7),
            property(7, 4, 8, 8),
        };
    }

    fiftyoneDegreesCollection *valuesCollection() const {
        return values->getState()->collection;
    }

    fiftyoneDegreesCollection *typesCollection() const {
        return propertyTypes->getState()->collection;
    }

    /** The text of the value at `index` with the places given. */
    std::string valueText(
        const uint32_t index,
        const fiftyoneDegreesCollection * const types,
        const uint8_t places) {
        EXCEPTION_CREATE;
        ItemBox item;
        const Value * const value = ValueGet(
            valuesCollection(),
            index,
            *item,
            exception);
        EXCEPTION_THROW;
        char buffer[REASONABLE_WKT_STRING_LENGTH];
        char * const text = ValueGetText(
            collection.memory.get(),
            types,
            value,
            places,
            buffer,
            sizeof(buffer),
            exception);
        EXCEPTION_THROW;
        EXPECT_NE(nullptr, text);
        std::string result(text == nullptr ? "" : text);
        if (text != nullptr && text != buffer) {
            Free(text);
        }
        return result;
    }

    /** The default value text of the property. */
    std::string defaultText(
        const fiftyoneDegreesProperty &property,
        const fiftyoneDegreesCollection * const types) {
        EXCEPTION_CREATE;
        char buffer[REASONABLE_WKT_STRING_LENGTH];
        char * const text = ValueGetDefaultText(
            valuesCollection(),
            collection.memory.get(),
            types,
            &property,
            buffer,
            sizeof(buffer),
            exception);
        EXCEPTION_THROW;
        EXPECT_NE(nullptr, text);
        std::string result(text == nullptr ? "" : text);
        if (text != nullptr && text != buffer) {
            Free(text);
        }
        return result;
    }

    /** The index of the property's default value, or -1. */
    long defaultIndex(
        const fiftyoneDegreesProperty &property,
        const fiftyoneDegreesCollection * const types) {
        EXCEPTION_CREATE;
        const long index = ValueGetDefaultIndex(
            valuesCollection(),
            collection.memory.get(),
            types,
            &property,
            exception);
        EXCEPTION_THROW;
        return index;
    }

    std::unique_ptr<FixedSizeCollection<fiftyoneDegreesValue>> values;
    std::unique_ptr<FixedSizeCollection<fiftyoneDegreesPropertyTypeRecord>>
        propertyTypes;
};

TEST_F(StoredBinaryValueDefaults, ValueGetText_AsItsPropertyIsStored) {
    const char * const expected[] = {
        "67.766",
        "POINT(17.25 892.094)",
        "1377860197",
        "another-world",
        "some-string-value",
        "212.12.0.1",
        "0",
        "another-world",
        "another-world",
    };
    for (uint32_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        EXPECT_EQ(expected[i], valueText(i, typesCollection(), 3)) <<
            "Value " << i;
    }
    // A data set with no property types reads every value as a string.
    EXPECT_EQ("some-string-value", valueText(4, nullptr, 3));
}

TEST_F(StoredBinaryValueDefaults, ValueGetDefaultText_NumbersTo15Places) {
    EXCEPTION_CREATE;
    ItemBox item;
    const StoredBinaryValue * const declination = StoredBinaryValueGet(
        collection.memory.get(),
        offsets.shortValue,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        *item,
        exception);
    EXCEPTION_THROW;
    const std::string declinationText = expectedText(
        declination,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION,
        MAX_DOUBLE_DECIMAL_PLACES);
    // More places than the 3 the value's own text has.
    ASSERT_GT(declinationText.size(), strlen("67.766"));
    ASSERT_EQ(0, strncmp(declinationText.c_str(), "67.765", 6));

    const std::vector<fiftyoneDegreesProperty> all = properties();
    const std::string expected[] = {
        declinationText,
        "POINT(17.25 892.09375)",
        "1377860197",
        "some-string-value",
        "212.12.0.1",
        "0",
        "",
        "some-string-value",
    };
    for (uint32_t i = 0; i < propertyCount; i++) {
        EXPECT_EQ(expected[i], defaultText(all[i], typesCollection())) <<
            "Property " << i;
    }
}

TEST_F(StoredBinaryValueDefaults, ValueGetDefaultIndex_FindsEachDefault) {
    const std::vector<fiftyoneDegreesProperty> all = properties();
    // Property 6 has no default value index and no value with an empty
    // name, and the default of property 7 is not one of its values.
    const long expected[] = { 0, 1, 2, 4, 5, 6, -1, -1 };
    for (uint32_t i = 0; i < propertyCount; i++) {
        EXPECT_EQ(expected[i], defaultIndex(all[i], typesCollection())) <<
            "Property " << i;
    }
}

TEST_F(StoredBinaryValueDefaults, ValueGetDefaultIndex_3PlaceTextFindsNothing) {
    // The search writes each value to more places than the text it looks
    // for has, so the 3 place text of a number or an area finds nothing,
    // and the default is found from its text to 15 places.
    const std::vector<fiftyoneDegreesProperty> all = properties();
    for (uint32_t i = 0; i < 2; i++) {
        EXCEPTION_CREATE;
        const std::string text = valueText(i, typesCollection(), 3);
        EXPECT_EQ(-1, ValueGetIndexByNameAndType(
            valuesCollection(),
            collection.memory.get(),
            &all[i],
            typeOf(i),
            text.c_str(),
            exception)) << text;
        EXCEPTION_THROW;
        EXPECT_EQ((long)i, defaultIndex(all[i], typesCollection()));
    }
}

TEST_F(StoredBinaryValueDefaults, ValueGetDefaultIndex_WithNoPropertyTypes) {
    // As a Device Detection data set, whose values are all strings.
    const std::vector<fiftyoneDegreesProperty> all = properties();
    EXPECT_EQ("some-string-value", defaultText(all[3], nullptr));
    EXPECT_EQ(4, defaultIndex(all[3], nullptr));
    EXPECT_EQ("", defaultText(all[6], nullptr));
    EXPECT_EQ(-1, defaultIndex(all[6], nullptr));
    EXPECT_EQ(-1, defaultIndex(all[7], nullptr));
}

TEST_F(StoredBinaryValueDefaults, ValueGetText_EmptyWhenNotWritable) {
    // A string read as the IP address that property 4 is stored as has a
    // length no IP address has, so it is read but cannot be written.
    const Value unwritable = {
        4, // propertyIndex
        (int32_t)offsets.string1, // nameOffset
#ifndef FIFTYONE_DEGREES_REDUCED_FILE
        0, // descriptionOffset
#endif
        0, // urlOffsetOrWeight
    };
    {
        EXCEPTION_CREATE;
        ItemBox item;
        const StoredBinaryValue * const name = StoredBinaryValueGet(
            collection.memory.get(),
            offsets.string1,
            FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
            *item,
            exception);
        EXCEPTION_THROW;
        char buffer[REASONABLE_WKT_STRING_LENGTH];
        EXPECT_EQ(nullptr, StoredBinaryValueToText(
            name,
            FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS,
            3,
            buffer,
            sizeof(buffer),
            exception));
        EXPECT_TRUE(EXCEPTION_CHECK(INCORRECT_IP_ADDRESS_FORMAT));
    }

    // The value metadata gives such a name as an empty text, in the buffer
    // when there is one and otherwise in memory the caller frees.
    {
        EXCEPTION_CREATE;
        char buffer[REASONABLE_WKT_STRING_LENGTH];
        char * const text = ValueGetText(
            collection.memory.get(),
            typesCollection(),
            &unwritable,
            3,
            buffer,
            sizeof(buffer),
            exception);
        EXPECT_TRUE(EXCEPTION_OKAY);
        EXPECT_TRUE(text == buffer);
        EXPECT_STREQ("", text);
    }
    {
        EXCEPTION_CREATE;
        char * const text = ValueGetText(
            collection.memory.get(),
            typesCollection(),
            &unwritable,
            3,
            nullptr,
            0,
            exception);
        EXPECT_TRUE(EXCEPTION_OKAY);
        EXPECT_STREQ("", text);
        if (text != nullptr) {
            Free(text);
        }
    }

    // The property metadata fails for such a default, so the default text
    // is NULL with the exception set, and no default value is found.
    FixedSizeCollection<fiftyoneDegreesValue> unwritableValues({ unwritable });
    const fiftyoneDegreesProperty ipAddress = property(4, 0, 0, 0);
    {
        EXCEPTION_CREATE;
        char buffer[REASONABLE_WKT_STRING_LENGTH];
        EXPECT_EQ(nullptr, ValueGetDefaultText(
            unwritableValues.getState()->collection,
            collection.memory.get(),
            typesCollection(),
            &ipAddress,
            buffer,
            sizeof(buffer),
            exception));
        EXPECT_TRUE(EXCEPTION_CHECK(INCORRECT_IP_ADDRESS_FORMAT));
    }
    {
        EXCEPTION_CREATE;
        EXPECT_EQ(-1, ValueGetDefaultIndex(
            unwritableValues.getState()->collection,
            collection.memory.get(),
            typesCollection(),
            &ipAddress,
            exception));
        EXPECT_TRUE(EXCEPTION_CHECK(INCORRECT_IP_ADDRESS_FORMAT));
    }
}

/** The text the library gives the value to the decimal places. */
static std::string storedBinaryValueText(
    const StoredBinaryValue &value,
    const PropertyValueType type,
    const uint8_t places) {
    char text[64];
    FIFTYONE_DEGREES_EXCEPTION_CREATE;
    StringBuilder builder = { text, sizeof(text), nullptr, 0, 0, false };
    StringBuilderInit(&builder);
    StringBuilderAddStringValue(&builder, &value, type, places, exception);
    StringBuilderComplete(&builder);
    EXPECT_TRUE(FIFTYONE_DEGREES_EXCEPTION_OKAY);
    return std::string(text);
}

// A stored declination of 6751 is 18.542741172521133 degrees, which is given
// to a caller as 18.543.
TEST(StoredBinaryValueRounded, Declination) {
    StoredBinaryValue value;
    value.shortValue = 6751;
    EXPECT_DOUBLE_EQ(18.542741172521133, StoredBinaryValueToDoubleOrDefault(
        &value, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION, 0));
    EXPECT_EQ(18.543, StoredBinaryValueToRoundedDoubleOrDefault(
        &value, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION, 3, 0));
    EXPECT_EQ(18.5, StoredBinaryValueToRoundedDoubleOrDefault(
        &value, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION, 1, 0));
    EXPECT_EQ(19.0, StoredBinaryValueToRoundedDoubleOrDefault(
        &value, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION, 0, 0));
    value.shortValue = -6751;
    EXPECT_EQ(-18.543, StoredBinaryValueToRoundedDoubleOrDefault(
        &value, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION, 3, 0));
}

// The same stored number as an azimuth is twice the angle.
TEST(StoredBinaryValueRounded, Azimuth) {
    StoredBinaryValue value;
    value.shortValue = 6751;
    EXPECT_EQ(37.085, StoredBinaryValueToRoundedDoubleOrDefault(
        &value, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH, 3, 0));
    value.shortValue = -6751;
    EXPECT_EQ(-37.085, StoredBinaryValueToRoundedDoubleOrDefault(
        &value, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH, 3, 0));
}

// Every number an azimuth or a declination can hold is given as the number
// its text reads as, for each number of decimal places the text is quick to
// write and for the most a double is written to.
TEST(StoredBinaryValueRounded, EveryAngleIsItsText) {
    const PropertyValueType types[] = {
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_AZIMUTH,
        FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_DECLINATION };
    const uint8_t allPlaces[] = { 0, 1, 2, 3, 4, 5, 6 };
    for (const PropertyValueType type : types) {
        for (const uint8_t places : allPlaces) {
            int different = 0;
            for (int stored = INT16_MIN; stored <= INT16_MAX; stored++) {
                StoredBinaryValue value;
                value.shortValue = (int16_t)stored;
                const double number =
                    StoredBinaryValueToRoundedDoubleOrDefault(
                        &value, type, places, 0);
                const std::string text =
                    storedBinaryValueText(value, type, places);
                if (strtod(text.c_str(), nullptr) != number) {
                    if (different++ < 5) {
                        ADD_FAILURE() << "Stored " << stored << " of type " <<
                            type << " to " << (int)places <<
                            " places is the number " << number <<
                            " and the text " << text;
                    }
                }
            }
            EXPECT_EQ(0, different) << "type " << type << ", places " <<
                (int)places;
        }
    }
}

// A value that is not an angle is the number it always was.
TEST(StoredBinaryValueRounded, OtherTypesAreNotRounded) {
    StoredBinaryValue value;
    value.intValue = 123456789;
    EXPECT_EQ(123456789.0, StoredBinaryValueToRoundedDoubleOrDefault(
        &value, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_INTEGER, 3, 0));
    value.byteValue = 7;
    EXPECT_EQ(7.0, StoredBinaryValueToRoundedDoubleOrDefault(
        &value, FIFTYONE_DEGREES_PROPERTY_VALUE_SINGLE_BYTE, 3, 0));
    EXPECT_EQ(-1.5, StoredBinaryValueToRoundedDoubleOrDefault(
        &value, FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_WKB, 3, -1.5));
}
