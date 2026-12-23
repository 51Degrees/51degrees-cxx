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

#include "webbotauth.h"
#include "fiftyone.h"

#include <stdlib.h>
#include <string.h>

// The tag a Web Bot Auth signature carries, from section 5.2 of
// draft-ietf-webbotauth-httpsig-protocol-01.
static const char tagName[] = "tag";
static const char tagWebBotAuth[] = "web-bot-auth";

// RFC 8941 section 3.3.1 limits an integer to 15 digits, and section 3.3.2 a
// decimal to 12 digits before the point and 3 after it. Each limit is a
// size_t, the type of the counts it is compared with.
static const size_t maxIntegerDigits = 15;
static const size_t maxDecimalIntegerDigits = 12;
static const size_t maxDecimalCharacters = 16;
static const size_t maxDecimalFractionDigits = 3;

// Base64 groups four characters, and a group ends with at most two '='.
static const size_t base64Group = 4;
static const size_t base64MaxPadding = 2;

// Members held without an allocation. A signed request has one or two.
#define MEMBERS_ON_STACK 8

// A dictionary member's key, and whether its own parameters carry the Web
// Bot Auth tag. The position breaks ties between members with the same key.
typedef struct member_t {
	const char *key;
	size_t keyLength;
	bool tagged;
	bool bytes;
	size_t position;
} member;

// The parser's place in a field value.
typedef struct parser_t {
	const unsigned char *next;
	const unsigned char *end;
} parser;

// Where each member found is written, or NULL to count them only.
typedef struct members_t {
	member *items;
	size_t count;
} members;

static bool isLowerAlpha(unsigned char c) {
	return c >= 'a' && c <= 'z';
}

static bool isAlpha(unsigned char c) {
	return isLowerAlpha(c) || (c >= 'A' && c <= 'Z');
}

static bool isDigit(unsigned char c) {
	return c >= '0' && c <= '9';
}

static bool atEnd(const parser *p) {
	return p->next >= p->end;
}

static void skipSpaces(parser *p) {
	while (atEnd(p) == false && *p->next == ' ') {
		p->next++;
	}
}

static void skipOptionalWhitespace(parser *p) {
	while (atEnd(p) == false && (*p->next == ' ' || *p->next == '\t')) {
		p->next++;
	}
}

// RFC 8941 section 4.2.3.3.
static bool parseKey(parser *p, const char **key, size_t *length) {
	const unsigned char *start = p->next;
	if (atEnd(p) || (isLowerAlpha(*p->next) == false && *p->next != '*')) {
		return false;
	}
	p->next++;
	while (atEnd(p) == false && (
		isLowerAlpha(*p->next) ||
		isDigit(*p->next) ||
		*p->next == '_' ||
		*p->next == '-' ||
		*p->next == '.' ||
		*p->next == '*')) {
		p->next++;
	}
	*key = (const char*)start;
	*length = (size_t)(p->next - start);
	return true;
}

// RFC 8941 section 4.2.5. Where tagged is not NULL it is set to whether the
// string, once its escapes are removed, is the Web Bot Auth tag.
static bool parseString(parser *p, bool *tagged) {
	size_t matched = 0;
	bool matches = true;
	unsigned char c;
	p->next++;
	while (atEnd(p) == false) {
		c = *p->next++;
		if (c == '\\') {
			if (atEnd(p)) {
				return false;
			}
			c = *p->next++;
			if (c != '"' && c != '\\') {
				return false;
			}
		}
		else if (c == '"') {
			if (tagged != NULL) {
				*tagged = matches && matched == sizeof(tagWebBotAuth) - 1;
			}
			return true;
		}
		else if (c < ' ' || c >= 0x7f) {
			return false;
		}
		matches = matches &&
			matched < sizeof(tagWebBotAuth) - 1 &&
			c == (unsigned char)tagWebBotAuth[matched];
		matched++;
	}
	return false;
}

// RFC 8941 section 4.2.6. A Token is never the Web Bot Auth tag, because
// the tag parameter is a String (RFC 9421 section 2.3).
static bool parseToken(parser *p) {
	p->next++;
	while (atEnd(p) == false && (
		isAlpha(*p->next) ||
		isDigit(*p->next) ||
		(*p->next != '\0' &&
			strchr("!#$%&'*+-.^_`|~:/", *p->next) != NULL))) {
		p->next++;
	}
	return true;
}

// RFC 8941 section 4.2.7. The characters between the colons are base64, with
// the padding put back where it was left off. Once padded, the '=' may only
// end the last group, and at most two of them.
static bool parseByteSequence(parser *p) {
	const unsigned char *start, *c;
	size_t length, padding = 0, padded;
	p->next++;
	start = p->next;
	while (atEnd(p) == false && *p->next != ':') {
		if (isAlpha(*p->next) == false &&
			isDigit(*p->next) == false &&
			*p->next != '+' &&
			*p->next != '/' &&
			*p->next != '=') {
			return false;
		}
		p->next++;
	}
	if (atEnd(p)) {
		return false;
	}
	length = (size_t)(p->next - start);
	p->next++;
	if (length % base64Group == 1) {
		return false;
	}
	padded = length % base64Group == 0 ?
		0 : base64Group - length % base64Group;
	for (c = start + length; c > start && *(c - 1) == '='; c--) {
		padding++;
	}
	if (padding + padded > base64MaxPadding) {
		return false;
	}
	for (c = start; c < start + length - padding; c++) {
		if (*c == '=') {
			return false;
		}
	}
	return true;
}

// RFC 8941 section 4.2.8.
static bool parseBoolean(parser *p) {
	p->next++;
	if (atEnd(p) || (*p->next != '0' && *p->next != '1')) {
		return false;
	}
	p->next++;
	return true;
}

// RFC 8941 section 4.2.4.
static bool parseNumber(parser *p) {
	size_t integerDigits = 0, fractionDigits = 0, length = 0;
	bool isDecimal = false;
	if (*p->next == '-') {
		p->next++;
	}
	if (atEnd(p) || isDigit(*p->next) == false) {
		return false;
	}
	while (atEnd(p) == false) {
		if (isDigit(*p->next)) {
			if (isDecimal) {
				fractionDigits++;
			}
			else {
				integerDigits++;
			}
		}
		else if (*p->next == '.' && isDecimal == false) {
			if (integerDigits > maxDecimalIntegerDigits) {
				return false;
			}
			isDecimal = true;
		}
		else {
			break;
		}
		length++;
		p->next++;
		if (length > (isDecimal ?
			maxDecimalCharacters : maxIntegerDigits)) {
			return false;
		}
	}
	return isDecimal == false || (
		fractionDigits >= 1 &&
		fractionDigits <= maxDecimalFractionDigits);
}

// RFC 8941 section 4.2.3.1.
static bool parseBareItem(parser *p, bool *tagged) {
	unsigned char c;
	if (tagged != NULL) {
		*tagged = false;
	}
	if (atEnd(p)) {
		return false;
	}
	c = *p->next;
	if (c == '"') {
		return parseString(p, tagged);
	}
	if (c == ':') {
		return parseByteSequence(p);
	}
	if (c == '?') {
		return parseBoolean(p);
	}
	if (c == '-' || isDigit(c)) {
		return parseNumber(p);
	}
	if (isAlpha(c) || c == '*') {
		return parseToken(p);
	}
	return false;
}

// RFC 8941 section 4.2.3.2. Where tagged is not NULL it is set to whether the
// last tag parameter, which is the one that counts when a key repeats, is
// the Web Bot Auth tag.
static bool parseParameters(parser *p, bool *tagged) {
	const char *key;
	size_t keyLength;
	bool isTag, isWebBotAuth;
	while (atEnd(p) == false && *p->next == ';') {
		p->next++;
		skipSpaces(p);
		if (parseKey(p, &key, &keyLength) == false) {
			return false;
		}
		isTag = keyLength == sizeof(tagName) - 1 &&
			memcmp(key, tagName, keyLength) == 0;
		isWebBotAuth = false;
		if (atEnd(p) == false && *p->next == '=') {
			p->next++;
			if (parseBareItem(p, &isWebBotAuth) == false) {
				return false;
			}
		}
		if (isTag && tagged != NULL) {
			*tagged = isWebBotAuth;
		}
	}
	return true;
}

// RFC 8941 section 4.2.1.2.
static bool parseInnerList(parser *p) {
	p->next++;
	while (true) {
		skipSpaces(p);
		if (atEnd(p)) {
			return false;
		}
		if (*p->next == ')') {
			p->next++;
			return true;
		}
		if (parseBareItem(p, NULL) == false ||
			parseParameters(p, NULL) == false) {
			return false;
		}
		if (atEnd(p) == false && *p->next != ' ' && *p->next != ')') {
			return false;
		}
	}
}

// RFC 8941 section 4.2.2. Answers false where the field value cannot be
// read. Each member is counted, and written to the items where there are
// any, in the order the field value gives them.
static bool parseDictionary(
	const char *value,
	size_t length,
	members *found) {
	parser p = {
		(const unsigned char*)value,
		(const unsigned char*)value + length };
	member current;
	bool innerList;
	found->count = 0;
	skipSpaces(&p);
	while (atEnd(&p) == false) {
		if (parseKey(&p, &current.key, &current.keyLength) == false) {
			return false;
		}
		current.tagged = false;
		current.bytes = false;
		current.position = found->count;
		innerList = false;
		if (atEnd(&p) == false && *p.next == '=') {
			p.next++;
			if (atEnd(&p) == false && *p.next == '(') {
				innerList = true;
				if (parseInnerList(&p) == false) {
					return false;
				}
			}
			else {
				current.bytes = atEnd(&p) == false && *p.next == ':';
				if (parseBareItem(&p, NULL) == false) {
					return false;
				}
			}
		}
		if (parseParameters(&p, &current.tagged) == false) {
			return false;
		}
		// A signature input is an Inner List with the signature parameters
		// on it (RFC 9421 section 4.1), so a tag on any other member is no
		// signature's tag.
		current.tagged = current.tagged && innerList;
		if (found->items != NULL) {
			found->items[found->count] = current;
		}
		found->count++;
		skipOptionalWhitespace(&p);
		if (atEnd(&p)) {
			break;
		}
		if (*p.next != ',') {
			return false;
		}
		p.next++;
		skipOptionalWhitespace(&p);
		if (atEnd(&p)) {
			// RFC 8941 does not allow a trailing comma.
			return false;
		}
	}
	return true;
}

// Orders members by key, and members with the same key by position.
static int compareMembers(const void *a, const void *b) {
	const member *x = (const member*)a, *y = (const member*)b;
	size_t shorter = x->keyLength < y->keyLength ?
		x->keyLength : y->keyLength;
	int difference = memcmp(x->key, y->key, shorter);
	if (difference != 0) {
		return difference;
	}
	if (x->keyLength != y->keyLength) {
		return x->keyLength < y->keyLength ? -1 : 1;
	}
	if (x->position != y->position) {
		return x->position < y->position ? -1 : 1;
	}
	return 0;
}

static bool sameKey(const member *x, const member *y) {
	return x->keyLength == y->keyLength &&
		memcmp(x->key, y->key, x->keyLength) == 0;
}

// Reads a field value twice, first to count its members and then to write
// them, sorted by key, into the stack items or into memory allocated for
// them, which the caller frees where it is not the stack items.
static bool readMembers(
	const char *value,
	size_t length,
	member *stack,
	members *found,
	fiftyoneDegreesException *exception) {
	(void)exception; // Not used when exceptions are disabled.
	found->items = NULL;
	if (parseDictionary(value, length, found) == false) {
		return false;
	}
	if (found->count == 0) {
		return true;
	}
	found->items = found->count <= MEMBERS_ON_STACK ?
		stack : (member*)Malloc(sizeof(member) * found->count);
	if (found->items == NULL) {
		EXCEPTION_SET(FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY);
		return false;
	}
	parseDictionary(value, length, found);
	qsort(found->items, found->count, sizeof(member), compareMembers);
	return true;
}

// Whether a Signature-Input member that counts is tagged and has a Signature
// member with the same key whose value is a Byte Sequence. Where a key
// repeats, the last member with it counts, as RFC 8941 section 4.2.2 says. A
// Signature member's value is the signature, a Byte Sequence (RFC 9421
// section 4.2). Both are sorted by key, and members with the same key by
// position.
static bool anyTaggedSigned(const members *inputs, const members *signatures) {
	size_t i, s = 0;
	for (i = 0; i < inputs->count; i++) {
		if (i + 1 < inputs->count &&
			sameKey(&inputs->items[i], &inputs->items[i + 1])) {
			continue;
		}
		if (inputs->items[i].tagged == false) {
			continue;
		}
		while (s < signatures->count &&
			compareMembers(&signatures->items[s], &inputs->items[i]) < 0 &&
			sameKey(&signatures->items[s], &inputs->items[i]) == false) {
			s++;
		}
		while (s + 1 < signatures->count &&
			sameKey(&signatures->items[s], &inputs->items[i]) &&
			sameKey(&signatures->items[s + 1], &inputs->items[i])) {
			s++;
		}
		if (s < signatures->count &&
			sameKey(&signatures->items[s], &inputs->items[i]) &&
			signatures->items[s].bytes) {
			return true;
		}
	}
	return false;
}

bool fiftyoneDegreesWebBotAuthHasSignature(
	const char *signature,
	size_t signatureLength,
	const char *signatureInput,
	size_t signatureInputLength,
	fiftyoneDegreesException *exception) {
	member signatureStack[MEMBERS_ON_STACK], inputStack[MEMBERS_ON_STACK];
	members signatures = { NULL, 0 }, inputs = { NULL, 0 };
	bool result = false;

	// Nearly every request carries neither header.
	if (signature == NULL || signatureInput == NULL) {
		return false;
	}

	if (readMembers(
			signature,
			signatureLength,
			signatureStack,
			&signatures,
			exception) &&
		readMembers(
			signatureInput,
			signatureInputLength,
			inputStack,
			&inputs,
			exception)) {
		result = anyTaggedSigned(&inputs, &signatures);
	}

	if (signatures.items != NULL && signatures.items != signatureStack) {
		Free(signatures.items);
	}
	if (inputs.items != NULL && inputs.items != inputStack) {
		Free(inputs.items);
	}
	return result;
}

int fiftyoneDegreesWebBotAuthGetRequiredPropertyIndex(
	fiftyoneDegreesResultsDeviceDetection *results) {
	DataSetBase *dataSet = (DataSetBase*)results->b.dataSet;
	int requiredIndex = PropertiesGetRequiredPropertyIndexFromName(
		dataSet->available,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY);
	return requiredIndex >= 0 ?
		requiredIndex : FIFTYONE_DEGREES_WEB_BOT_AUTH_REQUIRED_INDEX;
}

bool fiftyoneDegreesWebBotAuthSetIsCrawler(
	fiftyoneDegreesResultsDeviceDetection *results,
	fiftyoneDegreesException *exception) {
	(void)exception; // Not used when exceptions are disabled.
	DataSetBase *dataSet = (DataSetBase*)results->b.dataSet;
	int availableIndex = PropertiesGetAvailableIndexFromName(
		dataSet->available,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY);
	if (availableIndex < 0) {
		// The data set has no IsCrawler, so the value is held one past the
		// last available property, where the results' getters look for it.
		availableIndex = (int)dataSet->available->count;
	}
	if (results->b.overrides == NULL || results->b.overrides->capacity == 0) {
		EXCEPTION_SET(FIFTYONE_DEGREES_STATUS_INSUFFICIENT_CAPACITY);
		return false;
	}
	if (OverridesAdd(
		results->b.overrides,
		availableIndex,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_VALUE) == false) {
		EXCEPTION_SET(results->b.overrides->status);
		return false;
	}
	return true;
}

bool fiftyoneDegreesWebBotAuthSetIsCrawlerFromHeaders(
	fiftyoneDegreesResultsDeviceDetection *results,
	const char *signature,
	size_t signatureLength,
	const char *signatureInput,
	size_t signatureInputLength,
	fiftyoneDegreesException *exception) {
	bool carries = fiftyoneDegreesWebBotAuthHasSignature(
		signature,
		signatureLength,
		signatureInput,
		signatureInputLength,
		exception);
	if (carries) {
		fiftyoneDegreesWebBotAuthSetIsCrawler(results, exception);
	}
	return carries;
}
