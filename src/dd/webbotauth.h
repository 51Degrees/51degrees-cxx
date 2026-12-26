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
 * Sets IsCrawler where a request carries a Web Bot Auth signature, and
 * reports what the headers alone say about the signature.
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
 * ## Properties
 *
 * #fiftyoneDegreesWebBotAuthEvaluate gives the AgentSignature properties of
 * the agent signature element in the 51Degrees specifications, for everything
 * the headers and the request line decide:
 * https://github.com/51Degrees/specifications/blob/main/pipeline-specification/pipeline-elements/agent-signature-element.md
 *
 * It fetches no key directory and no agent card, and verifies no signature.
 * So a signature that passes every check of the headers reports the status
 * Unverified with the reason DirectoryUnavailable, which the specification's
 * reason code table defines as "The key directory could not be fetched or
 * could not be read", and this layer fetches none:
 * https://github.com/51Degrees/specifications/blob/main/pipeline-specification/pipeline-elements/agent-signature-element.md#reason-codes
 *
 * The statuses Verified and Timeout, and the reasons that need a key
 * directory or a key, which are DirectoryPending, UnknownKey, KeyExpired,
 * UnsupportedAlgorithm, SignatureMismatch, and Verified, are never given. The
 * purpose and the agent card properties never have a value. They are all
 * defined here so that a caller has the specification's full list.
 *
 * ```
 * fiftyoneDegreesWebBotAuthRequest request = { 0 };
 * fiftyoneDegreesWebBotAuthResult result;
 * request.signature.text = signature; // NULL where there is no header
 * request.signature.length = signatureLength;
 * // ... and the other seven values
 * fiftyoneDegreesWebBotAuthEvaluate(
 *     &request, NULL, (int64_t)time(NULL), &result, exception);
 * if (result.carriesSignature) {
 *     fiftyoneDegreesWebBotAuthSetIsCrawler(&results->b, exception);
 * }
 * ```
 *
 * The answer depends on the eight values of the request, so a response that
 * depends on it varies on the headers among them. The names of the eight are
 * given by #fiftyoneDegreesWebBotAuthGetEvidenceKey.
 *
 * The methods hold no state between calls, so any number of threads can call
 * them at once. Each header is read in one pass, and the memory used is in
 * proportion to the length of the headers and freed before the method
 * returns. The headers of an ordinary signed request need none.
 *
 * ## IsCrawler
 *
 * After device detection has processed the evidence, pass the two header
 * values to #fiftyoneDegreesWebBotAuthSetIsCrawlerFromHeaders. Where the
 * headers carry a signature, IsCrawler reads as True from the results
 * through every method that gets a value. The results must have been created
 * with overrides on, which is a capacity other than 0. Where the data set has
 * no IsCrawler property, as the Lite data file has not, IsCrawler still reads
 * as True by name, by the required property index that
 * #fiftyoneDegreesWebBotAuthGetRequiredPropertyIndex gives, and by its own
 * index where the caller named it as a required property. A header sent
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
#include <stdint.h>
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
 * IsCrawler property. The Hash results methods that get a value by a required
 * property index, or say whether there is one, accept it.
 * #fiftyoneDegreesResultsHashGetNoValueReason answers that the property is
 * invalid, because the data set does not have it.
 */
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REQUIRED_INDEX (-2)

/**
 * The largest signature base that is checked, in bytes. The base is never
 * built here. Its length is added up to decide between the reasons.
 */
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_SIGNATURE_BASE_BYTES 65536

/**
 * The number of signatures with the Web Bot Auth tag that one request has
 * checked.
 */
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_SIGNATURES_CHECKED 3

/**
 * The longest period an option can hold, in seconds, being 365 days.
 */
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_PERIOD_SECONDS 31536000

/**
 * The default clock skew, in seconds.
 */
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_DEFAULT_CLOCK_SKEW_SECONDS 60

/**
 * The earliest time a signature parameter can hold, in seconds since the
 * start of 1970, being the start of year 1.
 */
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_MIN_TIME_SECONDS (-62135596800LL)

/**
 * The latest time a signature parameter can hold, in seconds since the start
 * of 1970, being the last second of year 9999.
 */
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_TIME_SECONDS 253402300799LL

/**
 * The number of evidence keys that can change a result.
 */
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_EVIDENCE_KEYS_COUNT 8

/**
 * @name Status text
 * The values of the AgentSignature property.
 * @{
 */
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_TEXT_ABSENT "Absent"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_TEXT_INVALID "Invalid"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_TEXT_UNVERIFIED "Unverified"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_TEXT_TIMEOUT "Timeout"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_TEXT_VERIFIED "Verified"
/**
 * @}
 * @name Reason text
 * The values of the AgentSignatureReason property.
 * @{
 */
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_NO_SIGNATURE "NoSignature"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_MALFORMED "Malformed"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_TAG_MISMATCH "TagMismatch"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_MISSING_PARAMETER "MissingParameter"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_EXPIRED "Expired"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_NOT_YET_VALID "NotYetValid"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_NO_AGENT "NoAgent"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_INLINE_DIRECTORY "InlineDirectory"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_UNBOUND_SIGNATURE "UnboundSignature"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_COMPONENT_UNAVAILABLE "ComponentUnavailable"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_DIRECTORY_PENDING "DirectoryPending"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_DIRECTORY_UNAVAILABLE "DirectoryUnavailable"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_UNKNOWN_KEY "UnknownKey"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_KEY_EXPIRED "KeyExpired"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_UNSUPPORTED_ALGORITHM "UnsupportedAlgorithm"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_BASE_TOO_LARGE "BaseTooLarge"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_SIGNATURE_MISMATCH "SignatureMismatch"
#define FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_VERIFIED "Verified"
/**
 * @}
 */

/**
 * The outcome for a request.
 */
typedef enum e_fiftyone_degrees_web_bot_auth_status {
	/** The request has no signature headers, the ordinary case. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_ABSENT = 0,
	/** Something about the signature or its headers is wrong. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_INVALID,
	/** The signature could not be checked. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_UNVERIFIED,
	/** Never given, as no key directory is fetched. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_TIMEOUT,
	/** Never given, as no signature is verified. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_VERIFIED,
	/** The number of statuses. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_COUNT
} fiftyoneDegreesWebBotAuthStatus;

/**
 * Why the outcome is what it is. Each reason has one status, which
 * #fiftyoneDegreesWebBotAuthReasonGetStatus gives.
 */
typedef enum e_fiftyone_degrees_web_bot_auth_reason {
	/** Absent. Neither Signature nor Signature-Input is present. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_NO_SIGNATURE = 0,
	/** Invalid. One of the two headers is present without the other, one of
	the three headers cannot be read, or a signature names one component
	identifier more than once. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_MALFORMED,
	/** Invalid. No signature has the web-bot-auth tag. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TAG_MISMATCH,
	/** Invalid. The created, expires, or keyid parameter is missing. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_MISSING_PARAMETER,
	/** Invalid. The signature has expired, or is valid for longer than the
	maximum lifetime. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_EXPIRED,
	/** Invalid. The signature was created later than the clock skew allows. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_NOT_YET_VALID,
	/** Unverified. The signature names no agent. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_NO_AGENT,
	/** Unverified. The agent sent its key set inline in a data: URI. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_INLINE_DIRECTORY,
	/** Invalid. The signature covers neither \@authority nor \@target-uri. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_UNBOUND_SIGNATURE,
	/** Unverified. The signature covers a part of the request that is not
	read, or that the request given does not hold. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_COMPONENT_UNAVAILABLE,
	/** Timeout. Never given, as no key directory is fetched. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_DIRECTORY_PENDING,
	/** Unverified. The signature passes every check of the headers. The key
	directory is not fetched, so it is not checked any further. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_DIRECTORY_UNAVAILABLE,
	/** Invalid. Never given, as no key directory is read. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_UNKNOWN_KEY,
	/** Invalid. Never given, as no key directory is read. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_KEY_EXPIRED,
	/** Unverified. Never given, as no signature is verified. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_UNSUPPORTED_ALGORITHM,
	/** Unverified. The signature base would hold more than
	#FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_SIGNATURE_BASE_BYTES. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_BASE_TOO_LARGE,
	/** Invalid. Never given, as no signature is verified. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_SIGNATURE_MISMATCH,
	/** Verified. Never given, as no signature is verified. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_VERIFIED,
	/** The number of reasons. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_COUNT
} fiftyoneDegreesWebBotAuthReason;

/**
 * Why a property has no value. The message for each is given by
 * #fiftyoneDegreesWebBotAuthNoValueGetMessage.
 */
typedef enum e_fiftyone_degrees_web_bot_auth_no_value {
	/** The property has a value. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NONE = 0,
	/** The request has no signature headers. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NO_SIGNATURE,
	/** The signature or its headers could not be read. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_MALFORMED,
	/** No signature has the Web Bot Auth tag. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_TAG_MISMATCH,
	/** The signature names no agent. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NO_AGENT,
	/** The signature covers nothing that ties it to the request. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_UNBOUND_SIGNATURE,
	/** The agent sent its key set inline. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_INLINE_DIRECTORY,
	/** The signature does not carry the detail. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NOT_CARRIED,
	/** The purpose, as no key directory is read. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_DIRECTORY_NOT_READ,
	/** An agent card property, as no agent card is read. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NO_CARD,
	/** The number of no value reasons. */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_COUNT
} fiftyoneDegreesWebBotAuthNoValue;

/**
 * The properties of the agent signature element. The name of each is given by
 * #fiftyoneDegreesWebBotAuthGetPropertyName.
 */
typedef enum e_fiftyone_degrees_web_bot_auth_property {
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_STATUS = 0, /**< AgentSignature */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_REASON, /**< AgentSignatureReason */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_AGENT, /**< AgentSignatureAgent */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_KEY_ID, /**< AgentSignatureKeyId */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_ALGORITHM, /**< AgentSignatureAlgorithm */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_CREATED, /**< AgentSignatureCreated */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_EXPIRES, /**< AgentSignatureExpires */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_NONCE, /**< AgentSignatureNonce */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_PURPOSE, /**< AgentSignaturePurpose, never has a value */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_NAME, /**< AgentSignatureName, never has a value */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_PRODUCT_TOKEN, /**< AgentSignatureProductToken, never has a value */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_CARD_URL, /**< AgentSignatureCardUrl, never has a value */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_COUNT, /**< The number of properties */
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_UNKNOWN = -1 /**< No property has the name */
} fiftyoneDegreesWebBotAuthProperty;

/**
 * One value of the request. The text needs no terminating NUL. It is NULL
 * where the request does not have the value, which is not the same as a value
 * that is present and empty, whose text is not NULL and whose length is 0.
 */
typedef struct fiftyone_degrees_web_bot_auth_field_t {
	const char *text; /**< The value, or NULL where it is absent */
	size_t length; /**< Number of bytes in text */
} fiftyoneDegreesWebBotAuthField;

/**
 * The parts of a request that are read. A header sent on more than one line
 * is given as one value, its lines joined with a comma and a space. Set the
 * structure to zeros first, so that any value not given is absent.
 *
 * A signature that covers a value that is absent here reports the reason
 * ComponentUnavailable.
 */
typedef struct fiftyone_degrees_web_bot_auth_request_t {
	fiftyoneDegreesWebBotAuthField signature; /**< Signature header */
	fiftyoneDegreesWebBotAuthField signatureInput; /**< Signature-Input header */
	fiftyoneDegreesWebBotAuthField signatureAgent; /**< Signature-Agent header */
	fiftyoneDegreesWebBotAuthField host; /**< Host header */
	fiftyoneDegreesWebBotAuthField protocol; /**< Scheme the request arrived
	with, http or https */
	fiftyoneDegreesWebBotAuthField method; /**< Request method */
	fiftyoneDegreesWebBotAuthField path; /**< Path as the request line has it */
	fiftyoneDegreesWebBotAuthField query; /**< Query as the request line has
	it, without the leading question mark. Present and empty where the request
	has no query. */
} fiftyoneDegreesWebBotAuthRequest;

/**
 * The options, which #fiftyoneDegreesWebBotAuthOptionsCheck checks.
 */
typedef struct fiftyone_degrees_web_bot_auth_options_t {
	int64_t clockSkewSeconds; /**< Tolerance on created and expires */
	int64_t maxLifetimeSeconds; /**< Longest time between created and expires,
	or 0 for no limit */
	bool allowOlderSignatureAgent; /**< Whether a Signature-Agent header that
	is one quoted string, and not a dictionary, is read */
} fiftyoneDegreesWebBotAuthOptions;

/**
 * A property that is a string. The text is part of the header it was read
 * from, so it is valid for as long as the request's values are. It has no
 * terminating NUL, and a quote or a backslash in it still has the backslash
 * the header puts before it. #fiftyoneDegreesWebBotAuthGetValueString copies
 * it without those.
 */
typedef struct fiftyone_degrees_web_bot_auth_string_t {
	const char *text; /**< The value, or NULL where there is none */
	size_t length; /**< Number of bytes in text */
	fiftyoneDegreesWebBotAuthNoValue noValue; /**< Why there is no value */
} fiftyoneDegreesWebBotAuthString;

/**
 * A property that is a point in time.
 */
typedef struct fiftyone_degrees_web_bot_auth_time_t {
	int64_t seconds; /**< Seconds since the start of 1970, from
	#FIFTYONE_DEGREES_WEB_BOT_AUTH_MIN_TIME_SECONDS to
	#FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_TIME_SECONDS, or 0 where there is no
	value */
	fiftyoneDegreesWebBotAuthNoValue noValue; /**< Why there is no value */
} fiftyoneDegreesWebBotAuthTime;

/**
 * What the headers say. Where more than one signature has the Web Bot Auth
 * tag, each is checked, up to
 * #FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_SIGNATURES_CHECKED of them, and the
 * status, the reason, and the values are those of the first in the
 * Signature-Input header, because none can be verified here.
 */
typedef struct fiftyone_degrees_web_bot_auth_result_t {
	fiftyoneDegreesWebBotAuthStatus status; /**< AgentSignature */
	fiftyoneDegreesWebBotAuthReason reason; /**< AgentSignatureReason */
	bool carriesSignature; /**< Whether the request carries a Web Bot Auth
	signature, so IsCrawler is true. The same answer as
	#fiftyoneDegreesWebBotAuthHasSignature gives. */
	fiftyoneDegreesWebBotAuthString agent; /**< AgentSignatureAgent */
	fiftyoneDegreesWebBotAuthString keyId; /**< AgentSignatureKeyId */
	fiftyoneDegreesWebBotAuthString algorithm; /**< AgentSignatureAlgorithm,
	being the name the agent asked for, in the case it was sent */
	fiftyoneDegreesWebBotAuthString nonce; /**< AgentSignatureNonce. Whether it
	was used before is for the caller to check. */
	fiftyoneDegreesWebBotAuthTime created; /**< AgentSignatureCreated */
	fiftyoneDegreesWebBotAuthTime expires; /**< AgentSignatureExpires */
	uint32_t checkedCount; /**< Number of signatures checked */
	fiftyoneDegreesWebBotAuthReason checkedReasons[
		FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_SIGNATURES_CHECKED]; /**< The
	reason for each signature checked, in the order of the header */
} fiftyoneDegreesWebBotAuthResult;

/**
 * The default options, which are a clock skew of
 * #FIFTYONE_DEGREES_WEB_BOT_AUTH_DEFAULT_CLOCK_SKEW_SECONDS, no maximum
 * lifetime, and the older form of Signature-Agent read.
 */
EXTERNAL_VAR const fiftyoneDegreesWebBotAuthOptions
	fiftyoneDegreesWebBotAuthDefaultOptions;

/**
 * Whether the options can be used. Check them where they are set, so that a
 * bad one is found at start-up.
 * @param options to check
 * @return false where a period is negative, or longer than
 * #FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_PERIOD_SECONDS
 */
EXTERNAL bool fiftyoneDegreesWebBotAuthOptionsCheck(
	const fiftyoneDegreesWebBotAuthOptions *options);

/**
 * Finds what the headers say about the request's Web Bot Auth signature. The
 * result is always set, whatever the headers hold. A request with neither
 * signature header is answered before anything is read or allocated.
 * @param request the parts of the request
 * @param options the options, or NULL for the defaults. A period that
 * #fiftyoneDegreesWebBotAuthOptionsCheck refuses is taken as the nearest one
 * it allows.
 * @param now the current time, in whole seconds since the start of 1970
 * @param result set to what was found
 * @param exception pointer to an exception data structure to be used if an
 * exception occurs. See exceptions.h. Set only where memory runs out, in
 * which case the result is Unverified with the reason DirectoryUnavailable
 * and has no values. It still says whether the request carries a signature
 * where the two signature headers could be read.
 */
EXTERNAL void fiftyoneDegreesWebBotAuthEvaluate(
	const fiftyoneDegreesWebBotAuthRequest *request,
	const fiftyoneDegreesWebBotAuthOptions *options,
	int64_t now,
	fiftyoneDegreesWebBotAuthResult *result,
	fiftyoneDegreesException *exception);

/**
 * The text of a status, as the AgentSignature property gives it.
 * @param status to get the text of
 * @return the text, or NULL where there is no such status
 */
EXTERNAL const char* fiftyoneDegreesWebBotAuthStatusGetText(
	fiftyoneDegreesWebBotAuthStatus status);

/**
 * The text of a reason, as the AgentSignatureReason property gives it.
 * @param reason to get the text of
 * @return the text, or NULL where there is no such reason
 */
EXTERNAL const char* fiftyoneDegreesWebBotAuthReasonGetText(
	fiftyoneDegreesWebBotAuthReason reason);

/**
 * The status a reason is given with.
 * @param reason to get the status of
 * @return the status, or #FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_COUNT where
 * there is no such reason
 */
EXTERNAL fiftyoneDegreesWebBotAuthStatus
fiftyoneDegreesWebBotAuthReasonGetStatus(
	fiftyoneDegreesWebBotAuthReason reason);

/**
 * The message for a property with no value.
 * @param noValue why there is no value
 * @return the message, or NULL where there is a value or no such reason
 */
EXTERNAL const char* fiftyoneDegreesWebBotAuthNoValueGetMessage(
	fiftyoneDegreesWebBotAuthNoValue noValue);

/**
 * The name of a property.
 * @param property to get the name of
 * @return the name, or NULL where there is no such property
 */
EXTERNAL const char* fiftyoneDegreesWebBotAuthGetPropertyName(
	fiftyoneDegreesWebBotAuthProperty property);

/**
 * The property with the name, without regard to case.
 * @param name to look for
 * @return the property, or
 * #FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_UNKNOWN where none has the name
 */
EXTERNAL fiftyoneDegreesWebBotAuthProperty
fiftyoneDegreesWebBotAuthGetPropertyFromName(const char *name);

/**
 * Why a property has no value.
 * @param result from #fiftyoneDegreesWebBotAuthEvaluate
 * @param property to check
 * @return the reason, #FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NONE where it
 * has a value, or #FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_COUNT where there is
 * no such property
 */
EXTERNAL fiftyoneDegreesWebBotAuthNoValue fiftyoneDegreesWebBotAuthGetNoValue(
	const fiftyoneDegreesWebBotAuthResult *result,
	fiftyoneDegreesWebBotAuthProperty property);

/**
 * Copies the text of a property into the buffer, or the message that says why
 * it has no value. A time is written as an ISO 8601 date, time, and offset, for
 * example 2025-01-01T00:00:00+00:00. The buffer is given a terminating NUL
 * where its length is not 0, and holds as much of the text as fits.
 * @param result from #fiftyoneDegreesWebBotAuthEvaluate
 * @param property to get the value of
 * @param buffer to copy the text to, which can be NULL where length is 0
 * @param length number of bytes in buffer
 * @param hasValue set to true where the text is the value, and false where it
 * is the message
 * @return the number of bytes in the whole text without the NUL, so the text
 * was cut short where this is not less than length, or 0 where there is no
 * such property
 */
EXTERNAL size_t fiftyoneDegreesWebBotAuthGetValueString(
	const fiftyoneDegreesWebBotAuthResult *result,
	fiftyoneDegreesWebBotAuthProperty property,
	char *buffer,
	size_t length,
	bool *hasValue);

/**
 * As #fiftyoneDegreesWebBotAuthGetValueString, for the property with the
 * name, without regard to case.
 * @param result from #fiftyoneDegreesWebBotAuthEvaluate
 * @param name of the property
 * @param buffer to copy the text to, which can be NULL where length is 0
 * @param length number of bytes in buffer
 * @param hasValue set to true where the text is the value, and false where it
 * is the message
 * @return the number of bytes in the whole text without the NUL, or 0 where
 * no property has the name
 */
EXTERNAL size_t fiftyoneDegreesWebBotAuthGetValueStringByName(
	const fiftyoneDegreesWebBotAuthResult *result,
	const char *name,
	char *buffer,
	size_t length,
	bool *hasValue);

/**
 * The evidence keys of the values that can change a result, in the order
 * #fiftyoneDegreesWebBotAuthRequest has them. A cache key, an ETag, and a Vary
 * header for a response that depends on a result take these into account.
 * @param index from 0 to less than
 * #FIFTYONE_DEGREES_WEB_BOT_AUTH_EVIDENCE_KEYS_COUNT
 * @return the key, for example header.signature-input, or NULL where the
 * index is past the last
 */
EXTERNAL const char* fiftyoneDegreesWebBotAuthGetEvidenceKey(uint32_t index);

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
