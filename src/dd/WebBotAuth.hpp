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

#ifndef FIFTYONE_DEGREES_WEB_BOT_AUTH_HPP
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_HPP

#include <string>
#include "ResultsDeviceDetection.hpp"
#include "webbotauth.h"

namespace FiftyoneDegrees {
	namespace DeviceDetection {
		/**
		 * Sets IsCrawler to True in device detection results where a request
		 * carries a Web Bot Auth signature, as webbotauth.h describes. An
		 * absent header is passed as an empty string, which never carries a
		 * signature.
		 *
		 * ## Usage Example
		 *
		 * ```
		 * using namespace FiftyoneDegrees::DeviceDetection;
		 * ResultsDeviceDetection *results;
		 *
		 * // Set IsCrawler where the request carries a signature
		 * WebBotAuth::setIsCrawlerFromHeaders(
		 *     results,
		 *     signatureHeader,
		 *     signatureInputHeader);
		 *
		 * // IsCrawler now reads as true for a signed request, also where the
		 * // data set has no IsCrawler property
		 * Common::Value<bool> isCrawler = WebBotAuth::getIsCrawler(results);
		 * ```
		 */
		class WebBotAuth {
		public:
			/**
			 * Whether the Signature and Signature-Input header values carry
			 * a Web Bot Auth signature.
			 * @param signature value of the Signature header
			 * @param signatureInput value of the Signature-Input header
			 * @return true where the headers carry a Web Bot Auth signature
			 */
			static bool hasSignature(
				const std::string &signature,
				const std::string &signatureInput);

			/**
			 * Sets IsCrawler to True in the results, replacing the value
			 * device detection found. Throws where the results were created
			 * with overrides off.
			 * @param results device detection results that have processed
			 * the evidence
			 * @return true where IsCrawler was set
			 */
			static bool setIsCrawler(ResultsDeviceDetection *results);

			/**
			 * IsCrawler from the results, including where the data set has
			 * no IsCrawler property, in which case it is true once
			 * setIsCrawler has set it and has no value otherwise.
			 * @param results device detection results
			 * @return the value of IsCrawler
			 */
			static Common::Value<bool> getIsCrawler(
				ResultsDeviceDetection *results);

			/**
			 * Sets IsCrawler to True in the results where the headers carry
			 * a Web Bot Auth signature, and leaves the results as they are
			 * otherwise.
			 * @param results device detection results that have processed
			 * the evidence
			 * @param signature value of the Signature header
			 * @param signatureInput value of the Signature-Input header
			 * @return true where the headers carry a Web Bot Auth signature
			 */
			static bool setIsCrawlerFromHeaders(
				ResultsDeviceDetection *results,
				const std::string &signature,
				const std::string &signatureInput);
		};
	}
}

#endif
