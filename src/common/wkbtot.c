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

#include "wkbtot.h"
#include <math.h>
#include "fiftyone.h"

typedef uint8_t CoordIndexType;
typedef uint8_t DecimalPlacesType;

typedef struct {
    CoordIndexType dimensionsCount;
    const char *tag;
    size_t tagLength;
} CoordMode;


static const CoordMode CoordModes[] = {
    { 2, NULL, 0 },
    { 3, "Z", 1 },
    { 3, "M", 1 },
    { 4, "ZM", 2 },
};


typedef enum {
    FIFTYONE_DEGREES_WKBToT_ByteOrder_XDR = 0, // Big Endian
    FIFTYONE_DEGREES_WKBToT_ByteOrder_NDR = 1, // Little Endian
} ByteOrder;

#define ByteOrder_XDR FIFTYONE_DEGREES_WKBToT_ByteOrder_XDR
#define ByteOrder_NDR FIFTYONE_DEGREES_WKBToT_ByteOrder_NDR

typedef uint16_t (*RawUShortReader)(const byte **wkbBytes);
typedef int16_t (*RawShortReader)(const byte **wkbBytes);
typedef uint32_t (*RawIntReader)(const byte **wkbBytes);
typedef double (*RawDoubleReader)(const byte **wkbBytes);

static uint8_t readUByte(const byte ** const wkbBytes) {
    const uint8_t result = *(uint8_t *)(*wkbBytes);
    *wkbBytes += 1;
    return result;
}
// A number in WKB can start at any byte.
static int16_t readShortMatchingByteOrder(const byte ** const wkbBytes) {
    const int16_t result = UnalignedReadInt16(*wkbBytes);
    *wkbBytes += 2;
    return result;
}
static uint16_t readUShortMatchingByteOrder(const byte ** const wkbBytes) {
    const uint16_t result = UnalignedReadUint16(*wkbBytes);
    *wkbBytes += 2;
    return result;
}
static uint32_t readIntMatchingByteOrder(const byte ** const wkbBytes) {
    const uint32_t result = UnalignedReadUint32(*wkbBytes);
    *wkbBytes += 4;
    return result;
}
static double readDoubleMatchingByteOrder(const byte ** const wkbBytes) {
    const double result = UnalignedReadDouble(*wkbBytes);
    *wkbBytes += 8;
    return result;
}

static uint16_t readUShortMismatchingByteOrder(const byte ** const wkbBytes) {
    byte t[2];
    for (short i = 0; i < 2; i++) {
        t[i] = (*wkbBytes)[1 - i];
    }
    *wkbBytes += 2;
    return UnalignedReadUint16(t);
}
static int16_t readShortMismatchingByteOrder(const byte ** const wkbBytes) {
    byte t[2];
    for (short i = 0; i < 2; i++) {
        t[i] = (*wkbBytes)[1 - i];
    }
    *wkbBytes += 2;
    return UnalignedReadInt16(t);
}
static uint32_t readIntMismatchingByteOrder(const byte ** const wkbBytes) {
    byte t[4];
    for (short i = 0; i < 4; i++) {
        t[i] = (*wkbBytes)[3 - i];
    }
    *wkbBytes += 4;
    return UnalignedReadUint32(t);
}
static double readDoubleMismatchingByteOrder(const byte ** const wkbBytes) {
    byte t[8];
    for (short i = 0; i < 8; i++) {
        t[i] = (*wkbBytes)[7 - i];
    }
    *wkbBytes += 8;
    return UnalignedReadDouble(t);
}
typedef struct {
    const char *name;
    RawUShortReader readUShort;
    RawShortReader readShort;
    RawIntReader readInt;
    RawDoubleReader readDouble;
} RawValueReader;

static const RawValueReader MATCHING_BYTE_ORDER_RAW_VALUE_READER = {
    "Matching Byte Order RawValueReader",
    readUShortMatchingByteOrder,
    readShortMatchingByteOrder,
    readIntMatchingByteOrder,
    readDoubleMatchingByteOrder,
};
static const RawValueReader MISMATCHING_BYTE_ORDER_RAW_VALUE_READER = {
    "Mismatching Byte Order RawValueReader",
    readUShortMismatchingByteOrder,
    readShortMismatchingByteOrder,
    readIntMismatchingByteOrder,
    readDoubleMismatchingByteOrder,
};

static ByteOrder getMachineByteOrder() {
    byte buffer[4];
    UnalignedWriteUint32(buffer, 1);
    return buffer[0];
}


typedef enum {
    FIFTYONE_DEGREES_WKBToT_INT_PURPOSE_WKB_TYPE = 0,
    FIFTYONE_DEGREES_WKBToT_INT_PURPOSE_LOOP_COUNT = 1,
} IntPurpose;
#define IntPurpose_WkbType FIFTYONE_DEGREES_WKBToT_INT_PURPOSE_WKB_TYPE
#define IntPurpose_LoopCount FIFTYONE_DEGREES_WKBToT_INT_PURPOSE_LOOP_COUNT

struct num_reader_t;
typedef uint32_t (*IntReader)(const RawValueReader *rawReader, const byte **wkbBytes);
typedef double (*DoubleReader)(const RawValueReader *rawReader, const byte **wkbBytes);
typedef struct num_reader_t {
    const char *name;
    IntReader readInt[2]; // by IntPurpose
    size_t intBytes[2]; // bytes each of readInt reads
    DoubleReader readDouble[4]; // by coord index
    size_t doubleBytes; // bytes each of readDouble reads
} NumReader;

static uint32_t readFullInteger(
    const RawValueReader * const rawReader,
    const byte ** const wkbBytes) {
    return rawReader->readInt(wkbBytes);
}
static double readFullDouble(
    const RawValueReader * const rawReader,
    const byte ** const wkbBytes) {
    return rawReader->readDouble(wkbBytes);
}
static const NumReader NUM_READER_STANDARD = {
    "Standard NumReader",
    {
        readFullInteger,
        readFullInteger,
    },
    { 4, 4 },
    {
        readFullDouble,
        readFullDouble,
        readFullDouble,
        readFullDouble,
    },
    8,
};

static uint32_t readSingleUByte(
    const RawValueReader * const rawReader,
    const byte **wkbBytes) {
    (void)rawReader;
    return readUByte(wkbBytes);
}
static uint32_t readUShort(
    const RawValueReader * const rawReader,
    const byte **wkbBytes) {
    return rawReader->readUShort(wkbBytes);
}
static double readShortAzimuth(
    const RawValueReader * const rawReader,
    const byte **wkbBytes) {
    return (rawReader->readShort(wkbBytes) * 180.0) / INT16_MAX;
}
static double readShortDeclination(
    const RawValueReader * const rawReader,
    const byte **wkbBytes) {
    return (rawReader->readShort(wkbBytes) * 90.0) / INT16_MAX;
}
static const NumReader NUM_READER_REDUCED_SHORT = {
    "Short-Reduced NumReader",
    {
        readSingleUByte,
        readUShort,
    },
    { 1, 2 },
    {
        readShortAzimuth,
        readShortDeclination,
        readShortAzimuth,
        readShortDeclination,
    },
    2,
};

static const NumReader *selectNumReader(const WkbtotReductionMode reductionMode) {
    switch (reductionMode) {
        case FIFTYONE_DEGREES_WKBToT_REDUCTION_NONE:
        default:
            return &NUM_READER_STANDARD;
        case FIFTYONE_DEGREES_WKBToT_REDUCTION_SHORT:
            return &NUM_READER_REDUCED_SHORT;
    }
}

typedef struct {
    StringBuilder * const stringBuilder;
    bool isSeparated;
} OutputState;

/**
 * The most geometries that can be inside each other, counting the outermost.
 * Each level uses the stack, and only a collection can hold any number.
 */
#define MAX_GEOMETRY_DEPTH 32

/**
 * The size of a geometry whose caller doesn't know it, which every read fits.
 */
#define UNKNOWN_GEOMETRY_SIZE SIZE_MAX

typedef struct {
    const byte *binaryBuffer; // next byte to read
    size_t remaining; // bytes left to read, or UNKNOWN_GEOMETRY_SIZE
    OutputState output;

    CoordMode coordMode;
    ByteOrder wkbByteOrder;
    ByteOrder const machineByteOrder;
    const RawValueReader *rawValueReader;
    const NumReader * const numReader;

    DecimalPlacesType const decimalPlaces;
    int depth; // geometries being read, each inside the one before
    bool failed; // true once the geometry can't be read any further
    Exception * const exception;
} ProcessingContext;

/**
 * Stops the reading of the geometry. The flag stops it whether or not there is
 * an exception to show the failure.
 */
static void fail(
    ProcessingContext * const context,
    const StatusCode status) {

    Exception * const exception = context->exception;
    (void)exception; // Not used when exceptions are disabled.
    (void)status;
    context->failed = true;
    EXCEPTION_SET(status);
}

/**
 * True if the geometry holds the bytes about to be read, which are then
 * counted as read. Fails the geometry otherwise.
 */
static bool takeBytes(
    ProcessingContext * const context,
    const size_t bytes) {

    if (context->remaining == UNKNOWN_GEOMETRY_SIZE) {
        return true;
    }
    if (bytes > context->remaining) {
        fail(context, CORRUPT_DATA);
        return false;
    }
    context->remaining -= bytes;
    return true;
}

static uint32_t readInt(
    ProcessingContext * const context,
    const IntPurpose purpose) {

    if (takeBytes(context, context->numReader->intBytes[purpose]) == false) {
        return 0;
    }
    return context->numReader->readInt[purpose](
        context->rawValueReader,
        &context->binaryBuffer);
}

/**
 * Reads a coordinate, whose bytes the caller has taken.
 */
static double readDouble(
    ProcessingContext * const context,
    const CoordIndexType coordIndex) {

    return context->numReader->readDouble[coordIndex](
        context->rawValueReader,
        &context->binaryBuffer);
}

static void writeEmpty(
    ProcessingContext * const context) {

    static const char empty[] = "EMPTY";
    if (!context->output.isSeparated) {
        StringBuilderAddChar(context->output.stringBuilder, ' ');
    }
    StringBuilderAddChars(context->output.stringBuilder, empty, sizeof(empty) - 1);
    context->output.isSeparated = false;
}

static void writeTaggedGeometryName(
    ProcessingContext * const context,
    const char * const geometryName) {

    StringBuilderAddChars(
        context->output.stringBuilder,
        geometryName,
        strlen(geometryName));
    if (context->coordMode.tag) {
        StringBuilderAddChar(context->output.stringBuilder, ' ');
        StringBuilderAddChars(
            context->output.stringBuilder,
            context->coordMode.tag,
            context->coordMode.tagLength);
    }
    context->output.isSeparated = false;
}



typedef void (*LoopVisitor)(
    ProcessingContext * const context);

static void withParenthesesIterate(
    ProcessingContext * const context,
    const LoopVisitor visitor,
    const uint32_t count) {

    StringBuilderAddChar(context->output.stringBuilder, '(');
    context->output.isSeparated = true;
    for (uint32_t i = 0; i < count; i++) {
        if (i) {
            StringBuilderAddChar(context->output.stringBuilder, ',');
            context->output.isSeparated = true;
        }
        visitor(context);
        if (context->failed) {
            return;
        }
    }
    StringBuilderAddChar(context->output.stringBuilder, ')');
    context->output.isSeparated = true;
}

static void handlePointSegment(
    ProcessingContext * const context) {

    if (takeBytes(
        context,
        context->coordMode.dimensionsCount *
            context->numReader->doubleBytes) == false) {
        return;
    }
    for (CoordIndexType i = 0; i < context->coordMode.dimensionsCount; i++) {
        if (i) {
            StringBuilderAddChar(context->output.stringBuilder, ' ');
            context->output.isSeparated = true;
        }
        const double nextCoord = readDouble(context, i);
        StringBuilderAddDouble(context->output.stringBuilder, nextCoord, context->decimalPlaces);
        context->output.isSeparated = false;
    }
}

static void handleLoop(
    ProcessingContext * const context,
    const LoopVisitor visitor) {

    const uint32_t count = readInt(context, IntPurpose_LoopCount);
    if (context->failed) {
        return;
    }
    if (count) {
        withParenthesesIterate(context, visitor, count);
    } else {
        writeEmpty(context);
    }
}

static void handleLinearRing(
    ProcessingContext * const context) {

    handleLoop(
        context, handlePointSegment);
}


typedef struct GeometryParser_t {
    const char * const nameToPrint;
    const bool hasChildCount;
    const struct GeometryParser_t * const childGeometry;
    const LoopVisitor childParser;
} GeometryParser;

static void handleUnknownGeometry(
    ProcessingContext *context);



static const GeometryParser GEOMETRY_GEOMETRY = {
    // ABSTRACT -- ANY GEOMETRY BELOW QUALIFIES
    "GEOMETRY",
    false,
    NULL,
    writeEmpty,
};
static const GeometryParser GEOMETRY_POINT = {
    "POINT",
    false,
    NULL,
    handlePointSegment,
};
static const GeometryParser GEOMETRY_LINESTRING = {
    "LINESTRING",
    true,
    NULL,
    handlePointSegment,
};
static const GeometryParser GEOMETRY_POLYGON = {
    "POLYGON",
    true,
    NULL,
    handleLinearRing,
};
static const GeometryParser GEOMETRY_MULTIPOINT = {
    "MULTIPOINT",
    true,
    &GEOMETRY_POINT,
    NULL,
};
static const GeometryParser GEOMETRY_MULTILINESTRING = {
    "MULTILINESTRING",
    true,
    &GEOMETRY_LINESTRING,
    NULL,
};
static const GeometryParser GEOMETRY_MULTIPOLYGON = {
    "MULTIPOLYGON",
    true,
    &GEOMETRY_POLYGON,
    NULL,
};
static const GeometryParser GEOMETRY_GEOMETRYCOLLECTION = {
    "GEOMETRYCOLLECTION",
    true,
    NULL,
    handleUnknownGeometry,
};
static const GeometryParser GEOMETRY_CIRCULARSTRING = {
    // RESERVED IN STANDARD (OGC 06-103r4) FOR FUTURE USE
    "CIRCULARSTRING",
    false,
    NULL,
    NULL,
};
static const GeometryParser GEOMETRY_COMPOUNDCURVE = {
    // RESERVED IN STANDARD (OGC 06-103r4) FOR FUTURE USE
    "COMPOUNDCURVE",
    false,
    NULL,
    NULL,
};
static const GeometryParser GEOMETRY_CURVEPOLYGON = {
    // RESERVED IN STANDARD (OGC 06-103r4) FOR FUTURE USE
    "CURVEPOLYGON",
    false,
    NULL,
    NULL,
};
static const GeometryParser GEOMETRY_MULTICURVE = {
    // NON-INSTANTIABLE -- SEE `MultiLineString` SUBCLASS
    "MULTICURVE",
    false,
    NULL,
    NULL,
};
static const GeometryParser GEOMETRY_MULTISURFACE = {
    // NON-INSTANTIABLE -- SEE `MultiPolygon` SUBCLASS
    "MULTISURFACE",
    false,
    NULL,
    NULL,
};
static const GeometryParser GEOMETRY_CURVE = {
    // NON-INSTANTIABLE -- SEE `LineString` SUBCLASS.
    // ALSO `LinearRing` and `Line`
    "CURVE",
    false,
    NULL,
    NULL,
};
static const GeometryParser GEOMETRY_SURFACE = {
    // NON-INSTANTIABLE -- SEE `Polygon` AND `PolyhedralSurface` SUBCLASSES.
    "SURFACE",
    false,
    NULL,
    NULL,
};
static const GeometryParser GEOMETRY_POLYHEDRALSURFACE = {
    "POLYHEDRALSURFACE",
    true,
    &GEOMETRY_POLYGON,
    NULL,
};
static const GeometryParser GEOMETRY_TIN = {
    "TIN",
    true,
    &GEOMETRY_POLYGON,
    NULL,
};
static const GeometryParser GEOMETRY_TRIANGLE = {
    "TRIANGLE",
    true,
    NULL,
    handleLinearRing,
};

static const GeometryParser * const GEOMETRIES[] = {
    &GEOMETRY_GEOMETRY,
    &GEOMETRY_POINT,
    &GEOMETRY_LINESTRING,
    &GEOMETRY_POLYGON,
    &GEOMETRY_MULTIPOINT,
    &GEOMETRY_MULTILINESTRING,
    &GEOMETRY_MULTIPOLYGON,
    &GEOMETRY_GEOMETRYCOLLECTION,
    &GEOMETRY_CIRCULARSTRING,
    &GEOMETRY_COMPOUNDCURVE,
    &GEOMETRY_CURVEPOLYGON,
    &GEOMETRY_MULTICURVE,
    &GEOMETRY_MULTISURFACE,
    &GEOMETRY_CURVE,
    &GEOMETRY_SURFACE,
    &GEOMETRY_POLYHEDRALSURFACE,
    &GEOMETRY_TIN,
    &GEOMETRY_TRIANGLE,
};


static void updateWkbByteOrder(
    ProcessingContext * const context) {

    if (takeBytes(context, 1) == false) {
        return;
    }
    const ByteOrder newByteOrder = *context->binaryBuffer;
    context->binaryBuffer++;

    // There is no reader until the first byte order is known.
    if (context->rawValueReader != NULL &&
        newByteOrder == context->wkbByteOrder) {
        return;
    }
    context->wkbByteOrder = newByteOrder;
    context->rawValueReader = (
        (context->wkbByteOrder == context->machineByteOrder)
        ? &MATCHING_BYTE_ORDER_RAW_VALUE_READER
        : &MISMATCHING_BYTE_ORDER_RAW_VALUE_READER);
}

static void handleKnownGeometry(
    ProcessingContext *context);

static void handleGeometry(
    ProcessingContext * const context,
    const bool typeIsKnown) {

    if (context->depth >= MAX_GEOMETRY_DEPTH) {
        fail(context, CORRUPT_DATA);
        return;
    }

    updateWkbByteOrder(context);
    if (context->failed) {
        return;
    }

    const uint32_t geometryTypeFull = readInt(context, IntPurpose_WkbType);
    if (context->failed) {
        return;
    }
    const uint32_t coordType = geometryTypeFull / 1000;
    const uint32_t geometryCode = geometryTypeFull % 1000;

    static size_t const CoordModesCount =
        sizeof(CoordModes) / sizeof(CoordModes[0]);
    static size_t const GeometriesCount =
        sizeof(GEOMETRIES) / sizeof(GEOMETRIES[0]);
    if (coordType >= CoordModesCount || geometryCode >= GeometriesCount) {
        fail(context, UNKNOWN_GEOMETRY);
        return;
    }

    context->coordMode = CoordModes[coordType];

    const GeometryParser * const parser =
        GEOMETRIES[geometryCode];
    if (!typeIsKnown && parser->nameToPrint) {
        writeTaggedGeometryName(context, parser->nameToPrint);
    }

    const LoopVisitor visitor = (parser->childGeometry
        ? handleKnownGeometry
        : parser->childParser);
    if (!visitor) {
        fail(context, RESERVED_GEOMETRY);
        return;
    }

    context->depth++;
    if (parser->hasChildCount) {
        handleLoop(context, visitor);
    } else {
        withParenthesesIterate(context, visitor, 1);
    }
    context->depth--;
}

static void handleUnknownGeometry(
    ProcessingContext * const context) {

    handleGeometry(context, false);
}

static void handleKnownGeometry(
    ProcessingContext * const context) {

    handleGeometry(context, true);
}

static void handleWKBRoot(
    const byte *binaryBuffer,
    const size_t size,
    const WkbtotReductionMode reductionMode,
    StringBuilder * const stringBuilder,
    DecimalPlacesType const decimalPlaces,
    Exception * const exception) {

    ProcessingContext context = {
        binaryBuffer,
        size,
        {
            stringBuilder,
            true,
        },

        CoordModes[0],
        ByteOrder_XDR, // set with the reader below by the first byte
        getMachineByteOrder(),
        NULL,
        selectNumReader(reductionMode),

        decimalPlaces,
        0,
        false,
        exception,
    };

    handleUnknownGeometry(&context);
}


void fiftyoneDegreesWriteWkbAsWktToStringBuilder(
    unsigned const char * const wellKnownBinary,
    const WkbtotReductionMode reductionMode,
    const DecimalPlacesType decimalPlaces,
    fiftyoneDegreesStringBuilder * const builder,
    fiftyoneDegreesException * const exception) {

    handleWKBRoot(
        wellKnownBinary,
        UNKNOWN_GEOMETRY_SIZE,
        reductionMode,
        builder,
        decimalPlaces,
        exception);
}

void fiftyoneDegreesWriteWkbOfSizeAsWktToStringBuilder(
    unsigned const char * const wellKnownBinary,
    const size_t size,
    const WkbtotReductionMode reductionMode,
    const DecimalPlacesType decimalPlaces,
    fiftyoneDegreesStringBuilder * const builder,
    fiftyoneDegreesException * const exception) {

    handleWKBRoot(
        wellKnownBinary,
        size,
        reductionMode,
        builder,
        decimalPlaces,
        exception);
}

fiftyoneDegreesWkbtotResult fiftyoneDegreesConvertWkbToWkt(
    const byte * const wellKnownBinary,
    const WkbtotReductionMode reductionMode,
    char * const buffer, size_t const length,
    DecimalPlacesType const decimalPlaces,
    Exception * const exception) {

    StringBuilder stringBuilder = { buffer, length, NULL, 0, 0, false };
    StringBuilderInit(&stringBuilder);

    handleWKBRoot(
        wellKnownBinary,
        UNKNOWN_GEOMETRY_SIZE,
        reductionMode,
        &stringBuilder,
        decimalPlaces,
        exception);

    StringBuilderComplete(&stringBuilder);

    const fiftyoneDegreesWkbtotResult result = {
        stringBuilder.added,
        stringBuilder.full,
    };
    return result;
}
