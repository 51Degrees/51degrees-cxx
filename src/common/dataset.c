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

#include "dataset.h"
#include "fiftyone.h"

MAP_TYPE(ConfigBase)
#define CONFIG(d) ((ConfigBase*)d->config)

static StatusCode allocate(
	DataSetBase **replacement, 
	size_t dataSetSize) {
	*replacement = (DataSetBase*)Malloc(dataSetSize);
	return *replacement == NULL ? INSUFFICIENT_MEMORY : SUCCESS;
}

static StatusCode replace(
	ResourceManager *manager,
	DataSetBase *replacement,
	void(*freeDataSet)(void*)) {

	// Switch the active data set for the new one. If there is not enough
	// memory to do so, the data set in use stays, and the replacement is
	// freed with the engine's free method, which frees all it holds. The
	// value returned says which of them is in use.
	if (ResourceReplace(
		manager,
		replacement,
		&replacement->handle) == false) {
		freeDataSet(replacement);
		return INSUFFICIENT_MEMORY;
	}

	return SUCCESS;
}

/**
 * Gets the exception a reload passes to the init method. Some failures only an
 * exception can show, so there is always one, even if the caller has none.
 */
static Exception* getReloadException(Exception *exception, Exception *own) {
	if (exception == NULL) {
		exception = own;
		EXCEPTION_CLEAR;
	}
	return exception;
}

/**
 * Gets the status of the init method a reload called. That method returns
 * success for a failure only the exception shows, having stopped part way
 * through. An exception holding success was not cleared before the call, which
 * stops the method in the same way. An exception that says there was not enough
 * memory is the status whatever the methods in between made of it.
 */
static StatusCode getReloadStatus(StatusCode status, Exception *exception) {
#ifdef FIFTYONE_DEGREES_EXCEPTIONS_DISABLED
	(void)exception;
#else
	if (EXCEPTION_FAILED &&
		(status == SUCCESS || exception->status == INSUFFICIENT_MEMORY)) {
		return exception->status == SUCCESS ? INVALID_INPUT : exception->status;
	}
#endif
	return status;
}

/**
 * Sets the exception to the status of a reload that failed, where nothing has
 * set it. A caller can look at the exception alone.
 */
static StatusCode showReloadStatus(StatusCode status, Exception *exception) {
#ifdef FIFTYONE_DEGREES_EXCEPTIONS_DISABLED
	(void)exception;
#else
	if (status != SUCCESS && EXCEPTION_OKAY) {
		EXCEPTION_SET(status);
	}
#endif
	return status;
}

static StatusCode initWithTempFile(
	DataSetBase *dataSet,
	FileOffset bytesToCompare) {
	if (CONFIG(dataSet)->reuseTempFile == false ||
		FileGetExistingTempFile(
			dataSet->masterFileName,
			CONFIG(dataSet)->tempDirs,
			CONFIG(dataSet)->tempDirCount,
			bytesToCompare,
			dataSet->fileName) == false) {
		return FileNewTempFile(
			dataSet->masterFileName,
			CONFIG(dataSet)->tempDirs,
			CONFIG(dataSet)->tempDirCount,
			(char *)dataSet->fileName,
			sizeof(dataSet->fileName)/sizeof(dataSet->fileName[0]));
	}
	return SUCCESS;
}

fiftyoneDegreesStatusCode fiftyoneDegreesDataSetCopyTempDirs(
	fiftyoneDegreesDataSetBase *dataSet) {
	ConfigBase *config = (ConfigBase*)CONFIG(dataSet);
	const char **source = config->tempDirs;
	const int count = source == NULL ? 0 : config->tempDirCount;
	size_t size = count * sizeof(const char*);
	config->tempDirs = NULL;
	config->tempDirCount = 0;
	if (count <= 0) {
		return SUCCESS;
	}

	// The names follow the array in the same memory.
	for (int i = 0; i < count; i++) {
		size += strlen(source[i]) + 1;
	}
	const char **copy = (const char**)Malloc(size);
	if (copy == NULL) {
		return INSUFFICIENT_MEMORY;
	}
	char *name = (char*)(copy + count);
	for (int i = 0; i < count; i++) {
		const size_t length = strlen(source[i]) + 1;
		memcpy(name, source[i], length);
		copy[i] = name;
		name += length;
	}
	config->tempDirs = copy;
	config->tempDirCount = count;
	return SUCCESS;
}

void fiftyoneDegreesDataSetFree(fiftyoneDegreesDataSetBase *dataSet) {

	// Free the memory used for the index of property and profile values.
	if (dataSet->indexPropertyProfile != NULL) {
		IndicesPropertyProfileFree(dataSet->indexPropertyProfile);
		dataSet->indexPropertyProfile = NULL;
	}

	// Free the memory used by the unique headers.
	HeadersFree(dataSet->uniqueHeaders);
	dataSet->uniqueHeaders = NULL;

	// Free the override properties if any.
	if (dataSet->overridable != NULL) {
		OverridePropertiesFree(dataSet->overridable);
		dataSet->overridable = NULL;
	}

	// Free the memory used by the available properties.
	PropertiesFree(dataSet->available);
	dataSet->available = NULL;

	// Free the file handles and memory used by the reader.
	FilePoolRelease(&dataSet->filePool);

	// Free memory used to load the file into memory if still requires
	// if used.
	if (dataSet->memoryToFree != NULL) {
		Free(dataSet->memoryToFree);
		dataSet->memoryToFree = NULL;
	}

	// Delete the temp file if one was used.
	if (CONFIG(dataSet)->useTempFile == true) {
		FileDelete(dataSet->fileName);
	}

	// Free the data set's copy of the temp directories.
	if (CONFIG(dataSet)->tempDirs != NULL) {
		ConfigBase *config = (ConfigBase*)CONFIG(dataSet);
		Free((void*)config->tempDirs);
		config->tempDirs = NULL;
		config->tempDirCount = 0;
	}
}

void fiftyoneDegreesDataSetReset(fiftyoneDegreesDataSetBase *dataSet) {
	FilePoolReset(&dataSet->filePool);
	memset((char*)dataSet->fileName, 0, sizeof(dataSet->fileName));
	memset((char*)dataSet->masterFileName, 0, sizeof(dataSet->masterFileName));
	dataSet->memoryToFree = NULL;
	dataSet->isInMemory = false;
	dataSet->uniqueHeaders = NULL;
	dataSet->available = NULL;
	dataSet->overridable = NULL;
	dataSet->indexPropertyProfile = NULL;
	dataSet->config = NULL;
	dataSet->handle = NULL;
}

fiftyoneDegreesStatusCode fiftyoneDegreesDataSetInitProperties(
	fiftyoneDegreesDataSetBase *dataSet,
	fiftyoneDegreesPropertiesRequired *properties,
	void *state,
	fiftyoneDegreesPropertiesGetMethod getPropertyMethod,
	fiftyoneDegreesEvidencePropertiesGetMethod getEvidencePropertiesMethod) {
	uint32_t i;

	// Initialise the available properties.
	dataSet->available = PropertiesCreate(
		properties,
		state,
		getPropertyMethod,
		getEvidencePropertiesMethod);

	// The properties are only missing when there was no memory for them. Names
	// that are not in the data source leave an empty list.
	if (dataSet->available == NULL) {
		return INSUFFICIENT_MEMORY;
	}

	// Check there are properties available for retrieval.
	if (dataSet->available->count == 0) {
		return REQ_PROP_NOT_PRESENT;
	}

	// Check that all property names were successfully retrieved from the
	// data source.
	for (i = 0; i < dataSet->available->count; i++) {
		if (dataSet->available->items[i].name.data.ptr == NULL) {
			return COLLECTION_FAILURE;
		}
	}

	// Check that all the evidence properties were successfully retrived from
	// the data source.
	for (i = 0; i < dataSet->available->count; i++) {
		if (dataSet->available->items[i].evidenceProperties == NULL) {
			return INSUFFICIENT_MEMORY;
		}
		if (dataSet->available->items[i].evidenceProperties->capacity !=
			dataSet->available->items[i].evidenceProperties->count) {
			return COLLECTION_FAILURE;
		}
	}
	
	return SUCCESS;
}

fiftyoneDegreesStatusCode fiftyoneDegreesDataSetInitHeaders(
	fiftyoneDegreesDataSetBase *dataSet,
	void *state,
	fiftyoneDegreesHeadersGetMethod getHeaderMethod,
	fiftyoneDegreesException* exception) {

	// Initialise the unique HTTP headers.
	dataSet->uniqueHeaders = HeadersCreate(
		CONFIG(dataSet)->usesUpperPrefixedHeaders,
		state,
		getHeaderMethod,
		exception);

	// Check both the headers and properties were initialised.
	if (dataSet->uniqueHeaders == NULL) {
		return CORRUPT_DATA;
	}

	return SUCCESS;
}

fiftyoneDegreesStatusCode fiftyoneDegreesDataSetInitFromFile(
	fiftyoneDegreesDataSetBase *dataSet,
	const char *fileName,
	FileOffset bytesToCompare) {
	char *copiedString;
	// Add 1 for the null terminator
	size_t fileNameLength = strlen(fileName) + 1;

	// Check there is sufficient space to store the filename provided.
	if (fileNameLength > sizeof(dataSet->masterFileName) ||
		fileNameLength > sizeof(dataSet->fileName)) {
		return FILE_PATH_TOO_LONG;
	}

	// Use the file name provided as the master data file for the data set.
	// The length, including the null terminator, was checked against the
	// size of the buffer above, so copy exactly that many bytes.
	copiedString = (char*)memcpy(
		(char*)dataSet->masterFileName,
		fileName,
		fileNameLength);
	if (strncmp(fileName, copiedString, fileNameLength) != 0) {
		return CORRUPT_DATA;
	}

	// If temporary files should be used to enable the master data file to
	// be updated during a reload operation create or reuse a temporary
	// file.
	if (CONFIG(dataSet)->useTempFile == true) {
		return initWithTempFile(dataSet, bytesToCompare);
	}

	// Temporary files are not requested so use the master file name
	// as the working file name. The length was checked against the size of
	// the buffer above.
	copiedString = (char*)memcpy(
		(char*)dataSet->fileName,
		dataSet->masterFileName,
		fileNameLength);
	if (strncmp(dataSet->masterFileName, copiedString, fileNameLength) != 0) {
		return CORRUPT_DATA;
	}

	return SUCCESS;
}

bool fiftyoneDegreesDataSetIsTempFileLost(
	const fiftyoneDegreesDataSetBase *dataSet,
	fiftyoneDegreesStatusCode status) {
	FILE *file;
	if (status != FILE_NOT_FOUND ||
		dataSet->config == NULL ||
		CONFIG(dataSet)->useTempFile == false) {
		return false;
	}
	// The status is the same for a temporary file that could not be opened for
	// another reason, and the init methods delete the file when they fail, so
	// the two can't be told apart here.
	if (FileOpen(dataSet->masterFileName, &file) != SUCCESS) {
		return false;
	}
	fclose(file);
	return true;
}

fiftyoneDegreesStatusCode fiftyoneDegreesDataSetInitInMemory(
	fiftyoneDegreesDataSetBase *dataSet,
	fiftyoneDegreesMemoryReader *reader) {

	// Read the file into memory checking that the operation completed.
	StatusCode status = FileReadToByteArray(dataSet->fileName, reader);
	
	if (status == SUCCESS) {
		// Set the data set so that memory can be freed.
		dataSet->memoryToFree = reader->current;
	}

	return status;
}

fiftyoneDegreesDataSetBase* fiftyoneDegreesDataSetGet(
	fiftyoneDegreesResourceManager *manager) {
	return (DataSetBase*)ResourceHandleIncUse(manager)->resource;
}

void fiftyoneDegreesDataSetRelease(fiftyoneDegreesDataSetBase *dataSet) {
	ResourceHandleDecUse(dataSet->handle);
}

fiftyoneDegreesStatusCode fiftyoneDegreesDataSetReloadManagerFromMemory(
	fiftyoneDegreesResourceManager *manager,
	void *source,
	FileOffset length,
	size_t dataSetSize,
	fiftyoneDegreesDataSetInitFromMemoryMethod initDataSet,
	void(*freeDataSet)(void*),
	fiftyoneDegreesException *exception) {
	DataSetBase *replacement = NULL;
	DataSetBase *existing;
	const void *config;
	PropertiesRequired properties = PropertiesDefault;
	Exception ownException;
	exception = getReloadException(exception, &ownException);

	// Reference the properties and config from the existing data set in the
	// replacement. The existing data set is held until the replacement is in
	// use, so that another reload cannot free it meanwhile.
	existing = DataSetGet(manager);
	properties.existing = existing->available;
	config = existing->config;

	// Allocate memory for the replacement dataset.
	StatusCode status = allocate(&replacement, dataSetSize);
	if (status != SUCCESS) {
		// There is no data set to free the memory with, so free it here.
		if (config != NULL && ((const ConfigBase*)config)->freeData) {
			Free(source);
		}
		DataSetRelease(existing);
		return showReloadStatus(status, exception);
	}

	// There is no memory to free with the data set until initDataSet sets it,
	// which it does where the configuration has freeData set.
	replacement->memoryToFree = NULL;

	// Initialise the new data set with the data pointed to by source.
	status = initDataSet(
		replacement,
		config,
		&properties,
		source,
		length,
		exception);
	status = getReloadStatus(status, exception);
	if (status != SUCCESS) {
		// The engine's free method releases everything the partial
		// initialisation allocated, the file pool's open handles included.
		// Every init method resets the data set's pointers before anything
		// can fail, so it is safe on a partially initialised data set.
		freeDataSet(replacement);
		DataSetRelease(existing);
		return showReloadStatus(status, exception);
	}

	// Memory has no file name, so the replacement keeps the name of the file
	// the existing data set came from, and a reload from the original file
	// still finds it.
	memcpy(
		(char*)replacement->masterFileName,
		existing->masterFileName,
		sizeof(replacement->masterFileName));

	status = replace(manager, replacement, freeDataSet);
	DataSetRelease(existing);
	return showReloadStatus(status, exception);
}

fiftyoneDegreesStatusCode fiftyoneDegreesDataSetReloadManagerFromFile(
	fiftyoneDegreesResourceManager* manager,
	const char *fileName,
	size_t dataSetSize,
	fiftyoneDegreesDataSetInitFromFileMethod initDataSet,
	void(*freeDataSet)(void*),
	fiftyoneDegreesException *exception) {
	DataSetBase *replacement = NULL;
	DataSetBase *existing;
	const void *config;
	PropertiesRequired properties = PropertiesDefault;
	Exception ownException;
	exception = getReloadException(exception, &ownException);

	// Reference the properties and config from the existing data set in the
	// replacement. The existing data set is held until the replacement is in
	// use, so that another reload cannot free it meanwhile.
	existing = DataSetGet(manager);
	properties.existing = existing->available;
	config = existing->config;

	// Initialise again if the temporary file is deleted during the load.
	StatusCode status;
	int attempts = 0;
	bool lost;
	do {
		// Allocate memory for the replacement dataset.
		status = allocate(&replacement, dataSetSize);
		if (status != SUCCESS) {
			DataSetRelease(existing);
			return showReloadStatus(status, exception);
		}

		// Initialise the new data set with the properties of the current one.
		status = initDataSet(
			replacement,
			config,
			&properties,
			fileName,
			exception);
		status = getReloadStatus(status, exception);
		attempts++;
		lost = DataSetIsTempFileLost(replacement, status) &&
			attempts < FIFTYONE_DEGREES_DATASET_TEMP_FILE_ATTEMPTS;
		if (status != SUCCESS) {
			// The engine's free method releases everything the partial
			// initialisation allocated, the file pool's open handles
			// included. Every init method resets the data set's pointers
			// before anything can fail, so it is safe on a partially
			// initialised data set.
			freeDataSet(replacement);
			if (lost == false) {
				DataSetRelease(existing);
				return showReloadStatus(status, exception);
			}
			EXCEPTION_CLEAR;
		}
	} while (lost);

	status = replace(manager, replacement, freeDataSet);
	DataSetRelease(existing);
	return showReloadStatus(status, exception);
}