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

#include <memory>
#include "ResultsIpi.hpp"
#include "fiftyone.h"
#include "../common/wkbtot_pp.hpp"
#include "constantsIpi.h"
#include "../common/string_pp.hpp"

using namespace FiftyoneDegrees;
using namespace FiftyoneDegrees::Common;
using namespace FiftyoneDegrees::IpIntelligence;

#define RESULT(r,i) ((ResultIpi*)r->b.items + i)

/*
 * Gives the text of a stored value, the characters
 * writeStoredBinaryValueToStringStream writes into a stream, without the cost
 * of making a stream and copying the text out of it.
 * @param binaryValue the value
 * @param valueType the type the value is stored as
 * @param decimalPlaces the most places to write after the decimal point
 * @param exception set if the value is null or can't be written
 * @return the text, empty if it could not be written
 */
static string storedValueText(
	const StoredBinaryValue * const binaryValue,
	const PropertyValueType valueType,
	const uint8_t decimalPlaces,
	Exception * const exception) {
	string text;
	if (binaryValue == nullptr) {
		EXCEPTION_SET(FIFTYONE_DEGREES_STATUS_NULL_POINTER);
		return text;
	}
	char buffer[REASONABLE_WKT_STRING_LENGTH];
	char * const written = StoredBinaryValueToText(
		binaryValue,
		valueType,
		decimalPlaces,
		buffer,
		sizeof(buffer),
		exception);
	if (written != nullptr) {
		const std::unique_ptr<char, void (*)(char*)> allocated(
			written != buffer ? written : nullptr,
			[](char *memory) { Free(memory); });
		text.assign(written);
	}
	return text;
}

IpIntelligence::ResultsIpi::ResultsIpi(
	fiftyoneDegreesResultsIpi *results,
	shared_ptr<fiftyoneDegreesResourceManager> manager)
	: ResultsBase(&results->b, manager) {
	this->results = results;
}


IpIntelligence::ResultsIpi::~ResultsIpi() {
	ResultsIpiFree(results);
}

/*
 * Gives the text of each value of the property, as
 * fiftyoneDegreesResultsIpiGetValueTexts writes it.
 * @param requiredPropertyIndex the required property index
 * @param values the array which will hold the returned value string
 */
void 
IpIntelligence::ResultsIpi::getValuesInternal(int requiredPropertyIndex, vector<string> &values) {
	EXCEPTION_CREATE;
	char buffer[REASONABLE_WKT_STRING_LENGTH];
	uint32_t count = 0;
	char * const text = ResultsIpiGetValueTexts(
		results,
		requiredPropertyIndex,
		buffer,
		sizeof(buffer),
		&count,
		exception);
	EXCEPTION_THROW;
	if (text == nullptr) {
		throw NoValuesAvailableException();
	}
	const std::unique_ptr<char, void (*)(char*)> allocated(
		text != buffer ? text : nullptr,
		[](char *memory) { Free(memory); });

	// Each value's text ends with a null, and the next value follows it.
	values.reserve(count);
	const char *next = text;
	for (uint32_t i = 0; i < count; i++) {
		values.emplace_back(next);
		next += values.back().size() + 1;
	}
}

fiftyoneDegreesPropertyValueType
IpIntelligence::ResultsIpi::getPropertyValueType(
    int requiredPropertyIndex,
    fiftyoneDegreesException *exception) {
    // Default to string type. Consumers of
    // this function should always check for exception status
    fiftyoneDegreesPropertyValueType valueType
        = FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING; // overwritten later
    DataSetIpi *dataSet = (DataSetIpi*)results->b.dataSet;

	// Work out the property index from the required property index.
	uint32_t propertyIndex = PropertiesGetPropertyIndexFromRequiredIndex(
		dataSet->b.b.available,
		requiredPropertyIndex);

	// Set the property that will be available in the results structure. 
	// This may also be needed to work out which of a selection of results 
	// are used to obtain the values.
	Property *property = PropertyGet(
		dataSet->properties,
		propertyIndex,
		&results->propertyItem,
		exception);
    if (property != NULL && EXCEPTION_OKAY) {
        valueType = (fiftyoneDegreesPropertyValueType)property->valueType;
    }
    return valueType;
}

Common::Value<IpIntelligence::IpAddress>
IpIntelligence::ResultsIpi::getValueAsIpAddress(
    int requiredPropertyIndex) {
    return valueAsIpAddressAt(
        requiredPropertyIndex);
}

Common::Value<IpIntelligence::IpAddress>
IpIntelligence::ResultsIpi::valueAsIpAddressAt(int requiredPropertyIndex) {
    EXCEPTION_CREATE;
    const WeightedItem *valuesItems;
    Common::Value<IpAddress> result;
    if (!(hasValuesInternal(requiredPropertyIndex)))
    {
        fiftyoneDegreesResultsNoValueReason reason =
			getNoValueReasonInternal(requiredPropertyIndex);
		result.setNoValueReason(
			reason,
			getNoValueMessageInternal(reason));
    }
    else {
        getPropertyValueType(requiredPropertyIndex, exception);
        if (EXCEPTION_OKAY) {
            const DataSetIpi * const dataSet = (DataSetIpi*)results->b.dataSet;
            const int propertyIndex = PropertiesGetPropertyIndexFromRequiredIndex(
                dataSet->b.b.available,
                requiredPropertyIndex);
            const PropertyValueType storedValueType = PropertyGetStoredTypeByIndex(
                dataSet->propertyTypes,
                propertyIndex,
                exception);
            EXCEPTION_THROW;

            if (storedValueType == FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_IP_ADDRESS) {
                // Get a pointer to the first value item for the property.
                valuesItems = ResultsIpiGetValues(results, requiredPropertyIndex, exception);
                EXCEPTION_THROW;
                
                if (valuesItems == NULL) {
                    // No pointer to values was returned.
                    throw NoValuesAvailableException();
                }
                
                // Add the values in their original form to the result.
                if (results->values.count > 1) {
                    result.setNoValueReason(
                        FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_TOO_MANY_VALUES,
                        nullptr);
                }
                else {
                    IpAddress ipAddress;
                    const VarLengthByteArray * const rawIpAddress = (const VarLengthByteArray *)valuesItems->item.data.ptr;
                    const unsigned char * const ipAddressBytes =
                        &rawIpAddress->firstByte;
                    const IpType rawIpType = (rawIpAddress->size == IPV4_LENGTH) ? IP_TYPE_IPV4 :
                    ((rawIpAddress->size == IPV6_LENGTH) ? IP_TYPE_IPV6
                        : IP_TYPE_INVALID);
                    if (ipAddressBytes != NULL) {
                        ipAddress = IpAddress(
                            ipAddressBytes, rawIpType);
                    }
                    result.setValue(ipAddress);
                }
            }
            else {
                // Default to the smallest IP address
                if (results->items[0].type == IP_TYPE_IPV4) {
                    result.setValue(IpAddress("0.0.0.0"));
                }
                else {
                    result.setValue(IpAddress("0000:0000:0000:0000:0000:0000:0000:0000"));
                }
            }
        }
    }
    return result;
}

Common::Value<IpIntelligence::IpAddress>
IpIntelligence::ResultsIpi::getValueAsIpAddress(const char *propertyName) {
    return valueAsIpAddressAt(
        ResultsBase::getRequiredPropertyIndex(propertyName));
}

Common::Value<IpIntelligence::IpAddress>
IpIntelligence::ResultsIpi::getValueAsIpAddress(const string &propertyName) {
    return valueAsIpAddressAt(
        ResultsBase::getRequiredPropertyIndex(propertyName.c_str()));
}

Common::Value<IpIntelligence::IpAddress>
IpIntelligence::ResultsIpi::getValueAsIpAddress(const string *propertyName) {
    return valueAsIpAddressAt(
        ResultsBase::getRequiredPropertyIndex(propertyName->c_str()));
}

Common::Value<IpIntelligence::IpAddress>
IpIntelligence::ResultsIpi::getTargetIpAddress() {
    Common::Value<IpAddress> result;
    // Every result in the array is built from the same input address, so
    // the first one carries the address that the lookup resolved.
    const ResultIpi * const firstResult =
        (results != nullptr && results->count > 0)
            ? &results->items[0]
            : nullptr;
    const IpType targetType = (firstResult != nullptr)
        ? static_cast<IpType>(firstResult->targetIpAddress.type)
        : IP_TYPE_INVALID;
    if (targetType == IP_TYPE_INVALID) {
        const fiftyoneDegreesResultsNoValueReason reason =
            FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_NO_RESULTS;
        result.setNoValueReason(
            reason,
            getNoValueMessageInternal(reason));
    }
    else {
        result.setValue(IpAddress(
            firstResult->targetIpAddress.value,
            targetType));
    }
    return result;
}

Common::Value<vector<WeightedValue<bool>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedBoolList(
    int requiredPropertyIndex) {
    return valuesAsWeightedBoolListAt(
        requiredPropertyIndex);
}

Common::Value<vector<WeightedValue<bool>>>
IpIntelligence::ResultsIpi::valuesAsWeightedBoolListAt(
    int requiredPropertyIndex) {
    EXCEPTION_CREATE;
    uint32_t i;
    const WeightedItem *valuesItems;
    Common::Value<vector<WeightedValue<bool>>> result;
    vector<WeightedValue<bool>> values;
    if (!(hasValuesInternal(requiredPropertyIndex)))
    {
        fiftyoneDegreesResultsNoValueReason reason =
			getNoValueReasonInternal(requiredPropertyIndex);
		result.setNoValueReason(
			reason,
			getNoValueMessageInternal(reason));
    }
    else {
        getPropertyValueType(requiredPropertyIndex, exception);
        if (EXCEPTION_OKAY) {
            // Get a pointer to the first value item for the property.
            valuesItems = ResultsIpiGetValues(results, requiredPropertyIndex, exception);
            EXCEPTION_THROW;

            if (valuesItems == NULL) {
                // No pointer to values was returned.
                throw NoValuesAvailableException();
            }

            const DataSetIpi * const dataSet = (DataSetIpi*)results->b.dataSet;
            const int propertyIndex = PropertiesGetPropertyIndexFromRequiredIndex(
                dataSet->b.b.available,
                requiredPropertyIndex);
            const PropertyValueType storedValueType = PropertyGetStoredTypeByIndex(
                dataSet->propertyTypes,
                propertyIndex,
                exception);
            EXCEPTION_THROW;

            // Set enough space in the vector for all the strings that will be
            // inserted.
            values.reserve(results->values.count);

            // Add the values in their original form to the result.
            for (i = 0; i < results->values.count; i++) {
                WeightedValue<bool> weightedBool;
                weightedBool.setValue(StoredBinaryValueToBoolOrDefault(
                    (const StoredBinaryValue *)valuesItems[i].item.data.ptr,
                    storedValueType,
                    false));
                weightedBool.setRawWeight(valuesItems[i].rawWeighting);
                values.push_back(weightedBool);
            }
            result.setValue(values);
        }
    }
    return result;
}

Common::Value<vector<WeightedValue<bool>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedBoolList(
    const char *propertyName) {
  return valuesAsWeightedBoolListAt(
      ResultsBase::getRequiredPropertyIndex(propertyName));
}

Common::Value<vector<WeightedValue<bool>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedBoolList(
    const string &propertyName) {
  return valuesAsWeightedBoolListAt(
      ResultsBase::getRequiredPropertyIndex(propertyName.c_str()));
}

Common::Value<vector<WeightedValue<bool>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedBoolList(
    const string *propertyName) {
  return valuesAsWeightedBoolListAt(
      ResultsBase::getRequiredPropertyIndex(propertyName->c_str()));
}

Common::Value<vector<WeightedValue<string>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedStringList(
    int requiredPropertyIndex) {
    return valuesAsWeightedStringListAt(
        requiredPropertyIndex);
}

Common::Value<vector<WeightedValue<string>>>
IpIntelligence::ResultsIpi::valuesAsWeightedStringListAt(
    const int requiredPropertyIndex) {

    vector<WeightedValue<string>> values;
    Common::Value<vector<WeightedValue<string>>> result;
    iterateWeightedValues(
        requiredPropertyIndex,
        [&result](const fiftyoneDegreesResultsNoValueReason reason, const char * const reasonStr) {
            result.setNoValueReason(reason, reasonStr);
        },
        [&values](const uint32_t count) {
            values.reserve(count);
        },
        [&values](
            const StoredBinaryValue * const binaryValue,
            const PropertyValueType storedValueType,
            const uint32_t rawWeighting,
            Exception * const exception) {
            WeightedValue<string> weightedString;
            string text = storedValueText(
                binaryValue,
                storedValueType,
                DefaultWktDecimalPlaces,
                exception);
            EXCEPTION_THROW;
            weightedString.setValue(std::move(text));
            weightedString.setRawWeight(rawWeighting);
            values.push_back(std::move(weightedString));
        },
        [&result, &values] {
            result.setValue(std::move(values));
        });
    return result;
}

void IpIntelligence::ResultsIpi::iterateWeightedValues(
    int requiredPropertyIndex,
    const std::function<void(
        fiftyoneDegreesResultsNoValueReason reason,
        const char *reasonStr)>& onNoValue,
    const std::function<void(uint32_t count)>& onValuesCount,
    const std::function<void(
        const StoredBinaryValue *binaryValue,
        PropertyValueType storedValueType,
        uint32_t rawWeighting,
        Exception *exception)>& onEachValue,
    const std::function<void()>& onAfterValues) {

    EXCEPTION_CREATE;
    uint32_t i;
    if (!(hasValuesInternal(requiredPropertyIndex)))
    {
        fiftyoneDegreesResultsNoValueReason reason =
			getNoValueReasonInternal(requiredPropertyIndex);
		onNoValue(reason, getNoValueMessageInternal(reason));
    }
    else {
        const DataSetIpi * const dataSet = static_cast<DataSetIpi *>(results->b.dataSet);
        const uint32_t propertyIndex = PropertiesGetPropertyIndexFromRequiredIndex(
            dataSet->b.b.available,
            requiredPropertyIndex);
        fiftyoneDegreesPropertyValueType storedValueType = PropertyGetStoredTypeByIndex(
            dataSet->propertyTypes,
            propertyIndex,
            exception);
        EXCEPTION_THROW;
        // Get a pointer to the first value item for the property.
        const WeightedItem * const valuesItems = ResultsIpiGetValues(
            results,
            requiredPropertyIndex,
            exception);
        EXCEPTION_THROW;

        if (valuesItems == nullptr) {
            // No pointer to values was returned.
            throw NoValuesAvailableException();
        }

        // Set enough space in the vector for all the strings that will be
        // inserted.
        onValuesCount(results->values.count);

        // Add the values in their original form to the result.
        for (i = 0; i < results->values.count; i++) {
            onEachValue(
                reinterpret_cast<const StoredBinaryValue *>(valuesItems[i].item.data.ptr),
                storedValueType,
                valuesItems[i].rawWeighting,
                exception);
        }
        onAfterValues();
    }
}

Common::Value<vector<WeightedValue<string>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedStringList(
    const char *propertyName) {
    return valuesAsWeightedStringListAt(
        ResultsBase::getRequiredPropertyIndex(propertyName));
}

Common::Value<vector<WeightedValue<std::vector<uint8_t>>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedUTF8StringList(const string &propertyName) {
    return valuesAsWeightedUTF8StringListAt(
        ResultsBase::getRequiredPropertyIndex(propertyName.c_str()));
}

Common::Value<vector<WeightedValue<std::vector<uint8_t>>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedUTF8StringList(
    const char *propertyName) {
    return valuesAsWeightedUTF8StringListAt(
        ResultsBase::getRequiredPropertyIndex(propertyName));
}

Common::Value<vector<WeightedValue<std::vector<uint8_t>>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedUTF8StringList(
    int requiredPropertyIndex) {
    return valuesAsWeightedUTF8StringListAt(
        requiredPropertyIndex);
}

Common::Value<vector<WeightedValue<std::vector<uint8_t>>>>
IpIntelligence::ResultsIpi::valuesAsWeightedUTF8StringListAt(
    int requiredPropertyIndex) {

    vector<WeightedValue<std::vector<uint8_t>>> values;
    Common::Value<vector<WeightedValue<std::vector<uint8_t>>>> result;
    iterateWeightedValues(
        requiredPropertyIndex,
        [&result](const fiftyoneDegreesResultsNoValueReason reason, const char * const reasonStr) {
            result.setNoValueReason(reason, reasonStr);
        },
        [&values](const uint32_t count) {
            values.reserve(count);
        },
        [&values](
            const StoredBinaryValue * const binaryValue,
            const PropertyValueType storedValueType,
            const uint32_t rawWeighting,
            Exception * const exception) {
            WeightedValue<std::vector<uint8_t>> weightedByteVector;
            std::vector<uint8_t> byteVector;
            if (storedValueType == FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING) {
                const String * const rawString = reinterpret_cast<const String *>(binaryValue);
                byteVector.reserve(rawString->size);
                if (rawString->size) {
                    const uint8_t * const firstByte = reinterpret_cast<const uint8_t *>(&rawString->value);
                    const uint8_t * pastLastByte = firstByte + rawString->size;
                    // strip NUL-terminator
                    if (!*(pastLastByte - 1)) {
                        --pastLastByte;
                    }
                    byteVector.assign(firstByte, pastLastByte);
                }
            } else {
                const std::string valueAsString = storedValueText(
                    binaryValue,
                    storedValueType,
                    DefaultWktDecimalPlaces,
                    exception);
                EXCEPTION_THROW;
                byteVector.reserve(valueAsString.size());
                const uint8_t * const firstByte = reinterpret_cast<const uint8_t *>(valueAsString.c_str());
                byteVector.assign(firstByte, firstByte + valueAsString.size());
            }
            weightedByteVector.setValue(std::move(byteVector));
            weightedByteVector.setRawWeight(rawWeighting);
            values.push_back(std::move(weightedByteVector));
        },
        [&result, &values] {
            result.setValue(std::move(values));
        });
    return result;
}

Common::Value<std::vector<uint8_t>>
IpIntelligence::ResultsIpi::getValueAsUTF8String(const string &propertyName) {
    return valueAsUTF8StringAt(
        ResultsBase::getRequiredPropertyIndex(propertyName.c_str()));
}

Common::Value<std::vector<uint8_t>>
IpIntelligence::ResultsIpi::getValueAsUTF8String(
    const char *propertyName) {
    return valueAsUTF8StringAt(
        ResultsBase::getRequiredPropertyIndex(propertyName));
}

Common::Value<std::vector<uint8_t>>
IpIntelligence::ResultsIpi::getValueAsUTF8String(
    int requiredPropertyIndex) {
    return valueAsUTF8StringAt(
        requiredPropertyIndex);
}

Common::Value<std::vector<uint8_t>>
IpIntelligence::ResultsIpi::valueAsUTF8StringAt(
    int requiredPropertyIndex) {

    Common::Value<std::vector<uint8_t>> result;
    std::vector<uint8_t> byteVector;
    uint32_t itemsCount = 0;
    iterateWeightedValues(
        requiredPropertyIndex,
        [&result](const fiftyoneDegreesResultsNoValueReason reason, const char * const reasonStr) {
            result.setNoValueReason(reason, reasonStr);
        },
        [&itemsCount](const uint32_t count) {
            itemsCount = count;
        },
        [&itemsCount, &byteVector](
            const StoredBinaryValue * const binaryValue,
            const PropertyValueType storedValueType,
            const uint32_t /* rawWeighting */,
            Exception * const exception) {
            if (itemsCount != 1) {
                return;
            }
            if (storedValueType == FIFTYONE_DEGREES_PROPERTY_VALUE_TYPE_STRING) {
                const String * const rawString = reinterpret_cast<const String *>(binaryValue);
                byteVector.reserve(rawString->size);
                if (rawString->size) {
                    const uint8_t * const firstByte = reinterpret_cast<const uint8_t *>(&rawString->value);
                    const uint8_t * pastLastByte = firstByte + rawString->size;
                    // strip NUL-terminator
                    if (!*(pastLastByte - 1)) {
                        --pastLastByte;
                    }
                    byteVector.assign(firstByte, pastLastByte);
                }
            } else {
                const std::string valueAsString = storedValueText(
                    binaryValue,
                    storedValueType,
                    DefaultWktDecimalPlaces,
                    exception);
                EXCEPTION_THROW;
                byteVector.reserve(valueAsString.size());
                const uint8_t * const firstByte = reinterpret_cast<const uint8_t *>(valueAsString.c_str());
                byteVector.assign(firstByte, firstByte + valueAsString.size());
            }
        },
        [this, &result, &byteVector, &itemsCount] {
            switch (itemsCount) {
                case 0:
                    result.setNoValueReason(
                        FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_NO_RESULTS,
                        getNoValueMessageInternal(
                            FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_NO_RESULTS));
                    break;
                case 1:
                    result.setValue(byteVector);
                    break;
                default:
                    result.setNoValueReason(
                        FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_TOO_MANY_VALUES,
                        getNoValueMessageInternal(
                            FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_TOO_MANY_VALUES));
                    break;
            }
        });
    return result;
}

Common::Value<vector<WeightedValue<string>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedStringList(
    const string &propertyName) {
    return valuesAsWeightedStringListAt(
        ResultsBase::getRequiredPropertyIndex(propertyName.c_str()));
}

Common::Value<vector<WeightedValue<string>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedStringList(
    const string *propertyName) {
    return valuesAsWeightedStringListAt(
        ResultsBase::getRequiredPropertyIndex(propertyName->c_str()));
}

Common::Value<vector<WeightedValue<string>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedWKTStringList(
    const int requiredPropertyIndex,
    const byte decimalPlaces) {
    return valuesAsWeightedWKTStringListAt(
        requiredPropertyIndex,
        decimalPlaces);
}

Common::Value<vector<WeightedValue<string>>>
IpIntelligence::ResultsIpi::valuesAsWeightedWKTStringListAt(
    const int requiredPropertyIndex,
    const byte decimalPlaces) {
    EXCEPTION_CREATE;
    uint32_t i;
    const WeightedItem *valuesItems;
    Common::Value<vector<WeightedValue<string>>> result;
    vector<WeightedValue<string>> values;
    if (!(hasValuesInternal(requiredPropertyIndex)))
    {
        fiftyoneDegreesResultsNoValueReason reason =
			getNoValueReasonInternal(requiredPropertyIndex);
		result.setNoValueReason(
			reason,
			getNoValueMessageInternal(reason));
    }
    else {
        getPropertyValueType(requiredPropertyIndex, exception);
        if (EXCEPTION_OKAY) {
            // Get a pointer to the first value item for the property.
            valuesItems = ResultsIpiGetValues(results, requiredPropertyIndex, exception);
            EXCEPTION_THROW;

            if (valuesItems == nullptr) {
                // No pointer to values was returned.
                throw NoValuesAvailableException();
            }

            // Each value is written from the type it is stored as, so full
            // and reduced WKB both give WKT, as every other getter here does.
            const DataSetIpi * const dataSet = (DataSetIpi*)results->b.dataSet;
            const int propertyIndex = PropertiesGetPropertyIndexFromRequiredIndex(
                dataSet->b.b.available,
                requiredPropertyIndex);
            const PropertyValueType storedValueType = PropertyGetStoredTypeByIndex(
                dataSet->propertyTypes,
                propertyIndex,
                exception);
            EXCEPTION_THROW;

            // Set enough space in the vector for all the strings that will be
            // inserted.
            values.reserve(results->values.count);

            // Add the values in their original form to the result.
            for (i = 0; i < results->values.count; i++) {
                WeightedValue<string> weightedString;
                const StoredBinaryValue * const binaryValue = (StoredBinaryValue *)valuesItems[i].item.data.ptr;
                string text = storedValueText(
                    binaryValue,
                    storedValueType,
                    decimalPlaces,
                    exception);
                EXCEPTION_THROW;
                weightedString.setValue(std::move(text));
                weightedString.setRawWeight(valuesItems[i].rawWeighting);
                values.push_back(std::move(weightedString));
            }
            result.setValue(std::move(values));
        }
    }
    return result;
}

Common::Value<vector<WeightedValue<string>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedWKTStringList(
const char *propertyName,
byte decimalPlaces) {
    return valuesAsWeightedWKTStringListAt(
        ResultsBase::getRequiredPropertyIndex(propertyName),
        decimalPlaces);
}

Common::Value<vector<WeightedValue<string>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedWKTStringList(
const string &propertyName,
byte decimalPlaces) {
    return valuesAsWeightedWKTStringListAt(
        ResultsBase::getRequiredPropertyIndex(propertyName.c_str()),
        decimalPlaces);
}

Common::Value<vector<WeightedValue<string>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedWKTStringList(
const string *propertyName,
byte decimalPlaces) {
    return valuesAsWeightedWKTStringListAt(
        ResultsBase::getRequiredPropertyIndex(propertyName->c_str()),
        decimalPlaces);
}

Common::Value<vector<WeightedValue<int>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedIntegerList(
    int requiredPropertyIndex) {
    return valuesAsWeightedIntegerListAt(
        requiredPropertyIndex);
}

Common::Value<vector<WeightedValue<int>>>
IpIntelligence::ResultsIpi::valuesAsWeightedIntegerListAt(
    int requiredPropertyIndex) {
    EXCEPTION_CREATE;
    uint32_t i;
    const WeightedItem *valuesItems;
    Common::Value<vector<WeightedValue<int>>> result;
    vector<WeightedValue<int>> values;
    if (!(hasValuesInternal(requiredPropertyIndex)))
    {
        fiftyoneDegreesResultsNoValueReason reason =
			getNoValueReasonInternal(requiredPropertyIndex);
		result.setNoValueReason(
			reason,
			getNoValueMessageInternal(reason));
    }
    else {
        getPropertyValueType(requiredPropertyIndex, exception);
        if (EXCEPTION_OKAY) {
            // Get a pointer to the first value item for the property.
            valuesItems = ResultsIpiGetValues(results, requiredPropertyIndex, exception);
            EXCEPTION_THROW;

            if (valuesItems == NULL) {
                // No pointer to values was returned.
                throw NoValuesAvailableException();
            }

            const DataSetIpi * const dataSet = (DataSetIpi*)results->b.dataSet;
            const int propertyIndex = PropertiesGetPropertyIndexFromRequiredIndex(
                dataSet->b.b.available,
                requiredPropertyIndex);
            const PropertyValueType storedValueType = PropertyGetStoredTypeByIndex(
                dataSet->propertyTypes,
                propertyIndex,
                exception);
            EXCEPTION_THROW;

            // Set enough space in the vector for all the strings that will be
            // inserted.
            values.reserve(results->values.count);

            // Add the values in their original form to the result.
            for (i = 0; i < results->values.count; i++) {
                WeightedValue<int> weightedInteger;
                weightedInteger.setValue(StoredBinaryValueToIntOrDefault(
                    (const StoredBinaryValue *)valuesItems[i].item.data.ptr,
                    storedValueType,
                    0));
                weightedInteger.setRawWeight(valuesItems[i].rawWeighting);
                values.push_back(weightedInteger);
            }
            result.setValue(values);
        }
    }
    return result;
}

Common::Value<vector<WeightedValue<int>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedIntegerList(
    const char *propertyName) {
    return valuesAsWeightedIntegerListAt(
        ResultsBase::getRequiredPropertyIndex(propertyName));
}

Common::Value<vector<WeightedValue<int>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedIntegerList(
    const string &propertyName) {
    return valuesAsWeightedIntegerListAt(
        ResultsBase::getRequiredPropertyIndex(propertyName.c_str()));
}

Common::Value<vector<WeightedValue<int>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedIntegerList(
    const string *propertyName) {
    return valuesAsWeightedIntegerListAt(
        ResultsBase::getRequiredPropertyIndex(propertyName->c_str()));
}

Common::Value<vector<WeightedValue<double>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedDoubleList(
    int requiredPropertyIndex) {
    return valuesAsWeightedDoubleListAt(
        requiredPropertyIndex);
}

Common::Value<vector<WeightedValue<double>>>
IpIntelligence::ResultsIpi::valuesAsWeightedDoubleListAt(
    int requiredPropertyIndex) {
    EXCEPTION_CREATE;
    uint32_t i;
    const WeightedItem *valuesItems;
    Common::Value<vector<WeightedValue<double>>> result;
    vector<WeightedValue<double>> values;
    if (!(hasValuesInternal(requiredPropertyIndex)))
    {
        fiftyoneDegreesResultsNoValueReason reason =
			getNoValueReasonInternal(requiredPropertyIndex);
		result.setNoValueReason(
			reason,
			getNoValueMessageInternal(reason));
    }
    else {
        getPropertyValueType(requiredPropertyIndex, exception);
        if (EXCEPTION_OKAY) {
            // Get a pointer to the first value item for the property.
            valuesItems = ResultsIpiGetValues(results, requiredPropertyIndex, exception);
            EXCEPTION_THROW;

            if (valuesItems == NULL) {
                // No pointer to values was returned.
                throw NoValuesAvailableException();
            }

            const DataSetIpi * const dataSet = (DataSetIpi*)results->b.dataSet;
            const int propertyIndex = PropertiesGetPropertyIndexFromRequiredIndex(
                dataSet->b.b.available,
                requiredPropertyIndex);
            const PropertyValueType storedValueType = PropertyGetStoredTypeByIndex(
                dataSet->propertyTypes,
                propertyIndex,
                exception);
            EXCEPTION_THROW;

            // Set enough space in the vector for all the strings that will be
            // inserted.
            values.reserve(results->values.count);

            // Add each value as the number its text reads as.
            for (i = 0; i < results->values.count; i++) {
                WeightedValue<double> weightedDouble;
                weightedDouble.setValue(
                    StoredBinaryValueToRoundedDoubleOrDefault(
                        (const StoredBinaryValue *)valuesItems[i].item.data.ptr,
                        storedValueType,
                        DefaultWktDecimalPlaces,
                        0));
                weightedDouble.setRawWeight(valuesItems[i].rawWeighting);
                values.push_back(weightedDouble);
            }
            result.setValue(values);
        }
    }
    return result;
}

Common::Value<vector<WeightedValue<double>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedDoubleList(
    const char *propertyName) {
    return valuesAsWeightedDoubleListAt(
        ResultsBase::getRequiredPropertyIndex(propertyName));
}

Common::Value<vector<WeightedValue<double>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedDoubleList(
    const string &propertyName) {
    return valuesAsWeightedDoubleListAt(
        ResultsBase::getRequiredPropertyIndex(propertyName.c_str()));
}

Common::Value<vector<WeightedValue<double>>>
IpIntelligence::ResultsIpi::getValuesAsWeightedDoubleList(
    const string *propertyName) {
    return valuesAsWeightedDoubleListAt(
        ResultsBase::getRequiredPropertyIndex(propertyName->c_str()));
}

bool IpIntelligence::ResultsIpi::hasValuesInternal(
	int requiredPropertyIndex) {
	EXCEPTION_CREATE;
	bool hasValues = fiftyoneDegreesResultsIpiGetHasValues(
		results,
		requiredPropertyIndex,
		exception);
	EXCEPTION_THROW;
	return hasValues;
}

const char* IpIntelligence::ResultsIpi::getNoValueMessageInternal(
	fiftyoneDegreesResultsNoValueReason reason) {
	return fiftyoneDegreesResultsIpiGetNoValueReasonMessage(reason);
}

fiftyoneDegreesResultsNoValueReason
IpIntelligence::ResultsIpi::getNoValueReasonInternal(
	int requiredPropertyIndex) {
	EXCEPTION_CREATE;
	fiftyoneDegreesResultsNoValueReason reason =
		fiftyoneDegreesResultsIpiGetNoValueReason(
			results,
			requiredPropertyIndex,
			exception);
	EXCEPTION_THROW;
	return reason;
}
