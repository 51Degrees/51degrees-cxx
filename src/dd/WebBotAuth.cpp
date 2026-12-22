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

// An empty header is passed to the C functions as an absent one, so that
// nothing is parsed for it.
static const char *headerValue(const std::string &value) {
	return value.empty() ? nullptr : value.data();
}

bool WebBotAuth::hasSignature(
	const std::string &signature,
	const std::string &signatureInput) {
	EXCEPTION_CREATE;
	bool result = WebBotAuthHasSignature(
		headerValue(signature),
		signature.size(),
		headerValue(signatureInput),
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
		headerValue(signature),
		signature.size(),
		headerValue(signatureInput),
		signatureInput.size(),
		exception);
	EXCEPTION_THROW;
	return result;
}
