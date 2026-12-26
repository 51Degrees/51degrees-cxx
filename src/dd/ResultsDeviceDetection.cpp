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

#include <algorithm>
#include "ResultsDeviceDetection.hpp"
#include "webbotauth.h"

using namespace FiftyoneDegrees::DeviceDetection;

#define DATASET(r) ((fiftyoneDegreesDataSetDeviceDetection*)r->b.dataSet)

ResultsDeviceDetection::ResultsDeviceDetection(
	fiftyoneDegreesResultsDeviceDetection *results,
	shared_ptr<fiftyoneDegreesResourceManager> manager)
	: ResultsBase(&results->b, manager) {
	this->results = results;
}

bool ResultsDeviceDetection::hasAddedIsCrawler() const {
	// The value is held one past the last available property.
	return fiftyoneDegreesResultsHasOverrideValue(&results->b, available->count);
}

bool ResultsDeviceDetection::containsProperty(const string &propertyName) const {
	return ResultsBase::containsProperty(propertyName) || (
		fiftyoneDegreesStringCompare(
			propertyName.c_str(),
			FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY) == 0 &&
		hasAddedIsCrawler());
}

vector<string> ResultsDeviceDetection::getProperties() const {
	vector<string> names = ResultsBase::getProperties();
	if (hasAddedIsCrawler()) {
		const string name(FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY);
		names.insert(
			std::lower_bound(
				names.begin(),
				names.end(),
				name,
				[](const string &a, const string &b) {
					return fiftyoneDegreesStringCompare(a.c_str(), b.c_str()) < 0;
				}),
			name);
	}
	return names;
}

int ResultsDeviceDetection::getRequiredPropertyIndex(const char *propertyName) {
	const int index = ResultsBase::getRequiredPropertyIndex(propertyName);
	return index < 0 &&
		fiftyoneDegreesStringCompare(
			propertyName,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY) == 0 &&
		hasAddedIsCrawler() ?
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REQUIRED_INDEX : index;
}
