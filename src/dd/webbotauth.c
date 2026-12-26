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

#include <stdint.h>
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

// What one header can hold without an allocation. A signed request has one or
// two members, each with two or three components and six parameters.
#define MEMBERS_ON_STACK 4
#define ITEMS_ON_STACK 8
#define PARAMETERS_ON_STACK 16

// The largest element that sortElements can move.
#define SORT_ELEMENT_BYTES 128

// The types of RFC 8941 section 3.3.
typedef enum value_type_t {
	VALUE_INTEGER,
	VALUE_DECIMAL,
	VALUE_STRING,
	VALUE_TOKEN,
	VALUE_BYTES,
	VALUE_BOOLEAN
} valueType;

// A bare item, as the part of the header text that tells it from another
// value of its type. A String is the text between its quotes with the escapes
// left in, since each character has one spelling. A Byte Sequence is its
// base64 without padding, a number its digits without the zeros that change
// nothing, and a Boolean one digit.
typedef struct value_t {
	const char *text;
	size_t length;
	valueType type;
	bool negative;
} value;

// A parameter. The name points into the header, so names in one header are in
// the order they were written.
typedef struct parameter_t {
	const char *name;
	size_t nameLength;
	value value;
} parameter;

// The parameters of a member or an item, as a range of the header's own.
typedef struct range_t {
	size_t first;
	size_t count;
} range;

// An item of an Inner List.
typedef struct item_t {
	value value;
	range parameters;
} item;

// A dictionary member. The position is where its key first occurs, which
// orders the members as RFC 8941 section 4.2.2 does.
typedef struct member_t {
	const char *key;
	size_t keyLength;
	const char *position;
	bool innerList;
	value value;
	range items;
	range parameters;
} member;

typedef enum dictionary_state_t {
	DICTIONARY_NOT_READ,
	DICTIONARY_READ,
	DICTIONARY_UNREADABLE,
	DICTIONARY_NO_MEMORY
} dictionaryState;

// A header read once, with its members in order of key and one for each key.
// Each array starts in storage the caller gives and moves to memory of twice
// the size when it fills, so what is held is in proportion to the header.
typedef struct dictionary_t {
	member *members;
	size_t membersCount;
	size_t membersCapacity;
	bool membersAllocated;
	item *items;
	size_t itemsCount;
	size_t itemsCapacity;
	bool itemsAllocated;
	parameter *parameters;
	size_t parametersCount;
	size_t parametersCapacity;
	bool parametersAllocated;
	dictionaryState state;
} dictionary;

// Storage for the arrays of one header of ordinary size.
typedef struct storage_t {
	member members[MEMBERS_ON_STACK];
	item items[ITEMS_ON_STACK];
	parameter parameters[PARAMETERS_ON_STACK];
} storage;

// The parser's place in a field value, and where what it reads is written.
typedef struct parser_t {
	const char *next;
	const char *end;
	dictionary *found;
} parser;

static bool isLowerAlpha(char c) {
	return c >= 'a' && c <= 'z';
}

static bool isAlpha(char c) {
	return isLowerAlpha(c) || (c >= 'A' && c <= 'Z');
}

static bool isDigit(char c) {
	return c >= '0' && c <= '9';
}

static int compareSizes(size_t a, size_t b) {
	return a == b ? 0 : (a < b ? -1 : 1);
}

static int comparePositions(const char *a, const char *b) {
	return a == b ? 0 : (a < b ? -1 : 1);
}

static int compareText(
	const char *a,
	size_t aLength,
	const char *b,
	size_t bLength) {
	size_t shorter = aLength < bLength ? aLength : bLength;
	int difference = shorter == 0 ? 0 : memcmp(a, b, shorter);
	return difference != 0 ? difference : compareSizes(aLength, bLength);
}

typedef int (*compareMethod)(
	const void *a,
	const void *b,
	const dictionary *found);

static void swapElements(char *a, char *b, size_t size) {
	char copy[SORT_ELEMENT_BYTES];
	memcpy(copy, a, size);
	memcpy(a, b, size);
	memcpy(b, copy, size);
}

static void siftDown(
	char *elements,
	size_t root,
	size_t count,
	size_t size,
	compareMethod compare,
	const dictionary *found) {
	size_t child;
	while ((child = root * 2 + 1) < count) {
		if (child + 1 < count && compare(
			elements + child * size,
			elements + (child + 1) * size,
			found) < 0) {
			child++;
		}
		if (compare(
			elements + root * size,
			elements + child * size,
			found) >= 0) {
			return;
		}
		swapElements(elements + root * size, elements + child * size, size);
		root = child;
	}
}

// A heap sort, which takes no memory and has the same bound on its work for
// every order of the elements. The C library's qsort promises neither.
static void sortElements(
	void *base,
	size_t count,
	size_t size,
	compareMethod compare,
	const dictionary *found) {
	char *elements = (char*)base;
	size_t i;
	for (i = count / 2; i > 0; i--) {
		siftDown(elements, i - 1, count, size, compare, found);
	}
	for (i = count; i > 1; i--) {
		swapElements(elements, elements + (i - 1) * size, size);
		siftDown(elements, 0, i - 1, size, compare, found);
	}
}

// Makes room for one more element, moving the array to memory of twice the
// size where it is full. Answers false where there is no memory.
static bool reserve(
	void **elements,
	size_t count,
	size_t *capacity,
	bool *allocated,
	size_t size) {
	void *larger;
	size_t newCapacity;
	if (count < *capacity) {
		return true;
	}
	if (*capacity > SIZE_MAX / 2 / size) {
		return false;
	}
	newCapacity = *capacity == 0 ? 1 : *capacity * 2;
	larger = Malloc(newCapacity * size);
	if (larger == NULL) {
		return false;
	}
	if (count > 0) {
		memcpy(larger, *elements, count * size);
	}
	if (*allocated) {
		Free(*elements);
	}
	*elements = larger;
	*capacity = newCapacity;
	*allocated = true;
	return true;
}

static bool addParameter(dictionary *found, const parameter *added) {
	void *elements = found->parameters;
	if (reserve(
		&elements,
		found->parametersCount,
		&found->parametersCapacity,
		&found->parametersAllocated,
		sizeof(parameter)) == false) {
		found->state = DICTIONARY_NO_MEMORY;
		return false;
	}
	found->parameters = (parameter*)elements;
	found->parameters[found->parametersCount++] = *added;
	return true;
}

static bool addItem(dictionary *found, const item *added) {
	void *elements = found->items;
	if (reserve(
		&elements,
		found->itemsCount,
		&found->itemsCapacity,
		&found->itemsAllocated,
		sizeof(item)) == false) {
		found->state = DICTIONARY_NO_MEMORY;
		return false;
	}
	found->items = (item*)elements;
	found->items[found->itemsCount++] = *added;
	return true;
}

static bool addMember(dictionary *found, const member *added) {
	void *elements = found->members;
	if (reserve(
		&elements,
		found->membersCount,
		&found->membersCapacity,
		&found->membersAllocated,
		sizeof(member)) == false) {
		found->state = DICTIONARY_NO_MEMORY;
		return false;
	}
	found->members = (member*)elements;
	found->members[found->membersCount++] = *added;
	return true;
}

// A dictionary not read yet, in the storage given or with none.
static void initDictionary(dictionary *found, storage *initial) {
	memset(found, 0, sizeof(*found));
	found->state = DICTIONARY_NOT_READ;
	if (initial != NULL) {
		found->members = initial->members;
		found->membersCapacity = MEMBERS_ON_STACK;
		found->items = initial->items;
		found->itemsCapacity = ITEMS_ON_STACK;
		found->parameters = initial->parameters;
		found->parametersCapacity = PARAMETERS_ON_STACK;
	}
}

static void freeDictionary(dictionary *found) {
	if (found->membersAllocated) {
		Free(found->members);
	}
	if (found->itemsAllocated) {
		Free(found->items);
	}
	if (found->parametersAllocated) {
		Free(found->parameters);
	}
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
	const char *start = p->next;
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
	*key = start;
	*length = (size_t)(p->next - start);
	return true;
}

// RFC 8941 section 4.2.5.
static bool parseString(parser *p, value *result) {
	const char *start;
	char c;
	p->next++;
	start = p->next;
	while (atEnd(p) == false) {
		c = *p->next++;
		if (c == '\\') {
			if (atEnd(p) || (*p->next != '"' && *p->next != '\\')) {
				return false;
			}
			p->next++;
		}
		else if (c == '"') {
			result->type = VALUE_STRING;
			result->text = start;
			result->length = (size_t)(p->next - 1 - start);
			return true;
		}
		else if ((unsigned char)c < ' ' || (unsigned char)c >= 0x7f) {
			return false;
		}
	}
	return false;
}

// RFC 8941 section 4.2.6.
static bool parseToken(parser *p, value *result) {
	result->type = VALUE_TOKEN;
	result->text = p->next;
	p->next++;
	while (atEnd(p) == false && (
		isAlpha(*p->next) ||
		isDigit(*p->next) ||
		(*p->next != '\0' &&
			strchr("!#$%&'*+-.^_`|~:/", *p->next) != NULL))) {
		p->next++;
	}
	result->length = (size_t)(p->next - result->text);
	return true;
}

// RFC 8941 section 4.2.7. The characters between the colons are base64, with
// the padding put back where it was left off. Once padded, the '=' may only
// end the last group, and at most two of them.
static bool parseByteSequence(parser *p, value *result) {
	const char *start, *c;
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
	result->type = VALUE_BYTES;
	result->text = start;
	result->length = length - padding;
	return true;
}

// RFC 8941 section 4.2.8.
static bool parseBoolean(parser *p, value *result) {
	p->next++;
	if (atEnd(p) || (*p->next != '0' && *p->next != '1')) {
		return false;
	}
	result->type = VALUE_BOOLEAN;
	result->text = p->next;
	result->length = 1;
	p->next++;
	return true;
}

// RFC 8941 section 4.2.4. The zeros at the start of the number, and at the
// end of a fraction, are left out of the text, as is the sign of a zero, as
// they are in the serialized number (sections 4.1.4 and 4.1.5).
static bool parseNumber(parser *p, value *result) {
	size_t integerDigits = 0, fractionDigits = 0, length = 0;
	bool isDecimal = false, isZero = true;
	const char *start, *end;
	if (*p->next == '-') {
		result->negative = true;
		p->next++;
	}
	if (atEnd(p) || isDigit(*p->next) == false) {
		return false;
	}
	start = p->next;
	while (atEnd(p) == false) {
		if (isDigit(*p->next)) {
			isZero = isZero && *p->next == '0';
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
	if (isDecimal && (
		fractionDigits < 1 ||
		fractionDigits > maxDecimalFractionDigits)) {
		return false;
	}
	end = p->next;
	while (integerDigits > 1 && *start == '0') {
		start++;
		integerDigits--;
	}
	while (fractionDigits > 1 && *(end - 1) == '0') {
		end--;
		fractionDigits--;
	}
	result->type = isDecimal ? VALUE_DECIMAL : VALUE_INTEGER;
	result->text = start;
	result->length = (size_t)(end - start);
	result->negative = result->negative && isZero == false;
	return true;
}

// RFC 8941 section 4.2.3.1.
static bool parseBareItem(parser *p, value *result) {
	char c;
	if (atEnd(p)) {
		return false;
	}
	result->negative = false;
	c = *p->next;
	if (c == '"') {
		return parseString(p, result);
	}
	if (c == ':') {
		return parseByteSequence(p, result);
	}
	if (c == '?') {
		return parseBoolean(p, result);
	}
	if (c == '-' || isDigit(c)) {
		return parseNumber(p, result);
	}
	if (isAlpha(c) || c == '*') {
		return parseToken(p, result);
	}
	return false;
}

// A key with no value has the value true (RFC 8941 sections 3.1.2 and 3.2).
static void setTrue(value *result) {
	result->type = VALUE_BOOLEAN;
	result->text = "1";
	result->length = 1;
	result->negative = false;
}

// Orders parameters by name, and those with one name as they were written.
static int compareParameterNames(
	const void *a,
	const void *b,
	const dictionary *found) {
	const parameter *x = (const parameter*)a, *y = (const parameter*)b;
	int difference = compareText(
		x->name, x->nameLength, y->name, y->nameLength);
	(void)found;
	return difference != 0 ? difference : comparePositions(x->name, y->name);
}

static int compareParameterPositions(
	const void *a,
	const void *b,
	const dictionary *found) {
	(void)found;
	return comparePositions(
		((const parameter*)a)->name, ((const parameter*)b)->name);
}

// Leaves one parameter for each name, with the last value written and in the
// first one's place, as RFC 8941 section 4.2.3.2 says.
static void keepLastParameters(dictionary *found, size_t first) {
	parameter *list = found->parameters + first;
	size_t count = found->parametersCount - first, i, kept = 0;
	if (count < 2) {
		return;
	}
	sortElements(
		list, count, sizeof(parameter), compareParameterNames, found);
	for (i = 1; i < count; i++) {
		if (compareText(
			list[kept].name,
			list[kept].nameLength,
			list[i].name,
			list[i].nameLength) == 0) {
			list[kept].value = list[i].value;
		}
		else {
			list[++kept] = list[i];
		}
	}
	count = kept + 1;
	sortElements(
		list, count, sizeof(parameter), compareParameterPositions, found);
	found->parametersCount = first + count;
}

// RFC 8941 section 4.2.3.2.
static bool parseParameters(parser *p, range *result) {
	parameter current;
	result->first = p->found->parametersCount;
	while (atEnd(p) == false && *p->next == ';') {
		p->next++;
		skipSpaces(p);
		if (parseKey(p, &current.name, &current.nameLength) == false) {
			return false;
		}
		setTrue(&current.value);
		if (atEnd(p) == false && *p->next == '=') {
			p->next++;
			if (parseBareItem(p, &current.value) == false) {
				return false;
			}
		}
		if (addParameter(p->found, &current) == false) {
			return false;
		}
	}
	keepLastParameters(p->found, result->first);
	result->count = p->found->parametersCount - result->first;
	return true;
}

// RFC 8941 section 4.2.1.2.
static bool parseInnerList(parser *p, range *result) {
	item current;
	result->first = p->found->itemsCount;
	p->next++;
	while (true) {
		skipSpaces(p);
		if (atEnd(p)) {
			return false;
		}
		if (*p->next == ')') {
			p->next++;
			result->count = p->found->itemsCount - result->first;
			return true;
		}
		if (parseBareItem(p, &current.value) == false ||
			parseParameters(p, &current.parameters) == false ||
			addItem(p->found, &current) == false) {
			return false;
		}
		if (atEnd(p) == false && *p->next != ' ' && *p->next != ')') {
			return false;
		}
	}
}

// RFC 8941 section 4.2.2, before the members with one key are made one.
static bool parseMembers(parser *p) {
	member current;
	skipSpaces(p);
	while (atEnd(p) == false) {
		memset(&current, 0, sizeof(current));
		if (parseKey(p, &current.key, &current.keyLength) == false) {
			return false;
		}
		current.position = current.key;
		setTrue(&current.value);
		if (atEnd(p) == false && *p->next == '=') {
			p->next++;
			current.innerList = atEnd(p) == false && *p->next == '(';
			if ((current.innerList ?
				parseInnerList(p, &current.items) :
				parseBareItem(p, &current.value)) == false) {
				return false;
			}
		}
		if (parseParameters(p, &current.parameters) == false ||
			addMember(p->found, &current) == false) {
			return false;
		}
		skipOptionalWhitespace(p);
		if (atEnd(p)) {
			break;
		}
		if (*p->next != ',') {
			return false;
		}
		p->next++;
		skipOptionalWhitespace(p);
		if (atEnd(p)) {
			// RFC 8941 does not allow a trailing comma.
			return false;
		}
	}
	return true;
}

static int compareKeys(const member *a, const member *b) {
	return compareText(a->key, a->keyLength, b->key, b->keyLength);
}

// Orders members by key, and those with one key as they were written.
static int compareMembers(
	const void *a,
	const void *b,
	const dictionary *found) {
	const member *x = (const member*)a, *y = (const member*)b;
	int difference = compareKeys(x, y);
	(void)found;
	return difference != 0 ?
		difference : comparePositions(x->position, y->position);
}

// Orders the members by key and leaves one for each key, with the last value
// written and in the first one's place, as RFC 8941 section 4.2.2 says.
static void keepLastMembers(dictionary *found) {
	member *list = found->members;
	const char *position;
	size_t i, kept = 0;
	if (found->membersCount < 2) {
		return;
	}
	sortElements(
		list, found->membersCount, sizeof(member), compareMembers, found);
	for (i = 1; i < found->membersCount; i++) {
		if (compareKeys(&list[kept], &list[i]) == 0) {
			position = list[kept].position;
			list[kept] = list[i];
			list[kept].position = position;
		}
		else {
			list[++kept] = list[i];
		}
	}
	found->membersCount = kept + 1;
}

// Reads a field value as an RFC 8941 dictionary, in one pass. Answers false
// where it cannot be read, or where memory runs out, which the state tells
// apart.
static bool readDictionary(
	const char *text,
	size_t length,
	dictionary *found) {
	parser p;
	p.next = text;
	p.end = text + length;
	p.found = found;
	if (parseMembers(&p) == false) {
		if (found->state != DICTIONARY_NO_MEMORY) {
			found->state = DICTIONARY_UNREADABLE;
		}
		return false;
	}
	keepLastMembers(found);
	found->state = DICTIONARY_READ;
	return true;
}

static const parameter* findParameter(
	const dictionary *found,
	const range *parameters,
	const char *name) {
	const parameter *current = found->parameters + parameters->first;
	const size_t length = strlen(name);
	size_t i;
	for (i = 0; i < parameters->count; i++, current++) {
		if (current->nameLength == length &&
			memcmp(current->name, name, length) == 0) {
			return current;
		}
	}
	return NULL;
}

static bool isText(const value *checked, const char *text) {
	return checked->length == strlen(text) &&
		memcmp(checked->text, text, checked->length) == 0;
}

static bool isString(const value *checked, const char *text) {
	return checked->type == VALUE_STRING && isText(checked, text);
}

// Whether a Signature-Input member is a Web Bot Auth signature's. A signature
// input is an Inner List with the signature parameters on it (RFC 9421
// section 4.1), and its tag is a String (section 2.3).
static bool isTagged(const dictionary *inputs, const member *input) {
	const parameter *tag;
	if (input->innerList == false) {
		return false;
	}
	tag = findParameter(inputs, &input->parameters, tagName);
	return tag != NULL && isString(&tag->value, tagWebBotAuth);
}

// Whether a Signature member is a signature, being a Byte Sequence (RFC 9421
// section 4.2).
static bool isSignature(const member *signature) {
	return signature->innerList == false &&
		signature->value.type == VALUE_BYTES;
}

// Whether a tagged Signature-Input member has a Signature member with the
// same key whose value is a Byte Sequence. Both are in order of key.
static bool anyTaggedSigned(
	const dictionary *inputs,
	const dictionary *signatures) {
	size_t i, s = 0;
	int difference;
	for (i = 0; i < inputs->membersCount; i++) {
		if (isTagged(inputs, &inputs->members[i]) == false) {
			continue;
		}
		difference = 1;
		while (s < signatures->membersCount &&
			(difference = compareKeys(
				&signatures->members[s], &inputs->members[i])) < 0) {
			s++;
		}
		if (s < signatures->membersCount &&
			difference == 0 &&
			isSignature(&signatures->members[s])) {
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
	(void)exception; // Not used when exceptions are disabled.
	storage signatureStorage, inputStorage;
	dictionary signatures, inputs;
	bool result = false;

	// Nearly every request carries neither header.
	if (signature == NULL || signatureInput == NULL) {
		return false;
	}

	initDictionary(&signatures, &signatureStorage);
	initDictionary(&inputs, &inputStorage);
	if (readDictionary(signature, signatureLength, &signatures) &&
		readDictionary(signatureInput, signatureInputLength, &inputs)) {
		result = anyTaggedSigned(&inputs, &signatures);
	}
	if (signatures.state == DICTIONARY_NO_MEMORY ||
		inputs.state == DICTIONARY_NO_MEMORY) {
		EXCEPTION_SET(FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY);
	}
	freeDictionary(&signatures);
	freeDictionary(&inputs);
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
