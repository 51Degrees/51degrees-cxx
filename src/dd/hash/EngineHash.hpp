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

#ifndef FIFTYONE_DEGREES_ENGINE_HASH_HPP
#define FIFTYONE_DEGREES_ENGINE_HASH_HPP

#include <sstream>
#include <string>
#include <vector>
#include "../../common/resource.h"
#include "../EvidenceDeviceDetection.hpp"
#include "../EngineDeviceDetection.hpp"
#include "../../common/RequiredPropertiesConfig.hpp"
#include "../../common/Date.hpp"
#include "../../common/overrides.h"
#include "ConfigHash.hpp"
#include "ResultsHash.hpp"
#include "MetaDataHash.hpp"

using namespace FiftyoneDegrees::Common;

namespace FiftyoneDegrees {
	namespace DeviceDetection {
		namespace Hash {
			/**
			 * Encapsulates the Hash engine class which implements
			 * #EngineDeviceDetection. This carries out processing using a
			 * Hash data set.
			 *
			 * An engine is constructed with a configuration, and either a
			 * data file, or an in memory data set, then used to process
			 * evidence in order to return a set of results. It also exposes
			 * methods to refresh the data using a new data set, and get
			 * properties relating to the data set being used by the engine.
			 *
			 * ## Usage Example
			 *
			 * ```
			 * using namespace FiftyoneDegrees::Common;
			 * using namespace FiftyoneDegrees::DeviceDetection;
			 * using namespace FiftyoneDegrees::DeviceDetection::Hash;
			 * ConfigHash *config;
			 * string dataFilePath;
			 * void *inMemoryDataSet;
			 * long inMemoryDataSetLength;
			 * RequiredPropertiesConfig *properties;
			 * EvidenceDeviceDetection *evidence;
			 *
			 * // Construct the engine from a data file
			 * EngineHash *engine = new EngineHash(
			 *     dataFilePath,
			 *     config,
			 *     properties);
			 *
			 * // Or from a data file which has been loaded into continuous
			 * // memory
			 * EngineHash *engine = new EngineHash(
			 *     inMemoryDataSet,
			 *     inMemoryDataSetLength,
			 *     config,
			 *     properties);
			 *
			 * // Process some evidence
			 * ResultsHash *results = engine->process(evidence);
			 *
			 * // Or just process a single User-Agent string
			 * ResultsHash *results = engine->process("some User-Agent");
			 *
			 * // Do something with the results
			 * // ...
			 *
			 * // Delete the results and the engine
			 * delete results;
			 * delete engine;
			 * ```
			 */
			class EngineHash : public EngineDeviceDetection {
				friend class ::EngineHashTests;
			public:
				/**
				 * @name Constructors
				 * @{
				 */

				 /**
				  * @copydoc Common::EngineBase::EngineBase
				  * The data set is constructed from the file provided.
				  * @param fileName path to the file containing the data file
				  * to load
				  */
				EngineHash(
					const char *fileName,
					ConfigHash *config,
					RequiredPropertiesConfig *properties);

				/**
				 * @copydoc Common::EngineBase::EngineBase
				 * The data set is constructed from the file provided.
				 * @param fileName path to the file containing the data file to
				 * load
				 */
				EngineHash(
					const string &fileName,
					ConfigHash *config,
					RequiredPropertiesConfig *properties);

				/**
				 * @copydoc Common::EngineBase::EngineBase
				 * The data set is constructed from data stored in memory
				 * described by the data and length parameters.
				 * @param data pointer to the memory containing the data set
				 * @param length size of the data in memory
				 */
				EngineHash(
					void *data,
					long length,
					ConfigHash *config,
					RequiredPropertiesConfig *properties);

				/**
				 * @copydoc Common::EngineBase::EngineBase
				 * The data set is constructed from data stored in memory
				 * described by the data and length parameters.
				 * @param data pointer to the memory containing the data set
				 * @param length size of the data in memory
				 */
				EngineHash(
					unsigned char data[],
					long length,
					ConfigHash *config,
					RequiredPropertiesConfig *properties);

				/**
				 * @}
				 * @name Engine Methods
				 * @{
				 */

				/**
				 * @copydoc EngineDeviceDetection::processDeviceDetection(EvidenceDeviceDetection*) const
				 */
				ResultsHash* process(EvidenceDeviceDetection *evidence) const;

				/**
				 * @copydoc EngineDeviceDetection::processDeviceDetection(const char*) const
				 */
				ResultsHash* process(const char *userAgent) const;

				/**
				 * Gets the ids of the profiles holding a value of a property,
				 * such as a NativeModel or a TAC, in the order of the data
				 * file, which is ascending profile id. A value held by several
				 * profiles gives all of them. Both names are matched exactly.
				 * For a property named with ConfigHash::setIndexedProperties
				 * the data set's index of profiles by value finds them.
				 * Otherwise every profile is read, which gives the same ids.
				 * @param propertyName name of the property
				 * @param valueName name of the value
				 * @return ids of the profiles holding the value, which is empty
				 * when none does
				 */
				std::vector<uint32_t> getProfileIdsForPropertyValue(
					const std::string &propertyName,
					const std::string &valueName) const;

				/**
				 * Gets the date that 51Degrees published a Hash data file
				 * from its header, without loading the file, so that an
				 * update can tell whether a new file is newer before loading
				 * it.
				 * @param fileName path to the data file
				 * @return the published date in the file's header
				 * @throws StatusCodeException when the file cannot be opened,
				 * is shorter than the header, is not of the version this
				 * library reads, holds a date that is not valid, or there is
				 * no memory to read the header
				 */
				static Date getPublishedTimeFromFile(const string &fileName);

				/**
				 * Gets the product name of a Hash data file from its header,
				 * without loading the file, so that an update at start-up can
				 * ask the Distributor for the product of the file it has. The
				 * name is "V4" followed by the tier, for example V4TAC, where
				 * getProduct() of an engine that loaded the file gives the
				 * tier alone.
				 * @param fileName path to the data file
				 * @return the product name the Distributor knows the file by
				 * @throws StatusCodeException when the file cannot be opened,
				 * ends before the name does, holds an empty tier, or is not of
				 * the version this library reads
				 */
				static string getProductFromFile(const string &fileName);

				/**
				 * @}
				 * @name Common::EngineBase Implementation
				 * @{
				 */

				void refreshData() const;

				void refreshData(const char *fileName) const;

				void refreshData(void *data, long length) const;

				void refreshData(unsigned char data[], long length) const;

				ResultsBase* processBase(EvidenceBase *evidence) const;

				Date getPublishedTime() const;

				Date getUpdateAvailableTime() const;

				string getDataFilePath() const;

				string getDataFileTempPath() const;

				string getProduct() const;

				string getType() const;

				/**
				 * @}
				 * @name DeviceDetection::EngineDeviceDetection Implementation
				 * @{
				 */

				ResultsDeviceDetection* processDeviceDetection(
					EvidenceDeviceDetection *evidence) const;

				ResultsDeviceDetection* processDeviceDetection(
					const char *userAgent) const;

				/**
				 * @}
				 */

			protected:
				/**
				 * Initialise the evidence keys and the metadata from the data
				 * set provided.
				 * @param dataSet pointer to the data used by the engine
				 */
				void init(fiftyoneDegreesDataSetHash *dataSet);

			private:
				/**
				 * Gets the evidence keys of a data set without changing the
				 * engine's own list.
				 * @param dataSet to get the keys of
				 * @return the evidence keys, in the order the data set lists
				 * them
				 */
				static vector<string> buildKeys(
					fiftyoneDegreesDataSetHash *dataSet);

				/**
				 * Rebuilds the evidence keys from the data set the resource
				 * manager now holds, after a refresh, so that getKeys()
				 * describes the data set in use. A new list is made only when
				 * the keys differ, and the list a caller holds is not changed.
				 */
				void reloadKeys() const;

				void initMetaData();

				void init();

				void* copyData(void *data, size_t length) const;
			};
		}
	}
}

#endif
