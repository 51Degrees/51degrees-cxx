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

#include "collection.h"

#include "collectionKeyTypes.h"
#include "fiftyone.h"
#include <stdlib.h>

#ifdef _MSC_VER
#include <io.h>
#elif !defined(_WIN32)
#include <unistd.h>
#endif

MAP_TYPE(Collection)
#ifndef FIFTYONE_DEGREES_MEMORY_ONLY
MAP_TYPE(CollectionConfig)
#endif

const fiftyoneDegreesCollectionIndexOrOffset
	fiftyoneDegreesCollectionIndexOrOffset_Zero = { 0 };

/**
 * Converts a stored offset, or the stored size, of a collection to bytes.
 * Only variable length collections created with an offset shift store these
 * in units larger than a byte, and only when compiled with large data file
 * support. Every other collection uses a shift of zero, and builds without
 * large data file support compile to the value unchanged so behaviour and
 * performance are identical to before the shift was introduced.
 */
#ifdef FIFTYONE_DEGREES_LARGE_DATA_FILE_SUPPORT
#define COLLECTION_UNITS_TO_BYTES(s, v) (((uint64_t)(v)) << (s))
#define COLLECTION_OFFSET_SHIFT(c) ((c)->offsetShift)
#else
#define COLLECTION_UNITS_TO_BYTES(s, v) (v)
#define COLLECTION_OFFSET_SHIFT(c) 0
#endif

/**
 * Add the offset shift parameter to the internal creation methods, and pass
 * it between them, only when compiled with large data file support. Without
 * it the signatures and calls compile exactly as they did before the shift
 * was introduced.
 */
#ifdef FIFTYONE_DEGREES_LARGE_DATA_FILE_SUPPORT
#define COLLECTION_SHIFT_PARAM , byte offsetShift
#define COLLECTION_SHIFT_ARG(s) , s
#else
#define COLLECTION_SHIFT_PARAM
#define COLLECTION_SHIFT_ARG(s)
#endif

static fiftyoneDegreesCollection* collectionCreateFromMemory(
	fiftyoneDegreesMemoryReader *reader,
	fiftyoneDegreesCollectionHeader header,
	fiftyoneDegreesStatusCode *status
	COLLECTION_SHIFT_PARAM);

#ifdef FIFTYONE_DEGREES_LARGE_DATA_FILE_SUPPORT

/**
 * The largest shift that can be applied to a stored offset. A 32 bit stored
 * value shifted by more than this cannot be represented in the 64 bit result,
 * and a shift of 64 or more is undefined behaviour.
 */
#define COLLECTION_MAX_OFFSET_SHIFT 32

/**
 * @return true if the shift can be applied to the collection described by the
 * header. A shifted collection must be variable length, as the fixed width
 * read paths resolve an index to a byte offset before the conversion applies,
 * and a count in the header is what makes a collection fixed width.
 */
static bool collectionOffsetShiftIsValid(
	fiftyoneDegreesCollectionHeader header,
	byte offsetShift) {
	return offsetShift == 0 ||
		(offsetShift <= COLLECTION_MAX_OFFSET_SHIFT && header.count == 0);
}

#endif

/**
 * Used by methods which retrieve values from a collection to set an exception.
 */
#ifndef FIFTYONE_DEGREES_EXCEPTIONS_DISABLED
#define GET_CLEAR_ITEM \
if (item->data.allocated > 0) { \
	Free(item->data.ptr); \
} \
item->data.ptr = NULL; \
item->data.used = 0; \
item->data.allocated = 0; \
item->handle = NULL; \
item->collection = NULL;
#define GET_EXCEPTION_SET(s) \
GET_CLEAR_ITEM \
if (EXCEPTION_OKAY) { \
	EXCEPTION_SET(s); \
}
#else
#define GET_CLEAR_ITEM
#define GET_EXCEPTION_SET(s)
#endif

 /**
 * Used to work out the number of variable width items can be loaded
 * into a fixed amount of memory.
 */
typedef struct size_counter_t {
	uint32_t count; /* The number of entries read so far */
	uint32_t size; /* The total number of bytes read so far */
	uint32_t max; /* The maximum number of entries to read */
} sizeCounter;

typedef struct in_memory_key_value_t inMemoryKeyValue;

typedef struct in_memory_key_value_t {
	uint32_t key; /* Value of the key */
	void *data; /* Pointer to the data */
	inMemoryKeyValue *next; /* Pointer to the next item or NULL if end */
} inMemoryKeyValue;

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY
bool fiftyoneDegreesCollectionGetIsMemoryOnly() { return false; }
#else
bool fiftyoneDegreesCollectionGetIsMemoryOnly() { return true; }
#endif

/**
 * The following methods are used to release an item when it has been finished
 * with. Each release method differs depending on the implementation of the 
 * collection. For example; releasing an item from a cache collection will 
 * make it eligible for eviction or releasing an item from a file collection
 * will simply free the memory it used.
 */

/**
 * Used by memory collection where there is nothing to be done when the release
 * occurs because the memory it uses is only freed when the collection is 
 * freed. 
 *
 * The data is reset so that further item operations
 * no longer access collection-controlled memory.
 */
static void releaseMemory(Item *item) {
	assert(item != NULL);
	DataReset(&item->data);
}

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY

/**
 * Releases an item held in a cache collection so that it is eligible for
 * eviction from the cache.
 * @param item to be released and eligible for eviction from the cache. The 
 * handle must reference a cache node.
 */
static void releaseCache(Item *item) {
	if (item->handle != NULL) {
		CacheRelease((CacheNode*)item->handle);
		item->handle = NULL;
		DataReset(&item->data); // data is not owned by the item
	}
}

/**
 * Frees the memory used by the file item and resets the item ready to be used
 * in a subsequent request.
 * @param item to be released with a handle set to the memory to be freed.
 */
static void releaseFile(Item *item) {
	if (item->handle != NULL) {
		Free(item->handle);
		DataReset(&item->data);
		item->handle = NULL;
		item->collection = NULL;
	}
}

#endif

static void freeCollection(Collection *collection) {
	Free(collection->state);
	Free(collection);
}

static void freeMemoryCollection(Collection *collection) {
	CollectionMemory *memory = (CollectionMemory*)collection->state;

	if (memory->memoryToFree != NULL) {
		Free(memory->memoryToFree);
	}

	freeCollection(collection);
}

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY

static void freeFileCollection(Collection *collection) {
	freeCollection(collection);
}

static void freeCacheCollection(Collection *collection) {
	Collection *loader;
	CollectionCache *cache = (CollectionCache*)collection->state;
	if (cache->cache != NULL) {

		// Free the loader collection used by the cache.
		loader = (Collection*)cache->cache->loaderState;
		loader->freeCollection(loader);

		// Free the cache itself.
		CacheFree(cache->cache);
	}
	freeCollection(collection);
}

#endif

/**
 * Keeps a function that only runs when a read fails out of the functions that
 * call it, and has the compiler lay out the calls to it as the unlikely ones.
 */
#if defined(__GNUC__)
#define COLLECTION_COLD __attribute__((noinline, cold))
#elif defined(_MSC_VER)
#define COLLECTION_COLD __declspec(noinline)
#else
#define COLLECTION_COLD
#endif

/**
 * True if the item isn't a string, or is one that ends with the null that its
 * size counts.
 */
static inline bool isStringEnded(
	const CollectionKeyType * const keyType,
	const byte * const ptr,
	const uint32_t size) {
	return keyType->valueType != FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING ||
		keyType->getFinalSizeMethod == NULL ||
		(size > keyType->initialBytesCount && ptr[size - 1] == '\0');
}

/**
 * True if the bytes available from the pointer hold the whole item, whose
 * size is in its first bytes when it isn't the same for every item of its
 * type, and a string ends as it should. A stored value of a type that isn't
 * supported has no size to check.
 */
static inline bool isWholeItem(
	const CollectionKeyType * const keyType,
	const byte * const ptr,
	const uint64_t available,
	Exception *exception) {
	const uint32_t initial = keyType->initialBytesCount;
	if (initial > available) {
		return false;
	}
	if (keyType->getFinalSizeMethod == NULL ||
		keyType->getFinalSizeMethod ==
			fiftyoneDegreesThrowUnsupportedStoredValueType) {
		return true;
	}
	const uint32_t size = keyType->getFinalSizeMethod(ptr, exception);
	if (size < keyType->initialBytesCount || size > available) {
		return false;
	}
	return isStringEnded(keyType, ptr, size);
}

/**
 * True if an item of the type can be read at an index below the count of a
 * collection whose items all have the same size. Every such item is inside the
 * collection, so the type only has to be no larger than the items are. A
 * collection of single bytes can also be read in runs, which must end inside
 * it.
 */
static inline bool isFixedItem(
	const Collection * const collection,
	const CollectionKeyType * const keyType,
	const uint32_t index) {
	return keyType == NULL ||
		keyType->initialBytesCount <= collection->elementSize ||
		(collection->elementSize == 1 &&
		keyType->initialBytesCount <= collection->size &&
		index <= collection->size - keyType->initialBytesCount);
}

/**
 * Sets the exception and leaves the item holding nothing, including when
 * exceptions are disabled.
 * @return NULL for the caller to return
 */
COLLECTION_COLD static void* getMemoryFailed(
	Item *item,
	const StatusCode status,
	Exception *exception) {
	(void)status; // Not used when exceptions are disabled.
	(void)exception;
	GET_EXCEPTION_SET(status);
	DataReset(&item->data);
	item->handle = NULL;
	item->collection = NULL;
	return NULL;
}

static void* getMemoryVariable(
	const Collection *collection,
	const CollectionKey * const key,
	Item *item,
	Exception *exception) {
	CollectionMemory *memory = (CollectionMemory*)collection->state;
	if (key->indexOrOffset.offset >= collection->size) {
		return getMemoryFailed(
			item,
			COLLECTION_OFFSET_OUT_OF_RANGE,
			exception);
	}
	byte * const ptr = memory->firstByte + (size_t)COLLECTION_UNITS_TO_BYTES(
		COLLECTION_OFFSET_SHIFT(collection),
		key->indexOrOffset.offset);
	assert(ptr < memory->lastByte);

	if (key->keyType != NULL &&
		isWholeItem(
			key->keyType,
			ptr,
			(uint64_t)(memory->lastByte - ptr),
			exception) == false) {
		return getMemoryFailed(item, CORRUPT_DATA, exception);
	}
	item->data.ptr = ptr;
	item->collection = collection;
	return ptr;
}

/**
 * Gets an item whose type is larger than the items of the collection, which
 * only a run of single bytes can be, or sets the exception if there is no
 * such item. It has the same parameters as the get method, which then has
 * nothing to keep in case it is called.
 */
COLLECTION_COLD static void* getMemoryFixedOther(
	const Collection *collection,
	const CollectionKey * const key,
	Item *item,
	Exception *exception) {
	CollectionMemory *memory = (CollectionMemory*)collection->state;
	const uint32_t index = key->indexOrOffset.index;
	if (index >= collection->count) {
		return getMemoryFailed(
			item,
			COLLECTION_INDEX_OUT_OF_RANGE,
			exception);
	}
	if (isFixedItem(collection, key->keyType, index) == false) {
		return getMemoryFailed(item, CORRUPT_DATA, exception);
	}
	item->data.ptr = memory->firstByte +
		(uint64_t)index * collection->elementSize;
	item->collection = collection;
	return item->data.ptr;
}

static void* getMemoryFixed(
	const Collection *collection,
	const CollectionKey * const key,
	Item *item,
	Exception *exception) {
	CollectionMemory *memory = (CollectionMemory*)collection->state;
	const uint32_t index = key->indexOrOffset.index;
	const uint32_t elementSize = collection->elementSize;
	if (index >= collection->count || (
		key->keyType != NULL &&
		key->keyType->initialBytesCount > elementSize)) {
		return getMemoryFixedOther(collection, key, item, exception);
	}

	// Every item below the count is inside the collection.
	item->data.ptr = memory->firstByte + (uint64_t)index * elementSize;
	assert(item->data.ptr < memory->lastByte);
	item->collection = collection;
	return item->data.ptr;
}

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY

static void* getFile(
	const Collection *collection,
	const fiftyoneDegreesCollectionKey * const key,
	Item *item,
	Exception *exception) {
	CollectionFile *file = (CollectionFile*)collection->state;
	void *ptr = NULL;

	// Set the item's handle to the pointer at the start of the data item's
	// data structure following the read operation.
	item->handle = file->read(file, key, &item->data, exception);

	// If the read operation returned a pointer to the item's data then set
	// the collection for the item to the collection used so that it is
	// available when the memory used by the item is released. If the pointer
	// could not be retrieved then set the collection to NULL indicating that
	// no memory free operation is needed.
	if (EXCEPTION_OKAY && item->handle != NULL) {
		item->collection = collection;
		ptr = item->data.ptr;
	} else {
		GET_CLEAR_ITEM;
	}

	return ptr;
}

/**
 * Gets an item from the cache pointed to by the collection's state. If the
 * cache get method returns null or the item fetched is invalid, then the 
 * item's data is unset and null returned.
 * @param collection to use to retrieve the item. Must be of type cache.
 * @param key of the item to be retrieved.
 * @param item data structure to place the value in.
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 * @return a pointer to the data retrieved, or NULL if no data retrieved.
 */
static void* getFromCache(
	const Collection *collection,
	const fiftyoneDegreesCollectionKey * const key,
	Item *item,
	Exception *exception) {
	void *ptr = NULL;
	// Set the collection in the item passed to ensure it can be released when
	// the caller finishes with it.
	item->collection = collection;

	// Get the node from the cache or the loader. This method doesn't need
	// to know which.
	CollectionCache *cache = (CollectionCache*)collection->state;
	CacheNode *node = CacheGet(cache->cache, key, exception);
	
	if (EXCEPTION_OKAY && node != NULL) {

		// Set the handle in the item passed to ensure  it can be released when
		// the caller finishes with it.
		item->handle = node;

		// If the node was loaded correctly then set the item data to the
		// pointer in the node's data structure.
		if (node->data.ptr != NULL &&
			node->data.used > 0) {
			item->data = node->data;
			ptr = item->data.ptr;
		}
	}
	else {
		item->data.used = 0;
		item->handle = NULL;
	}

	return ptr;
}

/** The bits of the hash of a key that hold its offset or index. */
#define CACHE_KEY_OFFSET_BITS 32

/** The bits that hold the number of bytes at the start of the type. */
#define CACHE_KEY_INITIAL_BYTES_BITS 15

/**
 * Used by the cache to tell its items apart. An item is loaded with the size
 * of its type, so the same offset read as another type is another item.
 * @param key pointer to a collection key
 * @return the offset or index of the key with the type above it
 */
static int64_t hashCollectionKey(const void *key) {
	const CollectionKey * const collectionKey = (const CollectionKey*)key;
	const CollectionKeyType * const keyType = collectionKey->keyType;
	uint64_t type = 0;
	if (keyType != NULL) {
		type = (((uint64_t)keyType->valueType << 1) |
			(keyType->getFinalSizeMethod != NULL ? 1 : 0)) <<
			CACHE_KEY_INITIAL_BYTES_BITS;
		type ^= keyType->initialBytesCount;
	}
	return (int64_t)(type << CACHE_KEY_OFFSET_BITS |
		collectionKey->indexOrOffset.offset);
}

/**
 * Loads the data for the key into the data structure passed to the method.
 * @param state information used for the load operation.
 * @param data structure to be used to store the data loaded.
 * @param key for the item in the collection to be loaded.
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h.
 */
static void loaderCache(
	const void *state,
	Data *data,
	const void *key,
	Exception *exception) {
	Item item;
	Collection *collection = (Collection*)state;

	// Set the data used to 0 in case the read operation fails for any reason.
	data->used = 0;

	// Get the item from the source collection.
	DataReset(&item.data);
	if (collection->get(
		collection,
		(const CollectionKey *)key,
		&item,
		exception) != NULL &&
		EXCEPTION_OKAY) {

		// If the item from the source collection has bytes then copy them into
		// the cache node item ensuring sufficient memory is allocated first.
		if (item.data.used > 0 &&
			DataMalloc(data, item.data.allocated) != NULL) {

			// Copy the data from the collection into the cache.
			if (memcpy(
				data->ptr,
				item.data.ptr,
				item.data.used) == data->ptr) {

				// Set the number of used bytes to match the loaded item.
				data->used = item.data.used;
			}
		}
		else if (item.data.used > 0) {
			EXCEPTION_SET(INSUFFICIENT_MEMORY);
		}

		// Release the item from the source collection.
		COLLECTION_RELEASE(collection, &item);
	}
}

#endif

/**
 * True if the count and the length of the header agree. A count is only given
 * for items that all have the same size, so the length must be that many
 * whole items of at least one byte.
 */
static bool isCountInLength(const CollectionHeader *header) {
	return header->count == 0 ||
		(header->length >= header->count &&
		header->length % header->count == 0);
}

/**
 * The create methods below return NULL when they fail, having set the status to
 * why. The status means nothing when they work.
 */

static Collection* createCollection(
	size_t sizeOfState,
	CollectionHeader *header,
	const char * const typeName,
	StatusCode *status
	COLLECTION_SHIFT_PARAM) {
	if (isCountInLength(header) == false) {
		*status = CORRUPT_DATA;
		return NULL;
	}
	Collection *collection = (Collection*)Malloc(sizeof(Collection));
	if (collection != NULL) {
		collection->state = Malloc(sizeOfState);
		collection->typeName = typeName;
		if (collection->state != NULL) {
			collection->elementSize = header->count == 0 ?
				0 : header->length / header->count;
			collection->size = header->length;
			collection->count = header->count;
#ifdef FIFTYONE_DEGREES_LARGE_DATA_FILE_SUPPORT
			collection->offsetShift = offsetShift;
#endif
		}
		else {
			Free(collection);
			collection = NULL;
		}
	}
	if (collection == NULL) {
		*status = INSUFFICIENT_MEMORY;
	}
	return collection;
}

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY

static CollectionFile* readFile(CollectionFile *fileCollection, FILE *file) {

	// Set the count of items if not already set and the elements are of a
	// fixed size.
	if (fileCollection->collection->count == 0 &&
		fileCollection->collection->elementSize > 0) {
		fileCollection->collection->count = fileCollection->collection->size /
			fileCollection->collection->elementSize;
	}

	// Record the offset in the source file to the collection.
	fileCollection->offset = FileTell(file);

	// Move the file handle past the collection.
	if (FileSeek(
		file,
		(FileOffset)COLLECTION_UNITS_TO_BYTES(
			COLLECTION_OFFSET_SHIFT(fileCollection->collection),
			fileCollection->collection->size),
		SEEK_CUR) != 0) {
		return NULL;
	}

	return fileCollection;
}

static Collection* createFromFile(
	FILE *file,
	FilePool *reader,
	CollectionHeader *header,
	CollectionFileRead read,
	StatusCode *status
	COLLECTION_SHIFT_PARAM) {

	// Allocate the memory for the collection and file implementation.
	Collection *collection = createCollection(
		sizeof(CollectionFile),
		header,
		"CollectionFile",
		status
		COLLECTION_SHIFT_ARG(offsetShift));
	if (collection == NULL) {
		return NULL;
	}
	CollectionFile *fileCollection = (CollectionFile*)collection->state;
	fileCollection->collection = collection;
	fileCollection->reader = reader;

	// Use the read method provided to get records from the file.
	fileCollection->read = read;

	// Read the file data into the structure.
	if (readFile(fileCollection, file) == NULL) {
		*status = FILE_READ_ERROR;
		freeFileCollection(collection);
		return NULL;
	}

	// Set the get and release functions for the collection.
	collection->get = getFile;
	collection->release = releaseFile;
	collection->freeCollection = freeFileCollection;

	return collection;
}

#endif

static Collection* createFromFileToMemory(
	FILE *file,
	CollectionHeader header,
	StatusCode *status
	COLLECTION_SHIFT_PARAM) {
	const uint64_t length = (uint64_t)COLLECTION_UNITS_TO_BYTES(
		offsetShift,
		header.length);
	const size_t lengthInBytes = (size_t)length;
	if (lengthInBytes != length) {
		// More than can be asked for, where a size has 32 bits.
		*status = INSUFFICIENT_MEMORY;
		return NULL;
	}
	byte * const data = (byte*)Malloc(lengthInBytes * sizeof(byte));
	MemoryReader memory;

	memory.current = data;
	if (memory.current == NULL) {
		*status = INSUFFICIENT_MEMORY;
		Free(data);
		return NULL;
	}

	memory.startByte = memory.current;
	memory.length = (FileOffset)lengthInBytes;
	memory.lastByte = memory.current + memory.length;

	// Position the file reader at the start of the collection.
	if (FileSeek(file, (FileOffset)header.startPosition, SEEK_SET) != 0) {
		*status = FILE_READ_ERROR;
		Free(data);
		return NULL;
	}

	// Read the portion of the file into memory.
	if (fread(memory.startByte, 1, lengthInBytes, file) != lengthInBytes) {
		*status = FILE_READ_ERROR;
		Free(data);
		return NULL;
	}

	header.startPosition = 0;
	Collection * const result = collectionCreateFromMemory(
		&memory,
		header,
		status
		COLLECTION_SHIFT_ARG(offsetShift));

	if (result == NULL) {
		Free(data);
		return NULL;
	}

	((CollectionMemory*)result->state)->memoryToFree = data;

	return result;
}

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY

static Collection* createFromFileCached(
	FILE *file,
	FilePool *reader,
	CollectionHeader *header,
	uint32_t capacity,
	uint16_t concurrency,
	CollectionFileRead read,
	StatusCode *status
	COLLECTION_SHIFT_PARAM) {

	// Allocate the memory for the collection and implementation.
	Collection *collection = createCollection(
		sizeof(CollectionFile),
		header,
		"CollectionCache",
		status
		COLLECTION_SHIFT_ARG(offsetShift));
	if (collection == NULL) {
		return NULL;
	}
	CollectionCache *cache = (CollectionCache*)collection->state;
	cache->cache = NULL;

	// Create the file collection to be used with the cache.
	cache->source = createFromFile(
		file,
		reader,
		header,
		read,
		status
		COLLECTION_SHIFT_ARG(offsetShift));
	if (cache->source == NULL) {
		freeCacheCollection(collection);
		return NULL;
	}

	// Create the cache to be used with the collection.
	cache->cache = CacheCreate(
		capacity,
		concurrency,
		loaderCache,
		hashCollectionKey,
		cache->source);

	if (cache->cache == NULL) {
		*status = fiftyoneDegreesCacheIsCapacityValid(capacity, concurrency) ?
			INSUFFICIENT_MEMORY : INVALID_COLLECTION_CONFIG;
		// Only a cache owns its source, so with no cache it is freed here.
		cache->source->freeCollection(cache->source);
		freeCacheCollection(collection);
		return NULL;
	}

	// Copy the source information to the cache collection.
	collection->count = cache->source->count;
	collection->size = cache->source->size;

	// Set the get method for the collection.
	collection->get = getFromCache;
	collection->release = releaseCache;
	collection->freeCollection = freeCacheCollection;

	return collection;
}

/**
 * Creates a collection, selecting between full file mode, or adding a cache.
 */
static Collection* createFromFileMaybeCached(
	FILE *file,
	FilePool *reader,
	const CollectionConfig *config,
	CollectionHeader header,
	CollectionFileRead read,
	StatusCode *status
	COLLECTION_SHIFT_PARAM) {

	// Return the file position to the start of the collection ready to
	// read the next collection.
	if (FileSeek(file, header.startPosition, SEEK_SET) == 0) {

		// Choose between the cached or file based collection.
		if (config->capacity > 0 && config->concurrency > 0) {

			// If the collection should have a cache then set the next
			// collection to be cache based.
			return createFromFileCached(
				file,
				reader,
				&header,
				config->capacity,
				config->concurrency,
				read,
				status
				COLLECTION_SHIFT_ARG(offsetShift));
		}
		else {

			// If there is no cache then the entries will be fetched
			// directly from the source file.
			return createFromFile(
				file,
				reader,
				&header,
				read,
				status
				COLLECTION_SHIFT_ARG(offsetShift));
		}
	}

	*status = FILE_READ_ERROR;
	return NULL;
}

#endif

/**
 * Gets the length in bytes of the items. More than the header can store
 * becomes the most it can store, so that the length is never too short.
 */
static uint32_t getLengthOfItems(
	const uint32_t count,
	const uint32_t elementSize) {
	const uint64_t length = (uint64_t)count * elementSize;
	return length > UINT32_MAX ? UINT32_MAX : (uint32_t)length;
}

fiftyoneDegreesCollectionHeader fiftyoneDegreesCollectionHeaderFromMemory(
	fiftyoneDegreesMemoryReader *reader,
	uint32_t elementSize,
	bool isCount) {
	CollectionHeader header;
	if (reader->current + sizeof(uint32_t) > reader->lastByte) {
		// There is no header left to read, so there is no collection.
		header.startPosition = 0;
		header.length = header.count = 0;
		return header;
	}
	if (isCount) {
		// The next integer is the count of items in the data structure.
		header.count = UnalignedReadUint32(reader->current);
		header.length = getLengthOfItems(header.count, elementSize);
	}
	else {
		// The next integer is the size of the data structure.
		header.length = UnalignedReadUint32(reader->current);
		header.count = elementSize > 0 ? header.length / elementSize : 0;
	}

	// Advance the memory reader and record the start of the collection.
	if (MemoryAdvance(reader, sizeof(uint32_t))) {
		header.startPosition = (FileOffsetUnsigned)(reader->current - reader->startByte);
	}
	else {
		header.startPosition = 0;
	}
	
	return header;
}

static fiftyoneDegreesCollection* collectionCreateFromMemory(
	fiftyoneDegreesMemoryReader *reader,
	fiftyoneDegreesCollectionHeader header,
	fiftyoneDegreesStatusCode *status
	COLLECTION_SHIFT_PARAM) {

	// Validate the header and the reader are in sync at the correct position.
	if ((FileOffsetUnsigned)(reader->current - reader->startByte) !=
		header.startPosition) {
		*status = CORRUPT_DATA;
		return NULL;
	}

	// The memory must hold every byte of the collection. Checked before the
	// reader moves, as a position past the end can't always be a pointer.
	if (reader->current > reader->lastByte ||
		(uint64_t)COLLECTION_UNITS_TO_BYTES(offsetShift, header.length) >
			(uint64_t)(reader->lastByte - reader->current)) {
		*status = CORRUPT_DATA;
		return NULL;
	}

	// Allocate the memory for the collection and implementation.
	Collection *collection = createCollection(
		sizeof(CollectionMemory),
		&header,
		"CollectionMemory",
		status
		COLLECTION_SHIFT_ARG(offsetShift));
	if (collection == NULL) {
		return NULL;
	}
	CollectionMemory *memory = (CollectionMemory*)collection->state;

	// Configure the fields for the collection.
	memory->collection = collection;
	memory->memoryToFree = NULL;
	memory->collection->elementSize = header.count == 0 ?
		0 : header.length / header.count;
	memory->firstByte = reader->current;
	memory->lastByte = memory->firstByte + (size_t)COLLECTION_UNITS_TO_BYTES(
		offsetShift,
		memory->collection->size);

	// Assign the get and release functions for the collection.
	if (memory->collection->elementSize != 0) {
		collection->get = getMemoryFixed;
		memory->collection->count = memory->collection->size /
			memory->collection->elementSize;
	}
	else {
		collection->get = getMemoryVariable;
	}
	if (fiftyoneDegreesCollectionGetIsMemoryOnly()) {
		collection->release = NULL;
	}
	else {
		collection->release = releaseMemory;
	}
	collection->freeCollection = freeMemoryCollection;

	// Move over the structure and the size integer checking the move
	// operation was successful.
	if (MemoryAdvance(
		reader,
		(size_t)COLLECTION_UNITS_TO_BYTES(
			offsetShift,
			memory->collection->size)) == false) {
		*status = CORRUPT_DATA;
		collection->freeCollection(collection);
		collection = NULL;
	}

	return collection;
}

fiftyoneDegreesCollection* fiftyoneDegreesCollectionCreateFromMemory(
	fiftyoneDegreesMemoryReader *reader,
	fiftyoneDegreesCollectionHeader header) {
	StatusCode status;
	return collectionCreateFromMemory(
		reader,
		header,
		&status
		COLLECTION_SHIFT_ARG(0));
}

fiftyoneDegreesCollection* fiftyoneDegreesCollectionCreateFromMemoryWithStatus(
	fiftyoneDegreesMemoryReader *reader,
	fiftyoneDegreesCollectionHeader header,
	byte offsetShift,
	fiftyoneDegreesStatusCode *status) {
#ifdef FIFTYONE_DEGREES_LARGE_DATA_FILE_SUPPORT
	if (collectionOffsetShiftIsValid(header, offsetShift) == false) {
		*status = CORRUPT_DATA;
		return NULL;
	}
#else
	(void)offsetShift;
#endif
	return collectionCreateFromMemory(
		reader,
		header,
		status
		COLLECTION_SHIFT_ARG(offsetShift));
}

#ifdef FIFTYONE_DEGREES_LARGE_DATA_FILE_SUPPORT

fiftyoneDegreesCollection*
fiftyoneDegreesCollectionCreateFromMemoryWithOffsetShift(
	fiftyoneDegreesMemoryReader *reader,
	fiftyoneDegreesCollectionHeader header,
	byte offsetShift) {
	StatusCode status;
	return fiftyoneDegreesCollectionCreateFromMemoryWithStatus(
		reader,
		header,
		offsetShift,
		&status);
}

#endif

fiftyoneDegreesCollectionHeader fiftyoneDegreesCollectionHeaderFromFile(
	FILE *file,
	uint32_t elementSize,
	bool isCount) {
	fiftyoneDegreesCollectionHeader header;
	uint32_t sizeOrCount;

	// Get the size or count of the data structure in bytes.
	if (fread((void*)&sizeOrCount, sizeof(uint32_t), 1, file) == 1) {
		if (isCount) {
			// The integer is the count of items in the data structure.
			header.count = sizeOrCount;
			header.length = getLengthOfItems(header.count, elementSize);
		}
		else {
			// The integer is the size of the data structure.
			header.length = sizeOrCount;
			header.count = elementSize > 0 ? header.length / elementSize : 0;
		}
		header.startPosition = (FileOffsetUnsigned)FileTell(file);
	}
	else {
		header.startPosition = 0;
		header.length = header.count = 0;
	}

	return header;
}

/**
 * True if the file holds every byte of the collection the header describes.
 * The position in the file is left unchanged. The status is why not, and says
 * nothing where it does.
 */
static bool isInFile(
	FILE *file,
	const CollectionHeader *header,
	StatusCode *status
	COLLECTION_SHIFT_PARAM) {
	*status = FILE_READ_ERROR;
	const FileOffset position = FileTell(file);
	if (position < 0 || FileSeek(file, 0, SEEK_END) != 0) {
		return false;
	}
	const FileOffset length = FileTell(file);
	if (FileSeek(file, position, SEEK_SET) != 0 || length < 0) {
		return false;
	}
	*status = CORRUPT_DATA;
	return (uint64_t)header->startPosition <= (uint64_t)length &&
		(uint64_t)COLLECTION_UNITS_TO_BYTES(offsetShift, header->length) <=
			(uint64_t)length - (uint64_t)header->startPosition;
}

static fiftyoneDegreesCollection* collectionCreateFromFile(
	FILE *file,
	fiftyoneDegreesFilePool *reader,
	const fiftyoneDegreesCollectionConfig *config,
	fiftyoneDegreesCollectionHeader header,
	fiftyoneDegreesCollectionFileRead read,
	fiftyoneDegreesStatusCode *status
	COLLECTION_SHIFT_PARAM) {

	// A collection kept on file is not read until an item is fetched, so one
	// the file is too short to hold fails here, whatever the configuration.
	if (isInFile(
		file,
		&header,
		status
		COLLECTION_SHIFT_ARG(offsetShift)) == false) {
		return NULL;
	}

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY
	if (!config->loaded) {
		return createFromFileMaybeCached(
			file,
			reader,
			config,
			header,
			read,
			status
			COLLECTION_SHIFT_ARG(offsetShift));
	}
#else
	(void)reader;
	(void)config;
	(void)read;
#endif

	return createFromFileToMemory(
		file,
		header,
		status
		COLLECTION_SHIFT_ARG(offsetShift));
}

fiftyoneDegreesCollection* fiftyoneDegreesCollectionCreateFromFile(
	FILE *file,
	fiftyoneDegreesFilePool *reader,
	const fiftyoneDegreesCollectionConfig *config,
	fiftyoneDegreesCollectionHeader header,
	fiftyoneDegreesCollectionFileRead read) {
	StatusCode status;
	return collectionCreateFromFile(
		file,
		reader,
		config,
		header,
		read,
		&status
		COLLECTION_SHIFT_ARG(0));
}

fiftyoneDegreesCollection* fiftyoneDegreesCollectionCreateFromFileWithStatus(
	FILE *file,
	fiftyoneDegreesFilePool *reader,
	const fiftyoneDegreesCollectionConfig *config,
	fiftyoneDegreesCollectionHeader header,
	fiftyoneDegreesCollectionFileRead read,
	byte offsetShift,
	fiftyoneDegreesStatusCode *status) {
#ifdef FIFTYONE_DEGREES_LARGE_DATA_FILE_SUPPORT
	if (collectionOffsetShiftIsValid(header, offsetShift) == false) {
		*status = CORRUPT_DATA;
		return NULL;
	}
#else
	(void)offsetShift;
#endif
	return collectionCreateFromFile(
		file,
		reader,
		config,
		header,
		read,
		status
		COLLECTION_SHIFT_ARG(offsetShift));
}

#ifdef FIFTYONE_DEGREES_LARGE_DATA_FILE_SUPPORT

fiftyoneDegreesCollection*
fiftyoneDegreesCollectionCreateFromFileWithOffsetShift(
	FILE *file,
	fiftyoneDegreesFilePool *reader,
	const fiftyoneDegreesCollectionConfig *config,
	fiftyoneDegreesCollectionHeader header,
	fiftyoneDegreesCollectionFileRead read,
	byte offsetShift) {
	StatusCode status;
	return fiftyoneDegreesCollectionCreateFromFileWithStatus(
		file,
		reader,
		config,
		header,
		read,
		offsetShift,
		&status);
}

#endif

fiftyoneDegreesFileHandle* fiftyoneDegreesCollectionReadFilePosition(
	const fiftyoneDegreesCollectionFile *file,
	uint32_t offset,
	fiftyoneDegreesException *exception) {
	FileHandle *handle = NULL;

	// If the offset is outside the size of the collection then return NULL.
	if (offset < file->collection->size) {

		// Get the next free handle from the list of readers.
		handle = FileHandleGet(file->reader, exception);

		// A handle taken while an earlier failure is in the exception goes
		// back, as the caller does not use it.
		if (handle != NULL && EXCEPTION_FAILED) {
			FileHandleRelease(handle);
			handle = NULL;
		}
		if (handle != NULL) {

			// Move to the start of the record in the file handling success or 
			// failure of the operation via the status code.
			if (FileSeek(handle->file, file->offset + offset, SEEK_SET) != 0) {

				// Release the handle as the operation failed.
				FileHandleRelease(handle);
				EXCEPTION_SET(COLLECTION_FILE_SEEK_FAIL);
				handle = NULL;
			}
		}
	}
	else {
		EXCEPTION_SET(COLLECTION_OFFSET_OUT_OF_RANGE);
	}

	return handle;
}

/**
 * Reads the bytes at the position in the file with one call that leaves out
 * the stream's buffer, rather than a seek and a read that fills the buffer.
 * Only Visual Studio builds include the Windows headers, so other Windows
 * builds use the stream.
 *
 * With Visual Studio, ReadFile at a position moves the file pointer to the
 * end of the bytes read. The stream works out where its buffer is in the file
 * from the file pointer, and a later seek to a position it takes to be in the
 * buffer is served from the buffer. So the file pointer is put back where the
 * stream left it, and the buffer stays where the stream takes it to be.
 */
static StatusCode readFixed(
	FILE *file,
	byte *buffer,
	uint32_t length,
	uint64_t position) {
#if defined(_MSC_VER)
	OVERLAPPED overlapped;
	DWORD bytesRead = 0;
	LARGE_INTEGER zero, pointer;
	BOOL read;
	const HANDLE handle = (HANDLE)_get_osfhandle(_fileno(file));
	zero.QuadPart = 0;
	if (SetFilePointerEx(handle, zero, &pointer, FILE_CURRENT) == FALSE) {
		return COLLECTION_FILE_SEEK_FAIL;
	}
	memset(&overlapped, 0, sizeof(overlapped));
	overlapped.Offset = (DWORD)position;
	overlapped.OffsetHigh = (DWORD)(position >> 32);
	read = ReadFile(handle, buffer, length, &bytesRead, &overlapped);
	if (SetFilePointerEx(handle, pointer, NULL, FILE_BEGIN) == FALSE) {
		return COLLECTION_FILE_SEEK_FAIL;
	}
	return (read && bytesRead == length) ?
		SUCCESS : COLLECTION_FILE_READ_FAIL;
#elif defined(_WIN32)
	if (FileSeek(file, (FileOffset)position, SEEK_SET) != 0) {
		return COLLECTION_FILE_SEEK_FAIL;
	}
	return fread(buffer, length, 1, file) == 1 ?
		SUCCESS : COLLECTION_FILE_READ_FAIL;
#else
	const int descriptor = fileno(file);
	while (length > 0) {
		const off_t at = (off_t)position;
		if (at < 0 || (uint64_t)at != position) {
			return COLLECTION_FILE_SEEK_FAIL;
		}
		const ssize_t bytes = pread(descriptor, buffer, length, at);
		if (bytes <= 0) {
			return COLLECTION_FILE_READ_FAIL;
		}
		buffer += bytes;
		length -= (uint32_t)bytes;
		position += (uint64_t)bytes;
	}
	return SUCCESS;
#endif
}

void* fiftyoneDegreesCollectionReadFileFixed(
	const fiftyoneDegreesCollectionFile *file,
	const CollectionKey *key,
	fiftyoneDegreesData *data,
	fiftyoneDegreesException *exception) {
	void *ptr = NULL;
	FileHandle *handle = NULL;
	const uint32_t offset = key->indexOrOffset.index * file->collection->elementSize;
	const uint32_t lengthToRead =
		((key->keyType->initialBytesCount > file->collection->elementSize)
			? key->keyType->initialBytesCount
			: file->collection->elementSize);
	
	// Indicate that no data is being used at the start of the operation.
	data->used = 0;

	// If the index is outside the range of the collection then return NULL.
	if (key->indexOrOffset.index < file->collection->count) {

		// Get a handle to read the item with, checking the offset as
		// CollectionReadFilePosition does.
		if (offset >= file->collection->size) {
			EXCEPTION_SET(COLLECTION_OFFSET_OUT_OF_RANGE);
		}
		else if (isFixedItem(
			file->collection,
			key->keyType,
			key->indexOrOffset.index) == false) {
			EXCEPTION_SET(CORRUPT_DATA);
		}
		else {
			handle = FileHandleGet(file->reader, exception);
		}
		if (handle != NULL && EXCEPTION_OKAY) {

			// Ensure sufficient memory is allocated for the item being read.
			if (DataMalloc(data, lengthToRead) != NULL) {

				// Read the record from file to the cache node's data field.
				const StatusCode status = readFixed(
					handle->file,
					data->ptr,
					lengthToRead,
					(uint64_t)file->offset + offset);
				if (status == SUCCESS) {

					// Set the data structure to indicate a successful read.
					data->used = lengthToRead;
					ptr = data->ptr;
				}
				else {

					// The read failed so free the memory allocated and set the
					// status code.
					Free(data->ptr);
					DataReset(data);
					EXCEPTION_SET(status);
				}
			}
			else {
				EXCEPTION_SET(INSUFFICIENT_MEMORY);
			}

			// Release the file handle.
			FileHandleRelease(handle);
		}
		else if (handle != NULL) {

			// A handle taken while an earlier failure is in the exception is
			// not used.
			FileHandleRelease(handle);
		}
	}
	else {
		EXCEPTION_SET(COLLECTION_INDEX_OUT_OF_RANGE);
	}

	return ptr;
}

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY

static void* readFileVariable(
	const fiftyoneDegreesCollectionFile *fileCollection,
	FileHandle *handle,
	fiftyoneDegreesData *data,
	uint32_t offset,
	void *initial,
	const CollectionKeyType * const keyType,
	Exception *exception) {
	uint32_t bytesNeeded, leftToRead;
	void *ptr = NULL;
	const size_t initialSize = keyType->initialBytesCount;

	// The bytes from the start of the item to the end of the collection.
	const uint64_t available = (uint64_t)COLLECTION_UNITS_TO_BYTES(
		COLLECTION_OFFSET_SHIFT(fileCollection->collection),
		fileCollection->collection->size - offset);
	if (initialSize > available) {
		EXCEPTION_SET(CORRUPT_DATA);
		return NULL;
	}

	// Set the file position to the start of the item being read. The offset
	// is converted from the collection's offset units to bytes.
	if (FileSeek(
		handle->file,
		fileCollection->offset + (FileOffset)COLLECTION_UNITS_TO_BYTES(
			COLLECTION_OFFSET_SHIFT(fileCollection->collection),
			offset),
		SEEK_SET) == 0) {

		// Read the item header minus the last part of the structure 
		// that may not always be included with every item.
		if ((!initialSize) || (fread(initial, initialSize, 1, handle->file) == 1)) {

			// Calculate the number of bytes needed to store the item.
			bytesNeeded = keyType->getFinalSizeMethod ?
				keyType->getFinalSizeMethod(initial, exception) :
				(uint32_t)initialSize;
			if (EXCEPTION_FAILED) {
				return NULL;
			}
			if (bytesNeeded < initialSize || bytesNeeded > available) {
				EXCEPTION_SET(CORRUPT_DATA);
				return NULL;
			}

			// Ensure sufficient memory is allocated for the item being
			// read and that the header is copied to the data buffer
			// provided by the caller.
			if (DataMalloc(data, bytesNeeded) != NULL &&
				memcpy(data->ptr, initial, initialSize) == data->ptr) {

				// Read the rest of the item into the item's data 
				// field checking that the whole item was read.
				leftToRead = bytesNeeded - (uint32_t)initialSize;
				if (leftToRead > 0) {
					if (fread(data->ptr + initialSize,
						leftToRead,
						1,
						handle->file) != 1) {

						// The read failed so free the memory allocated and set
						// the status code. The data is reset so that nothing
						// frees the memory again or reads into it.
						Free(data->ptr);
						DataReset(data);
						EXCEPTION_SET(COLLECTION_FILE_READ_FAIL);
					}
					else if (isStringEnded(
						keyType,
						data->ptr,
						bytesNeeded) == false) {
						Free(data->ptr);
						DataReset(data);
						EXCEPTION_SET(CORRUPT_DATA);
					}
					else {

						// The whole item is in the data structure. Set the
						// bytes used and the pointer to be returned.
						data->used = bytesNeeded;
						ptr = data->ptr;
					}
				}
				else if (isStringEnded(
					keyType,
					data->ptr,
					bytesNeeded) == false) {
					Free(data->ptr);
					DataReset(data);
					EXCEPTION_SET(CORRUPT_DATA);
				}
				else {

					// The whole item is already in the data structure. Set the
					// bytes used and the pointer to be returned.
					data->used = bytesNeeded;
					ptr = data->ptr;
				}
			}
			else {
				EXCEPTION_SET(INSUFFICIENT_MEMORY);
			}
		}
		else {
			EXCEPTION_SET(COLLECTION_FILE_READ_FAIL);
		}
	}
	else {
		EXCEPTION_SET(COLLECTION_FILE_SEEK_FAIL);
	}

	return ptr;
}

#endif

void* fiftyoneDegreesCollectionReadFileVariable(
	const fiftyoneDegreesCollectionFile *fileCollection,
	fiftyoneDegreesData *data,
	const fiftyoneDegreesCollectionKey * const key,
	void *initial,
	fiftyoneDegreesException *exception) {
	void *ptr = NULL;

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY

	fiftyoneDegreesFileHandle *handle = NULL;

	// Indicate that no data is being used at the start of the operation.
	data->used = 0;

	// Check that the item offset is within the range available.
	if (key->indexOrOffset.offset < fileCollection->collection->size) {

		// Get the handle for the file operation.
		handle = FileHandleGet(fileCollection->reader, exception);

		// Check the handle is valid. If so then read the variable size data 
		// item.
		if (handle != NULL && EXCEPTION_OKAY) {

			ptr = readFileVariable(
				fileCollection,
				handle,
				data, 
				key->indexOrOffset.offset,
				initial,
				key->keyType,
				exception);
			FileHandleRelease(handle);
		}
		else if (handle != NULL) {

			// A handle taken while an earlier failure is in the exception is
			// not used.
			FileHandleRelease(handle);
		}
	}
	else {
		EXCEPTION_SET(COLLECTION_OFFSET_OUT_OF_RANGE);
	}

#else

	// There is no file to read from in a memory only build.
	(void)fileCollection;
	(void)data;
	(void)key;
	(void)initial;
	(void)exception;

#endif

	return ptr;
}

int32_t fiftyoneDegreesCollectionGetInteger32(
	const Collection * const collection,
	const uint32_t indexOrOffset,
	Exception * const exception) {
	Item item;
	int32_t value = 0;
	DataReset(&item.data);
	const CollectionKey itemKey = {
		{ indexOrOffset },
		CollectionKeyType_Integer,
	};
	if (collection->get(
		collection,
		&itemKey,
		&item,
		exception) != NULL) {
		value = UnalignedReadInt32(item.data.ptr);
		COLLECTION_RELEASE(collection, &item);
	}
	return value;
}

long fiftyoneDegreesCollectionBinarySearch(
	const fiftyoneDegreesCollection *collection,
	fiftyoneDegreesCollectionItem *item,
	fiftyoneDegreesCollectionIndexOrOffset lowerKey,
	fiftyoneDegreesCollectionIndexOrOffset upperKey,
	const fiftyoneDegreesCollectionKeyType * const keyType,
	void *state,
	fiftyoneDegreesCollectionItemComparer comparer,
	fiftyoneDegreesException *exception) {
    uint32_t upper = upperKey.index,
		lower = lowerKey.index,
		middle;
	int comparisonResult;
	// The caller can release the item whatever is found, so one that no get
	// sets must hold nothing.
	DataReset(&item->data);
	item->handle = NULL;
	item->collection = NULL;
	while (lower <= upper) {

		// Get the middle index for the next item to be compared.
		middle = lower + (upper - lower) / 2;

		const CollectionKey middleKey = {
			{ middle },
			keyType,
		};

		// Get the item from the collection checking for NULL or an error.
		if (collection->get(collection, &middleKey, item, exception) == NULL ||
			EXCEPTION_FAILED) {
			return 0;
		}
		
		// Perform the binary search using the comparer provided with the item
		// just returned.
		comparisonResult = comparer(state, item, middleKey, exception);
		if (EXCEPTION_FAILED) {
			COLLECTION_RELEASE(collection, item);
			return 0;
		}

		if (comparisonResult == 0) {
			return middle;
		}
		else if (comparisonResult > 0) {
			if (middle) { // guard against underflow of unsigned type
				upper = middle - 1;
			}
			else {
				lower += 1; // break once iteration finishes
			}
		}
		else {
			lower = middle + 1;
		}

		COLLECTION_RELEASE(collection, item);
	}

	// The item could not be found and no error occurred.
	return -1;
}

#ifndef FIFTYONE_DEGREES_MEMORY_ONLY

/**
 * Blocks of keys for each range held. A read starts from the first range that
 * ends after the start of the key's block, so more blocks mean fewer ranges
 * checked.
 */
#define COLLECTION_HELD_BLOCKS_PER_RANGE 16

/**
 * State of a collection that holds stretches of another collection in memory
 * and passes every other read to that collection.
 */
typedef struct collection_held_t {
	Collection *source; /* Reads whatever is not held */
	uint64_t bytes; /* Bytes held in the ranges */
	uint32_t unitBytes; /* Bytes in each unit of a key */
	uint32_t count; /* Number of ranges */
	fiftyoneDegreesCollectionHeldRange *ranges; /* In the order of their keys */
	uint32_t blockShift; /* Bits of a key below the number of its block */
	uint32_t blockCount; /* Blocks up to the end of the last range */
	uint32_t *blocks; /* The first range ending after each block starts */
} collectionHeld;

/**
 * Gets an item from the range that holds it, or from the source when no range
 * does. The key's block gives the first range that could hold it. An item that
 * starts in a range and doesn't end in it is got from the source, which has
 * the bytes after the range or sets the exception.
 */
static void* collectionHeldGet(
	const Collection *collection,
	const CollectionKey * const key,
	Item *item,
	Exception *exception) {
	const collectionHeld * const state =
		(const collectionHeld*)collection->state;
	const uint32_t position = key->indexOrOffset.offset;
	const uint32_t block = position >> state->blockShift;
	if (block < state->blockCount) {
		const fiftyoneDegreesCollectionHeldRange * const last =
			state->ranges + state->count;
		for (const fiftyoneDegreesCollectionHeldRange *range =
			state->ranges + state->blocks[block];
			range < last && range->first <= position;
			range++) {
			if (position < range->end) {
				byte * const ptr = range->memory + (size_t)(
					(uint64_t)(position - range->first) * state->unitBytes);
				if (key->keyType != NULL && (
					(collection->elementSize > 0 &&
					isFixedItem(
						collection,
						key->keyType,
						position) == false) ||
					isWholeItem(
						key->keyType,
						ptr,
						(uint64_t)(range->end - position) * state->unitBytes,
						exception) == false)) {
					break;
				}
				item->data.ptr = ptr;
				item->handle = NULL;
				item->collection = collection;
				return ptr;
			}
		}
	}
	void * const ptr = state->source->get(state->source, key, item, exception);
	if (item->collection != NULL) {
		item->collection = collection;
	}
	return ptr;
}

static void collectionHeldRelease(Item *item) {
	if (item->handle != NULL) {
		const collectionHeld * const state =
			(const collectionHeld*)item->collection->state;
		state->source->release(item);
	}
	else {
		DataReset(&item->data);
	}
}

static void collectionHeldFree(Collection *collection) {
	collectionHeld * const state = (collectionHeld*)collection->state;
	for (uint32_t i = 0; i < state->count; i++) {
		Free(state->ranges[i].memory);
	}
	FIFTYONE_DEGREES_COLLECTION_FREE(state->source);
	Free(state);
	Free(collection);
}

void fiftyoneDegreesCollectionHeldRangeAdd(
	fiftyoneDegreesCollectionHeldRange *ranges,
	uint32_t *count,
	const uint32_t first,
	const uint32_t end) {
	if (end > first) {
		ranges[*count].first = first;
		ranges[*count].end = end;
		ranges[*count].memory = NULL;
		(*count)++;
	}
}

void fiftyoneDegreesCollectionHeldRangeAddWithin(
	fiftyoneDegreesCollectionHeldRange *ranges,
	uint32_t *count,
	const uint32_t first,
	const uint32_t length,
	const uint32_t limit) {
	const uint64_t end = (uint64_t)first + length;
	fiftyoneDegreesCollectionHeldRangeAdd(
		ranges,
		count,
		first,
		end < limit ? (uint32_t)end : limit);
}

static int collectionHeldRangeCompareFirst(const void *a, const void *b) {
	const uint32_t x = ((const fiftyoneDegreesCollectionHeldRange*)a)->first;
	const uint32_t y = ((const fiftyoneDegreesCollectionHeldRange*)b)->first;
	return x < y ? -1 : (x > y ? 1 : 0);
}

/**
 * Puts the ranges in the order of their keys and joins those that meet,
 * returning the number left.
 */
static uint32_t collectionHeldRangesMerge(
	fiftyoneDegreesCollectionHeldRange *ranges,
	const uint32_t rangeCount) {
	uint32_t count = 0;
	if (rangeCount == 0) {
		return 0;
	}
	qsort(
		ranges,
		rangeCount,
		sizeof(fiftyoneDegreesCollectionHeldRange),
		collectionHeldRangeCompareFirst);
	for (uint32_t i = 0; i < rangeCount; i++) {
		if (count > 0 && ranges[i].first <= ranges[count - 1].end) {
			if (ranges[i].end > ranges[count - 1].end) {
				ranges[count - 1].end = ranges[i].end;
			}
		}
		else {
			ranges[count++] = ranges[i];
		}
	}
	return count;
}

static StatusCode collectionHeldCreate(
	Collection **collection,
	FILE *file,
	const uint64_t startPosition,
	const uint32_t unitBytes,
	fiftyoneDegreesCollectionHeldRange *ranges,
	const uint32_t count) {
	if (count == 0) {
		return SUCCESS;
	}
	const uint32_t end = ranges[count - 1].end;
	uint32_t shift = 0;
	while (((uint64_t)end >> shift) >
		(uint64_t)count * COLLECTION_HELD_BLOCKS_PER_RANGE) {
		shift++;
	}
	const uint32_t blockCount = ((end - 1) >> shift) + 1;
	collectionHeld * const state = (collectionHeld*)Malloc(
		sizeof(collectionHeld) +
		count * sizeof(fiftyoneDegreesCollectionHeldRange) +
		blockCount * sizeof(uint32_t));
	if (state == NULL) {
		return INSUFFICIENT_MEMORY;
	}
	Collection * const held = (Collection*)Malloc(sizeof(Collection));
	if (held == NULL) {
		Free(state);
		return INSUFFICIENT_MEMORY;
	}
	state->source = *collection;
	state->bytes = 0;
	state->unitBytes = unitBytes;
	state->count = 0;
	state->ranges = (fiftyoneDegreesCollectionHeldRange*)(state + 1);
	state->blockShift = shift;
	state->blockCount = blockCount;
	state->blocks = (uint32_t*)(state->ranges + count);
	for (uint32_t b = 0, r = 0; b < blockCount; b++) {
		while (r < count && ranges[r].end <= ((uint64_t)b << shift)) {
			r++;
		}
		state->blocks[b] = r;
	}
	*held = **collection;
	held->state = state;
	held->get = collectionHeldGet;
	held->release = collectionHeldRelease;
	held->freeCollection = collectionHeldFree;
	held->typeName = "CollectionHeld";
	*collection = held;

	for (uint32_t i = 0; i < count; i++) {
		const uint64_t bytes =
			(uint64_t)(ranges[i].end - ranges[i].first) * unitBytes;
		if (bytes > (uint64_t)SIZE_MAX) {
			return INSUFFICIENT_MEMORY;
		}
		byte * const memory = (byte*)Malloc((size_t)bytes);
		if (memory == NULL) {
			return INSUFFICIENT_MEMORY;
		}
		state->ranges[i] = ranges[i];
		state->ranges[i].memory = memory;
		state->count++;
		state->bytes += bytes;
		const uint64_t position =
			startPosition + (uint64_t)ranges[i].first * unitBytes;
		if (FileSeek(file, (FileOffset)position, SEEK_SET) != 0) {
			return COLLECTION_FILE_SEEK_FAIL;
		}
		if (fread(memory, 1, (size_t)bytes, file) != (size_t)bytes) {
			return COLLECTION_FILE_READ_FAIL;
		}
	}
	return SUCCESS;
}

StatusCode fiftyoneDegreesCollectionHeldCreate(
	Collection **collection,
	FILE *file,
	const uint64_t startPosition,
	const uint32_t unitBytes,
	fiftyoneDegreesCollectionHeldRange *ranges,
	const uint32_t rangeCount) {
	return collectionHeldCreate(
		collection,
		file,
		startPosition,
		unitBytes,
		ranges,
		collectionHeldRangesMerge(ranges, rangeCount));
}

StatusCode fiftyoneDegreesCollectionHeldApply(
	Collection **collection,
	FILE *file,
	CollectionHeader header,
	const byte shift,
	const bool replaceable,
	fiftyoneDegreesCollectionHeldRange *ranges,
	const uint32_t rangeCount,
	fiftyoneDegreesCollectionHeldCreateMethod create,
	void *createState) {
	static const fiftyoneDegreesCollectionConfig inMemory = { true, 0, 0 };
	const uint32_t unitBytes = (*collection)->elementSize > 0 ?
		(*collection)->elementSize : (uint32_t)1 << shift;
	const uint32_t count = collectionHeldRangesMerge(ranges, rangeCount);
	if (replaceable == false ||
		create == NULL ||
		count != 1 ||
		ranges[0].first > 0 ||
		(uint64_t)ranges[0].end * unitBytes <
			((uint64_t)header.length << shift)) {
		return collectionHeldCreate(
			collection,
			file,
			(uint64_t)header.startPosition,
			unitBytes,
			ranges,
			count);
	}
	// A collection of variable length records is created with no count.
	if ((*collection)->elementSize == 0) {
		header.count = 0;
	}
	Collection * const source = *collection;
	FIFTYONE_DEGREES_COLLECTION_FREE(source);
	return create(createState, &inMemory, header, collection);
}

StatusCode fiftyoneDegreesCollectionHeldScan(
	FILE *file,
	byte *buffer,
	const uint64_t position,
	uint32_t count,
	const uint32_t recordBytes,
	fiftyoneDegreesCollectionHeldScanMethod method,
	void *state) {
	if (count == 0) {
		return SUCCESS;
	}
	// The buffer must hold at least one record of at least one byte.
	if (recordBytes == 0 ||
		recordBytes > FIFTYONE_DEGREES_COLLECTION_HELD_SCAN_BUFFER_BYTES) {
		return CORRUPT_DATA;
	}
	if (FileSeek(file, (FileOffset)position, SEEK_SET) != 0) {
		return COLLECTION_FILE_SEEK_FAIL;
	}
	const uint32_t recordsInBuffer =
		FIFTYONE_DEGREES_COLLECTION_HELD_SCAN_BUFFER_BYTES / recordBytes;
	while (count > 0) {
		const uint32_t next = count < recordsInBuffer ? count : recordsInBuffer;
		if (fread(buffer, recordBytes, next, file) != next) {
			return COLLECTION_FILE_READ_FAIL;
		}
		for (uint32_t i = 0; i < next; i++) {
			method(state, buffer + (size_t)i * recordBytes);
		}
		count -= next;
	}
	return SUCCESS;
}

StatusCode fiftyoneDegreesCollectionHeldStringsInit(
	fiftyoneDegreesCollectionHeldStrings *strings,
	const uint32_t bytes) {
	memset(strings, 0, sizeof(fiftyoneDegreesCollectionHeldStrings));
	strings->bytes = bytes;
	strings->bucketCount =
		(bytes / FIFTYONE_DEGREES_COLLECTION_HELD_STRINGS_GAP_BYTES) + 1;
	strings->buckets = (fiftyoneDegreesCollectionHeldBucket*)Malloc(
		sizeof(fiftyoneDegreesCollectionHeldBucket) * strings->bucketCount);
	if (strings->buckets == NULL) {
		return INSUFFICIENT_MEMORY;
	}
	for (uint32_t i = 0; i < strings->bucketCount; i++) {
		strings->buckets[i].first = UINT32_MAX;
		strings->buckets[i].last = 0;
		strings->buckets[i].lastTag = 0;
	}
	return SUCCESS;
}

void fiftyoneDegreesCollectionHeldStringsAdd(
	fiftyoneDegreesCollectionHeldStrings *strings,
	const uint32_t offset,
	const uint32_t tag) {
	if (offset < strings->bytes) {
		fiftyoneDegreesCollectionHeldBucket * const bucket =
			&strings->buckets[
				offset / FIFTYONE_DEGREES_COLLECTION_HELD_STRINGS_GAP_BYTES];
		if (offset < bucket->first) {
			bucket->first = offset;
		}
		if (offset >= bucket->last) {
			bucket->last = offset;
			bucket->lastTag = tag;
		}
	}
}

StatusCode fiftyoneDegreesCollectionHeldStringsPlan(
	fiftyoneDegreesCollectionHeldStrings *strings,
	fiftyoneDegreesCollectionHeldStringEnd end,
	void *state,
	Exception *exception) {
	const uint32_t size = strings->bytes;
	uint32_t start = 0;
	uint32_t last = 0;
	uint32_t lastTag = 0;
	bool found = false;
	strings->ranges = (fiftyoneDegreesCollectionHeldRange*)Malloc(
		sizeof(fiftyoneDegreesCollectionHeldRange) *
		((size / FIFTYONE_DEGREES_COLLECTION_HELD_STRINGS_GAP_BYTES) + 2));
	if (strings->ranges == NULL) {
		return INSUFFICIENT_MEMORY;
	}
	for (uint32_t i = 0; i < strings->bucketCount; i++) {
		const fiftyoneDegreesCollectionHeldBucket * const bucket =
			&strings->buckets[i];
		if (bucket->first == UINT32_MAX) {
			continue;
		}
		if (found == false) {
			if (bucket->first >=
				FIFTYONE_DEGREES_COLLECTION_HELD_STRINGS_GAP_BYTES) {
				start = bucket->first;
			}
			found = true;
		}
		else if (bucket->first - last >=
			FIFTYONE_DEGREES_COLLECTION_HELD_STRINGS_GAP_BYTES) {
			const uint32_t stringEnd = end(state, last, lastTag, exception);
			if (EXCEPTION_FAILED) {
				return COLLECTION_FAILURE;
			}
			if (bucket->first > stringEnd &&
				bucket->first - stringEnd >=
				FIFTYONE_DEGREES_COLLECTION_HELD_STRINGS_GAP_BYTES) {
				fiftyoneDegreesCollectionHeldRangeAdd(
					strings->ranges,
					&strings->count,
					start,
					stringEnd);
				start = bucket->first;
			}
		}
		last = bucket->last;
		lastTag = bucket->lastTag;
	}
	if (found) {
		uint32_t stringEnd = end(state, last, lastTag, exception);
		if (EXCEPTION_FAILED) {
			return COLLECTION_FAILURE;
		}
		if (stringEnd > size ||
			size - stringEnd <
			FIFTYONE_DEGREES_COLLECTION_HELD_STRINGS_GAP_BYTES) {
			stringEnd = size;
		}
		fiftyoneDegreesCollectionHeldRangeAdd(
			strings->ranges,
			&strings->count,
			start,
			stringEnd);
	}
	return SUCCESS;
}

void fiftyoneDegreesCollectionHeldStringsFreeOffsets(
	fiftyoneDegreesCollectionHeldStrings *strings) {
	if (strings->buckets != NULL) {
		Free(strings->buckets);
		strings->buckets = NULL;
	}
}

void fiftyoneDegreesCollectionHeldStringsFree(
	fiftyoneDegreesCollectionHeldStrings *strings) {
	fiftyoneDegreesCollectionHeldStringsFreeOffsets(strings);
	if (strings->ranges != NULL) {
		Free(strings->ranges);
		strings->ranges = NULL;
	}
}

#endif
