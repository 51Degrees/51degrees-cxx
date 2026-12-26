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

#include "WebBotAuth.hpp"
#include "fiftyone.h"

using namespace FiftyoneDegrees::DeviceDetection;

// The value of a part of the request, which is absent where there is no
// string. The data of an empty string is not null.
static fiftyoneDegreesWebBotAuthField field(const std::string *value) {
	fiftyoneDegreesWebBotAuthField result = { nullptr, 0 };
	if (value != nullptr) {
		result.text = value->data();
		result.length = value->size();
	}
	return result;
}

// The text of a property. It is measured first, and then copied.
static FiftyoneDegrees::Common::Value<std::string> propertyValue(
	const fiftyoneDegreesWebBotAuthResult &result,
	fiftyoneDegreesWebBotAuthProperty property) {
	FiftyoneDegrees::Common::Value<std::string> value;
	bool hasValue = false;
	const size_t length = WebBotAuthGetValueString(
		&result, property, nullptr, 0, &hasValue);
	if (hasValue) {
		// The buffer has a byte for the terminating NUL.
		std::string text(length + 1, '\0');
		WebBotAuthGetValueString(
			&result, property, &text[0], text.size(), &hasValue);
		text.resize(length);
		value.setValue(text);
	}
	else {
		value.setNoValueReason(
			FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_NO_RESULT_FOR_PROPERTY,
			WebBotAuthNoValueGetMessage(
				WebBotAuthGetNoValue(&result, property)));
	}
	return value;
}

FiftyoneDegrees::DeviceDetection::WebBotAuthResult::WebBotAuthResult(
	const fiftyoneDegreesWebBotAuthResult &result)
	: status(result.status),
	reason(result.reason),
	carries(result.carriesSignature) {
	for (int i = 0; i < FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_COUNT; i++) {
		values.push_back(propertyValue(
			result, (fiftyoneDegreesWebBotAuthProperty)i));
	}
}

fiftyoneDegreesWebBotAuthStatus
FiftyoneDegrees::DeviceDetection::WebBotAuthResult::getStatus() const {
	return status;
}

fiftyoneDegreesWebBotAuthReason
FiftyoneDegrees::DeviceDetection::WebBotAuthResult::getReason() const {
	return reason;
}

bool FiftyoneDegrees::DeviceDetection::WebBotAuthResult::carriesSignature()
	const {
	return carries;
}

FiftyoneDegrees::Common::Value<std::string>
FiftyoneDegrees::DeviceDetection::WebBotAuthResult::getValueAsString(
	const std::string &propertyName) const {
	const fiftyoneDegreesWebBotAuthProperty property =
		WebBotAuthGetPropertyFromName(propertyName.c_str());
	if (property == FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_UNKNOWN) {
		FiftyoneDegrees::Common::Value<std::string> value;
		value.setNoValueReason(
			FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_INVALID_PROPERTY,
			"There is no agent signature property with this name.");
		return value;
	}
	return values[(size_t)property];
}

bool WebBotAuth::hasSignature(
	const std::string &signature,
	const std::string &signatureInput) {
	EXCEPTION_CREATE;
	bool result = WebBotAuthHasSignature(
		signature.data(),
		signature.size(),
		signatureInput.data(),
		signatureInput.size(),
		exception);
	EXCEPTION_THROW;
	return result;
}

bool WebBotAuth::setIsCrawler(ResultsDeviceDetection *results) {
	EXCEPTION_CREATE;
	bool result = WebBotAuthSetIsCrawler(results->results, exception);
	EXCEPTION_THROW;
	return result;
}

FiftyoneDegrees::Common::Value<bool> WebBotAuth::getIsCrawler(
	ResultsDeviceDetection *results) {
	return results->getValueAsBool(
		WebBotAuthGetRequiredPropertyIndex(results->results));
}

bool WebBotAuth::setIsCrawlerFromHeaders(
	ResultsDeviceDetection *results,
	const std::string &signature,
	const std::string &signatureInput) {
	EXCEPTION_CREATE;
	bool result = WebBotAuthSetIsCrawlerFromHeaders(
		results->results,
		signature.data(),
		signature.size(),
		signatureInput.data(),
		signatureInput.size(),
		exception);
	EXCEPTION_THROW;
	return result;
}

FiftyoneDegrees::DeviceDetection::WebBotAuthResult WebBotAuth::evaluate(
	const WebBotAuthRequest &request,
	int64_t now,
	const fiftyoneDegreesWebBotAuthOptions &options) {
	EXCEPTION_CREATE;
	const fiftyoneDegreesWebBotAuthRequest fields = {
		field(request.signature),
		field(request.signatureInput),
		field(request.signatureAgent),
		field(request.host),
		field(request.protocol),
		field(request.method),
		field(request.path),
		field(request.query)
	};
	fiftyoneDegreesWebBotAuthResult result;
	WebBotAuthEvaluate(&fields, &options, now, &result, exception);
	EXCEPTION_THROW;
	return WebBotAuthResult(result);
}
