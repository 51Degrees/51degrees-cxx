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

#ifndef FIFTYONE_DEGREES_WEB_BOT_AUTH_H_INCLUDED
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_H_INCLUDED

/**
 * @ingroup FiftyOneDegreesDeviceDetection
 * @defgroup FiftyOneDegreesWebBotAuth Web Bot Auth
 *
 * Sets IsCrawler where a request carries a Web Bot Auth signature.
 *
 * ## Introduction
 *
 * An automated agent that signs its requests under the IETF Web Bot Auth
 * protocol says that it is an agent, whatever its User-Agent header says. A
 * request carries a Web Bot Auth signature when it has both a Signature and
 * a Signature-Input header, and a member of Signature-Input is an Inner
 * List with the String parameter tag="web-bot-auth" and a label that is
 * also a member of Signature. A Signature-Input member is an Inner List of
 * the covered components with the signature parameters on it (RFC 9421
 * section 4.1), the tag parameter is a String (RFC 9421 section 2.3), and
 * a Web Bot Auth signature's tag is web-bot-auth (section 5.2 of
 * draft-ietf-webbotauth-httpsig-protocol-01). So a member of any other
 * kind, and a tag written as a Token, do not count. The Signature member is
 * the signature, a Byte Sequence (RFC 9421 section 4.2), so a Signature
 * member of any other kind does not count either. Where a key repeats in
 * either header, the last member with it counts. The sources are:
 *
 * - https://www.rfc-editor.org/rfc/rfc9421#section-2.3
 * - https://www.rfc-editor.org/rfc/rfc9421#section-4.1
 * - https://www.rfc-editor.org/rfc/rfc9421#section-4.2
 * - https://datatracker.ietf.org/doc/html/draft-ietf-webbotauth-httpsig-protocol-01#section-5.2
 *
 * Both headers are read as RFC 8941 structured field dictionaries, as RFC
 * 9421 requires. A header that cannot be read, one header without the
 * other, signatures with another tag or none, and a Signature-Agent header
 * alone do not count. The check reads the headers and does not verify the
 * signature.
 *
 * ## Use
 *
 * After device detection has processed the evidence, pass the two header
 * values to #fiftyoneDegreesWebBotAuthSetIsCrawlerFromHeaders. Where the
 * headers carry a signature, IsCrawler reads as True from the results
 * through every method that gets a value. The results must have been created
 * with overrides on, which is a capacity other than 0. Where the data set has
 * no IsCrawler property, as the Lite data file has not, IsCrawler still reads
 * as True by name, and by the required property index that
 * #fiftyoneDegreesWebBotAuthGetRequiredPropertyIndex gives. A header sent
 * on more than one line is passed as one value, its lines joined with a
 * comma, as RFC 8941 section 4.2 says.
 *
 * The value is held with the results' override values, so a caller that
 * uses the same results for more than one request resets them with
 * #fiftyoneDegreesOverrideValuesReset before each detection.
 *
 * @{
 */

#include <stdbool.h>
#include <stddef.h>
#include "../common/exceptions.h"
#include "results-dd.h"

/**
 * The name of the property set where a request carries a Web Bot Auth
 * signature.
 */
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY "IsCrawler"

/**
 * The value the property is set to.
 */
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_VALUE "True"

/**
 * The required property index that gives IsCrawler where the data set has no
 * IsCrawler property. The Hash results methods that take a required property
 * index accept it.
 */
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REQUIRED_INDEX (-2)

/**
 * Whether the Signature and Signature-Input header values carry a Web Bot
 * Auth signature. Nothing is parsed or allocated where either header is
 * absent.
 * @param signature value of the Signature header, or NULL where the request
 * has none
 * @param signatureLength number of bytes in signature
 * @param signatureInput value of the Signature-Input header, or NULL where
 * the request has none
 * @param signatureInputLength number of bytes in signatureInput
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h. Set only where memory runs out.
 * @return true where the headers carry a Web Bot Auth signature
 */
EXTERNAL bool fiftyoneDegreesWebBotAuthHasSignature(
	const char *signature,
	size_t signatureLength,
	const char *signatureInput,
	size_t signatureInputLength,
	fiftyoneDegreesException *exception);

/**
 * The required property index to read IsCrawler at: the data set's own where
 * it has IsCrawler, and #FIFTYONE_DEGREES_WEB_BOT_AUTH_REQUIRED_INDEX where it
 * does not. At that index the results give True once IsCrawler has been set,
 * and no value before.
 * @param results device detection results
 * @return the required property index of IsCrawler
 */
EXTERNAL int fiftyoneDegreesWebBotAuthGetRequiredPropertyIndex(
	fiftyoneDegreesResultsDeviceDetection *results);

/**
 * Sets IsCrawler to True in the results, replacing the value device
 * detection found, or adding it where the data set has no IsCrawler
 * property. Call it after the results have processed the evidence.
 * @param results device detection results that have processed the evidence
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h. Set to insufficient capacity where the
 * results were created with overrides off, and to insufficient memory where
 * the value could not be copied.
 * @return true where IsCrawler was set, false where the exception is set
 */
EXTERNAL bool fiftyoneDegreesWebBotAuthSetIsCrawler(
	fiftyoneDegreesResultsDeviceDetection *results,
	fiftyoneDegreesException *exception);

/**
 * Sets IsCrawler to True in the results where the Signature and
 * Signature-Input header values carry a Web Bot Auth signature, and leaves
 * the results as they are otherwise. Call it after the results have
 * processed the evidence.
 * @param results device detection results that have processed the evidence
 * @param signature value of the Signature header, or NULL where the request
 * has none
 * @param signatureLength number of bytes in signature
 * @param signatureInput value of the Signature-Input header, or NULL where
 * the request has none
 * @param signatureInputLength number of bytes in signatureInput
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h, and
 * #fiftyoneDegreesWebBotAuthSetIsCrawler for when it is set.
 * @return true where the headers carry a Web Bot Auth signature, whether or
 * not IsCrawler could then be set. Only the exception says whether it was,
 * so a build with exceptions disabled that needs to know calls
 * #fiftyoneDegreesWebBotAuthHasSignature and
 * #fiftyoneDegreesWebBotAuthSetIsCrawler itself.
 */
EXTERNAL bool fiftyoneDegreesWebBotAuthSetIsCrawlerFromHeaders(
	fiftyoneDegreesResultsDeviceDetection *results,
	const char *signature,
	size_t signatureLength,
	const char *signatureInput,
	size_t signatureInputLength,
	fiftyoneDegreesException *exception);

/**
 * @}
 */

#endif
