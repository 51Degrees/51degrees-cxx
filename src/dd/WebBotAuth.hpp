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

#include <cstdint>
#include <string>
#include <vector>
#include "ResultsDeviceDetection.hpp"
#include "webbotauth.h"

namespace FiftyoneDegrees {
	namespace DeviceDetection {
		/**
		 * The parts of a request that WebBotAuth::evaluate reads. Each is a
		 * pointer to a string the caller owns, or null where the request
		 * does not have it, which is not the same as an empty string.
		 */
		struct WebBotAuthRequest {
			/** The Signature header. */
			const std::string *signature = nullptr;
			/** The Signature-Input header. */
			const std::string *signatureInput = nullptr;
			/** The Signature-Agent header. */
			const std::string *signatureAgent = nullptr;
			/** The Host header. */
			const std::string *host = nullptr;
			/** The scheme the request arrived with, http or https. */
			const std::string *protocol = nullptr;
			/** The request method. */
			const std::string *method = nullptr;
			/** The path, as the request line has it. */
			const std::string *path = nullptr;
			/** The query, as the request line has it, without the leading
			question mark. */
			const std::string *query = nullptr;
		};

		/**
		 * What the headers of a request say about its Web Bot Auth
		 * signature. It holds a copy of every value, so it can be used once
		 * the request has gone.
		 */
		class WebBotAuthResult {
		public:
			/**
			 * Copies the values of a result.
			 * @param result from fiftyoneDegreesWebBotAuthEvaluate
			 */
			explicit WebBotAuthResult(
				const fiftyoneDegreesWebBotAuthResult &result);

			/**
			 * The outcome.
			 * @return the status
			 */
			fiftyoneDegreesWebBotAuthStatus getStatus() const;

			/**
			 * Why the outcome is what it is.
			 * @return the reason
			 */
			fiftyoneDegreesWebBotAuthReason getReason() const;

			/**
			 * Whether the request carries a Web Bot Auth signature, in which
			 * case WebBotAuth::setIsCrawler applies.
			 * @return true where it does
			 */
			bool carriesSignature() const;

			/**
			 * The value of an agent signature property, or why it has none.
			 * @param propertyName without regard to case, for example
			 * AgentSignatureKeyId
			 * @return the value, with the specification's message where
			 * there is none
			 */
			Common::Value<std::string> getValueAsString(
				const std::string &propertyName) const;

		private:
			fiftyoneDegreesWebBotAuthStatus status;
			fiftyoneDegreesWebBotAuthReason reason;
			bool carries;
			std::vector<Common::Value<std::string>> values;
		};

		/**
		 * Sets IsCrawler to True in device detection results where a request
		 * carries a Web Bot Auth signature, and gives the agent signature
		 * properties that the headers decide, as webbotauth.h describes. For
		 * the methods that take the two headers as strings, an absent header
		 * is an empty string, as neither carries a signature.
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
		 *
		 * // The agent signature properties
		 * WebBotAuthRequest request;
		 * request.signature = &signatureHeader;
		 * request.signatureInput = &signatureInputHeader;
		 * request.host = &hostHeader;
		 * WebBotAuthResult result =
		 *     WebBotAuth::evaluate(request, std::time(nullptr));
		 * Common::Value<string> keyId =
		 *     result.getValueAsString("AgentSignatureKeyId");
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

			/**
			 * Finds what the headers say about the request's Web Bot Auth
			 * signature. No content of the headers makes it throw.
			 * @param request the parts of the request
			 * @param now the current time, in seconds since the start of
			 * 1970
			 * @param options the clock skew, the maximum lifetime, and
			 * whether the older form of Signature-Agent is read
			 * @return what was found
			 */
			static WebBotAuthResult evaluate(
				const WebBotAuthRequest &request,
				int64_t now,
				const fiftyoneDegreesWebBotAuthOptions &options =
					fiftyoneDegreesWebBotAuthDefaultOptions);
		};
	}
}

#endif
