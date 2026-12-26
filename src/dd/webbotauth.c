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
#include "../common/ip.h"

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

// Any element that sortElements moves.
typedef union sort_element_t {
	member member;
	item item;
	parameter parameter;
} sortElement;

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

static char toLower(char c) {
	return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

// Whether the text is the lower case literal, without regard to case.
static bool equalsIgnoreCase(
	const char *text,
	size_t length,
	const char *literal) {
	size_t i;
	if (length != strlen(literal)) {
		return false;
	}
	for (i = 0; i < length; i++) {
		if (toLower(text[i]) != literal[i]) {
			return false;
		}
	}
	return true;
}

static bool startsWithIgnoreCase(
	const char *text,
	size_t length,
	const char *literal) {
	const size_t literalLength = strlen(literal);
	return length >= literalLength &&
		equalsIgnoreCase(text, literalLength, literal);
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
	char copy[sizeof(sortElement)];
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
	parameter *list;
	size_t count = found->parametersCount - first, i, kept = 0;
	if (count < 2) {
		return;
	}
	list = found->parameters + first;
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

// The text of each status, reason, no value reason, property, and evidence
// key, in the order of its enumeration.
static const char* const statusText[FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_COUNT] = {
	FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_TEXT_ABSENT,
	FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_TEXT_INVALID,
	FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_TEXT_UNVERIFIED,
	FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_TEXT_TIMEOUT,
	FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_TEXT_VERIFIED
};

static const struct {
	const char *text;
	fiftyoneDegreesWebBotAuthStatus status;
} reasons[FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_COUNT] = {
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_NO_SIGNATURE,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_ABSENT },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_MALFORMED,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_INVALID },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_TAG_MISMATCH,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_INVALID },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_MISSING_PARAMETER,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_INVALID },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_EXPIRED,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_INVALID },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_NOT_YET_VALID,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_INVALID },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_NO_AGENT,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_UNVERIFIED },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_INLINE_DIRECTORY,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_UNVERIFIED },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_UNBOUND_SIGNATURE,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_INVALID },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_COMPONENT_UNAVAILABLE,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_UNVERIFIED },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_DIRECTORY_PENDING,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_TIMEOUT },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_DIRECTORY_UNAVAILABLE,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_UNVERIFIED },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_UNKNOWN_KEY,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_INVALID },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_KEY_EXPIRED,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_INVALID },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_UNSUPPORTED_ALGORITHM,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_UNVERIFIED },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_BASE_TOO_LARGE,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_UNVERIFIED },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_SIGNATURE_MISMATCH,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_INVALID },
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TEXT_VERIFIED,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_VERIFIED }
};

static const char* const noValueMessages[FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_COUNT] = {
	NULL,
	"No signature headers were present in the request",
	"The signature headers could not be read",
	"No signature in the request was made for automated agent traffic",
	"The signature named no agent, so there was nowhere to fetch a key from",
	"The signature covered nothing that ties it to this request, so it was "
		"not checked.",
	"The agent sent its key with the request rather than publishing it, "
		"which this element does not accept.",
	"The signature did not carry this information",
	"The signature was not verified so the directory was not read",
	"No agent card available"
};

static const char* const propertyNames[FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_COUNT] = {
	"AgentSignature",
	"AgentSignatureReason",
	"AgentSignatureAgent",
	"AgentSignatureKeyId",
	"AgentSignatureAlgorithm",
	"AgentSignatureCreated",
	"AgentSignatureExpires",
	"AgentSignatureNonce",
	"AgentSignaturePurpose",
	"AgentSignatureName",
	"AgentSignatureProductToken",
	"AgentSignatureCardUrl"
};

static const char* const evidenceKeys[
	FIFTYONE_DEGREES_WEB_BOT_AUTH_EVIDENCE_KEYS_COUNT] = {
	"header.signature",
	"header.signature-input",
	"header.signature-agent",
	"header.host",
	"header.protocol",
	"server.request-method",
	"server.request-path",
	"server.request-query"
};

// The reason for a signature that passes every check of the headers. The
// specification defines it as "The key directory could not be fetched or could
// not be read", and no directory is fetched here.
static const fiftyoneDegreesWebBotAuthReason reasonHeadersPassed =
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_DIRECTORY_UNAVAILABLE;

// The media type a key set in a data: URI has to state.
static const char directoryMediaType[] =
	"application/http-message-signatures-directory+json";

static const int64_t secondsInDay = 86400;

const fiftyoneDegreesWebBotAuthOptions
	fiftyoneDegreesWebBotAuthDefaultOptions = {
		FIFTYONE_DEGREES_WEB_BOT_AUTH_DEFAULT_CLOCK_SKEW_SECONDS,
		0,
		true
};

// What a request with no signature gets.
#define NO_SIGNATURE_STRING \
	{ NULL, 0, FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NO_SIGNATURE }
#define NO_SIGNATURE_TIME { 0, FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NO_SIGNATURE }
static const fiftyoneDegreesWebBotAuthResult noSignatureResult = {
	FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_ABSENT,
	FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_NO_SIGNATURE,
	false,
	NO_SIGNATURE_STRING,
	NO_SIGNATURE_STRING,
	NO_SIGNATURE_STRING,
	NO_SIGNATURE_STRING,
	NO_SIGNATURE_TIME,
	NO_SIGNATURE_TIME,
	0,
	{ FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_NO_SIGNATURE,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_NO_SIGNATURE,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_NO_SIGNATURE }
};

// The request being evaluated, with each of its headers read at most once.
typedef struct evaluation_t {
	fiftyoneDegreesWebBotAuthRequest request; // Headers without outer space
	int64_t now;
	int64_t clockSkew;
	int64_t maxLifetime;
	dictionary signatures;
	dictionary inputs;
	dictionary agents;
	bool agentsOlderForm; // One quoted string, so there is no dictionary
	dictionary host; // Read only where a component names a member of it
	dictionary protocol;
} evaluation;

// The value without the spaces and tabs around it, which are the only
// characters that RFC 9110 section 5.6.3 has as optional white space.
static fiftyoneDegreesWebBotAuthField trim(
	fiftyoneDegreesWebBotAuthField field) {
	#define IS_SPACE(c) ((c) == ' ' || (c) == '\t')
	if (field.text != NULL) {
		while (field.length > 0 && IS_SPACE(field.text[field.length - 1])) {
			field.length--;
		}
		while (field.length > 0 && IS_SPACE(*field.text)) {
			field.text++;
			field.length--;
		}
	}
	return field;
	#undef IS_SPACE
}

static int base64Value(char c) {
	if (c >= 'A' && c <= 'Z') {
		return c - 'A';
	}
	if (isLowerAlpha(c)) {
		return c - 'a' + 26;
	}
	if (isDigit(c)) {
		return c - '0' + 52;
	}
	return c == '+' ? 62 : 63;
}

// The value of the last character of a Byte Sequence, without the bits that
// are past the last byte.
static int lastBase64Value(const value *bytes) {
	const int last = base64Value(bytes->text[bytes->length - 1]);
	const size_t over = bytes->length % base64Group;
	return over == 2 ? last & ~15 : (over == 3 ? last & ~3 : last);
}

// Orders values so that two are equal where their serialization is. It is one
// order over the values of every type, which a sort needs.
static int compareValues(const value *a, const value *b) {
	int difference;
	if (a->type != b->type) {
		return a->type < b->type ? -1 : 1;
	}
	if (a->negative != b->negative) {
		return a->negative ? -1 : 1;
	}
	if (a->type != VALUE_BYTES) {
		return compareText(a->text, a->length, b->text, b->length);
	}
	// The length comes first, because the last character is compared without
	// its unused bits, and one place in the text is last only for values of
	// one length.
	difference = compareSizes(a->length, b->length);
	if (difference != 0 || a->length == 0) {
		return difference;
	}
	difference = memcmp(a->text, b->text, a->length - 1);
	return difference != 0 ?
		difference : lastBase64Value(a) - lastBase64Value(b);
}

// Orders items so that two are equal where their serialization is, with
// their parameters.
static int compareItems(const void *a, const void *b, const dictionary *found) {
	const item *x = (const item*)a, *y = (const item*)b;
	const parameter *xNext = found->parameters + x->parameters.first;
	const parameter *yNext = found->parameters + y->parameters.first;
	size_t i;
	int difference = compareValues(&x->value, &y->value);
	if (difference == 0) {
		difference = compareSizes(x->parameters.count, y->parameters.count);
	}
	for (i = 0; difference == 0 && i < x->parameters.count; i++) {
		difference = compareText(
			xNext[i].name,
			xNext[i].nameLength,
			yNext[i].name,
			yNext[i].nameLength);
		if (difference == 0) {
			difference = compareValues(&xNext[i].value, &yNext[i].value);
		}
	}
	return difference;
}

static int compareItemPositions(
	const void *a,
	const void *b,
	const dictionary *found) {
	(void)found;
	return comparePositions(
		((const item*)a)->value.text, ((const item*)b)->value.text);
}

// Whether a list of covered components has one identifier more than once,
// which section 2.1 of RFC 9421 does not allow.
static bool hasRepeatedIdentifier(dictionary *inputs, const range *components) {
	item *list = inputs->items + components->first;
	size_t i;
	bool repeated = false;
	if (components->count < 2) {
		return false;
	}
	sortElements(
		list, components->count, sizeof(item), compareItems, inputs);
	for (i = 1; i < components->count && repeated == false; i++) {
		repeated = compareItems(&list[i - 1], &list[i], inputs) == 0;
	}
	sortElements(
		list, components->count, sizeof(item), compareItemPositions, inputs);
	return repeated;
}

// The number of bytes in the serialized value (RFC 8941 section 4.1.3.1).
static uint64_t valueBytes(const value *measured) {
	switch (measured->type) {
	case VALUE_STRING:
		return (uint64_t)measured->length + 2;
	case VALUE_BYTES:
		return ((uint64_t)measured->length + base64Group - 1) /
			base64Group * base64Group + 2;
	case VALUE_BOOLEAN:
		return 2;
	default:
		return (uint64_t)measured->length + (measured->negative ? 1 : 0);
	}
}

// The number of bytes in the serialized parameters (RFC 8941 section 4.1.1.2),
// where one that is true is its name alone.
static uint64_t parametersBytes(
	const dictionary *found,
	const range *parameters) {
	const parameter *current;
	uint64_t length = 0;
	size_t i;
	for (i = 0; i < parameters->count; i++) {
		current = &found->parameters[parameters->first + i];
		length += 1 + (uint64_t)current->nameLength;
		if (current->value.type != VALUE_BOOLEAN ||
			*current->value.text != '1') {
			length += 1 + valueBytes(&current->value);
		}
	}
	return length;
}

static uint64_t itemBytes(const dictionary *found, const item *measured) {
	return valueBytes(&measured->value) +
		parametersBytes(found, &measured->parameters);
}

// The number of bytes in the serialized member value with its parameters,
// without its key.
static uint64_t memberBytes(const dictionary *found, const member *measured) {
	uint64_t length = parametersBytes(found, &measured->parameters);
	size_t i;
	if (measured->innerList == false) {
		return length + valueBytes(&measured->value);
	}
	// The parentheses, and a space between each two items.
	length += 2;
	for (i = 0; i < measured->items.count; i++) {
		length += (i > 0 ? 1 : 0) +
			itemBytes(found, &found->items[measured->items.first + i]);
	}
	return length;
}

static const member* findMember(
	const dictionary *found,
	const char *key,
	size_t keyLength) {
	size_t low = 0, high = found->membersCount, middle;
	int difference;
	while (low < high) {
		middle = low + (high - low) / 2;
		difference = compareText(
			found->members[middle].key,
			found->members[middle].keyLength,
			key,
			keyLength);
		if (difference == 0) {
			return &found->members[middle];
		}
		if (difference < 0) {
			low = middle + 1;
		}
		else {
			high = middle;
		}
	}
	return NULL;
}

// The first member written at or after the position, or NULL where there is
// none. The members are in order of key.
static const member* findMemberFrom(
	const dictionary *found,
	const char *position,
	bool (*matches)(const dictionary *found, const member *checked)) {
	const member *first = NULL, *current = found->members;
	size_t i;
	for (i = 0; i < found->membersCount; i++, current++) {
		if ((position == NULL ||
				comparePositions(current->position, position) >= 0) &&
			(first == NULL ||
				comparePositions(current->position, first->position) < 0) &&
			(matches == NULL || matches(found, current))) {
			first = current;
		}
	}
	return first;
}

// Whether the base64 of a data: URI can be read.
static bool isBase64(const char *text, size_t length) {
	size_t i, padding = 0;
	for (i = 0; i < length; i++) {
		if (text[i] == '=') {
			padding++;
		}
		else if (padding > 0 || (
			isAlpha(text[i]) == false &&
			isDigit(text[i]) == false &&
			text[i] != '+' &&
			text[i] != '/')) {
			return false;
		}
	}
	return length % base64Group == 0 && padding <= base64MaxPadding;
}

static bool isDataUri(const char *uri, size_t length) {
	return startsWithIgnoreCase(uri, length, "data:");
}

// Whether a data: URI states the key directory media type and holds data that
// can be read (RFC 2397).
static bool isInlineDirectory(const char *uri, size_t length) {
	static const char base64Marker[] = ";base64";
	const size_t markerLength = sizeof(base64Marker) - 1;
	const size_t mediaTypeLength = sizeof(directoryMediaType) - 1;
	const char *type = uri + sizeof("data:") - 1;
	const char *comma;
	size_t typeLength;
	length -= sizeof("data:") - 1;
	comma = length == 0 ? NULL : (const char*)memchr(type, ',', length);
	if (comma == NULL) {
		return false;
	}
	typeLength = (size_t)(comma - type);
	if (startsWithIgnoreCase(type, typeLength, directoryMediaType) == false ||
		(typeLength > mediaTypeLength && type[mediaTypeLength] != ';')) {
		return false;
	}
	return typeLength < mediaTypeLength + markerLength ||
		equalsIgnoreCase(
			comma - markerLength, markerLength, base64Marker) == false ||
		isBase64(comma + 1, length - typeLength - 1);
}

// Whether the text is a host name. RFC 3986 leaves which names a scheme takes
// open. A name here has labels of letters, digits, hyphens, and underscores,
// each starting with a letter or a digit as in RFC 1123 section 2.1 and with 63
// characters at most, and can end with a dot.
static bool isHostName(const char *text, size_t length) {
	static const size_t maxLabelLength = 63;
	size_t i, start = 0;
	if (length > 0 && text[length - 1] == '.') {
		length--;
	}
	for (i = 0; i <= length; i++) {
		if (i == length || text[i] == '.') {
			if (i == start || i - start > maxLabelLength) {
				return false;
			}
			start = i + 1;
		}
		else if (isAlpha(text[i]) == false &&
			isDigit(text[i]) == false &&
			(i == start || (text[i] != '-' && text[i] != '_'))) {
			return false;
		}
	}
	return true;
}

// Whether the text is a host with an optional port (RFC 3986 section 3.2).
static bool isHostAndPort(const char *text, size_t length) {
	static const uint32_t maxPort = 65535;
	const char *end = text + length, *port = text, *c;
	fiftyoneDegreesIpAddress address;
	uint32_t number = 0;
	if (length == 0) {
		return false;
	}
	if (*text == '[') {
		port = (const char*)memchr(text, ']', length);
		if (port == NULL ||
			fiftyoneDegreesIpAddressParse(text, ++port, &address) == false) {
			return false;
		}
	}
	else {
		while (port < end && *port != ':') {
			port++;
		}
		if (isHostName(text, (size_t)(port - text)) == false) {
			return false;
		}
	}
	if (port == end) {
		return true;
	}
	if (*port != ':') {
		return false;
	}
	for (c = port + 1; c < end; c++) {
		if (isDigit(*c) == false) {
			return false;
		}
		number = number * 10 + (uint32_t)(*c - '0');
		if (number > maxPort) {
			return false;
		}
	}
	return true;
}

static bool isHexDigit(char c) {
	return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

// Whether a part of a URI has only what RFC 3986 allows in it, being the
// characters every part can have, those given, and percent encodings (sections
// 2 and 3). A String's text has the escapes left in, and as a URI has neither
// a quote nor a backslash, text with an escape is refused.
static bool isUriPart(const char *text, size_t length, const char *others) {
	size_t i;
	for (i = 0; i < length; i++) {
		if (text[i] == '%') {
			if (length - i < 3 ||
				isHexDigit(text[i + 1]) == false ||
				isHexDigit(text[i + 2]) == false) {
				return false;
			}
			i += 2;
		}
		else if (isAlpha(text[i]) == false &&
			isDigit(text[i]) == false && (
				text[i] == '\0' || (
				strchr("-._~!$&'()*+,;=", text[i]) == NULL &&
				strchr(others, text[i]) == NULL))) {
			return false;
		}
	}
	return true;
}

// Whether what follows the host is a path, a query, and a fragment, each of
// which can be missing.
static bool isUriRest(const char *text, size_t length) {
	static const char others[] = ":@/?";
	const char *fragment = length == 0 ?
		NULL : (const char*)memchr(text, '#', length);
	const size_t before =
		fragment == NULL ? length : (size_t)(fragment - text);
	return isUriPart(text, before, others) && (fragment == NULL ||
		isUriPart(fragment + 1, length - before - 1, others));
}

// Whether a String is a URI that a Signature-Agent member of the type can
// hold. A directory is a bare origin, with at most the path "/", or a key set
// in a data: URI. The other types are any https address.
static bool isAgentUri(const char *uri, size_t length, bool directory) {
	static const char https[] = "https://";
	const char *end = uri + length, *host, *hostEnd, *at;
	if (isDataUri(uri, length)) {
		return directory && isInlineDirectory(uri, length);
	}
	if (startsWithIgnoreCase(uri, length, https) == false) {
		return false;
	}
	host = uri + sizeof(https) - 1;
	hostEnd = host;
	while (hostEnd < end &&
		*hostEnd != '/' && *hostEnd != '?' && *hostEnd != '#') {
		hostEnd++;
	}
	if (directory) {
		return isHostAndPort(host, (size_t)(hostEnd - host)) && (
			hostEnd == end || (hostEnd + 1 == end && *hostEnd == '/'));
	}
	// User information is no part of the host. Such an address is refused when
	// it is fetched, and none is fetched here.
	at = hostEnd;
	while (at > host && *(at - 1) != '@') {
		at--;
	}
	return isHostAndPort(at, (size_t)(hostEnd - at)) &&
		(at == host || isUriPart(host, (size_t)(at - host) - 1, ":")) &&
		isUriRest(hostEnd, (size_t)(end - hostEnd));
}

// Whether a Signature-Agent member can be read. It is a String holding a URI,
// with an optional type of directory, jwks_uri, or cimd.
static bool isAgent(const dictionary *agents, const member *agent) {
	const parameter *type;
	bool directory = true;
	if (agent->innerList || agent->value.type != VALUE_STRING) {
		return false;
	}
	type = findParameter(agents, &agent->parameters, "type");
	if (type != NULL) {
		if (type->value.type != VALUE_STRING &&
			type->value.type != VALUE_TOKEN) {
			return false;
		}
		directory = isText(&type->value, "directory");
		if (directory == false &&
			isText(&type->value, "jwks_uri") == false &&
			isText(&type->value, "cimd") == false) {
			return false;
		}
	}
	return isAgentUri(agent->value.text, agent->value.length, directory);
}

// Reads the older form of Signature-Agent, one String with no label. It is
// held as a member whose key is empty, which no dictionary has.
static bool readOlderAgent(
	const fiftyoneDegreesWebBotAuthField *header,
	dictionary *agents) {
	parser p;
	member agent;
	memset(&agent, 0, sizeof(agent));
	agent.key = header->text;
	agent.position = header->text;
	p.next = header->text;
	p.end = header->text + header->length;
	p.found = agents;
	return parseBareItem(&p, &agent.value) &&
		parseParameters(&p, &agent.parameters) &&
		atEnd(&p) &&
		addMember(agents, &agent);
}

// Reads the Signature-Agent header, where there is one. Answers false where it
// cannot be read or memory runs out.
static bool readAgents(
	evaluation *e,
	const fiftyoneDegreesWebBotAuthField *header,
	bool allowOlderForm) {
	const fiftyoneDegreesWebBotAuthField *trimmed =
		&e->request.signatureAgent;
	size_t i;
	if (header->text == NULL) {
		return true;
	}
	e->agentsOlderForm = trimmed->length > 0 && *trimmed->text == '"';
	if ((e->agentsOlderForm ?
		allowOlderForm && readOlderAgent(trimmed, &e->agents) :
		readDictionary(header->text, header->length, &e->agents)) == false) {
		return false;
	}
	for (i = 0; i < e->agents.membersCount; i++) {
		if (isAgent(&e->agents, &e->agents.members[i]) == false) {
			return false;
		}
	}
	return true;
}

// Whether each label is in both headers, with an Inner List in Signature-Input
// and a Byte Sequence in Signature. Both are in order of key.
static bool arePaired(
	const dictionary *inputs,
	const dictionary *signatures) {
	size_t i;
	if (inputs->membersCount == 0 ||
		inputs->membersCount != signatures->membersCount) {
		return false;
	}
	for (i = 0; i < inputs->membersCount; i++) {
		if (inputs->members[i].innerList == false ||
			isSignature(&signatures->members[i]) == false ||
			compareKeys(
				&inputs->members[i], &signatures->members[i]) != 0) {
			return false;
		}
	}
	return true;
}

// The dictionary a header is, read the first time a component names a member
// of a header that is not one of the three signature headers. NULL where it is
// not a dictionary.
static const dictionary* getHeaderDictionary(
	const fiftyoneDegreesWebBotAuthField *header,
	dictionary *found) {
	if (found->state == DICTIONARY_NOT_READ && header->text != NULL) {
		readDictionary(header->text, header->length, found);
	}
	return found->state == DICTIONARY_READ ? found : NULL;
}

// Whether every byte of a value is in ASCII, as the signature base is (RFC 9421
// section 2.5). An absent value has none that is not.
static bool isAscii(const fiftyoneDegreesWebBotAuthField *field) {
	size_t i;
	for (i = 0; i < field->length; i++) {
		if ((unsigned char)field->text[i] > 0x7f) {
			return false;
		}
	}
	return true;
}

// The number of bytes in the @authority component (RFC 9421 section 2.2.3),
// being the host without the port where that is the scheme's default. An http or
// https URI has a host that is not empty (RFC 9110 section 4.2), so a value that
// starts with the colon of the port gives no authority.
static bool authorityBytes(const evaluation *e, uint64_t *length) {
	const fiftyoneDegreesWebBotAuthField *host = &e->request.host;
	const char *defaultPort = e->request.protocol.text != NULL &&
		equalsIgnoreCase(
			e->request.protocol.text, e->request.protocol.length, "http") ?
		":80" : ":443";
	size_t port = 0, i;
	if (host->text == NULL || host->length == 0 || host->text[0] == ':' ||
		isAscii(host) == false) {
		return false;
	}
	// An IPv6 address is in brackets, and has a colon of its own.
	for (i = 0; i < host->length; i++) {
		if (host->text[i] == ']') {
			port = i;
		}
	}
	while (port < host->length && host->text[port] != ':') {
		port++;
	}
	*length = equalsIgnoreCase(
		host->text + port, host->length - port, defaultPort) ?
		port : host->length;
	return true;
}

// The number of bytes in a component whose name starts with @ (RFC 9421
// section 2.2). Answers false where the request does not hold what it is made
// from, or holds it with a byte that is not in ASCII.
static bool derivedBytes(
	const evaluation *e,
	const value *name,
	uint64_t *length) {
	const fiftyoneDegreesWebBotAuthRequest *request = &e->request;
	// An empty path is a single slash.
	const uint64_t pathBytes =
		request->path.length == 0 ? 1 : (uint64_t)request->path.length;
	if (isText(name, "@authority")) {
		return authorityBytes(e, length);
	}
	if (isText(name, "@scheme")) {
		*length = request->protocol.length;
		return request->protocol.text != NULL && isAscii(&request->protocol);
	}
	if (isText(name, "@method")) {
		*length = request->method.length;
		return request->method.text != NULL && request->method.length > 0 &&
			isAscii(&request->method);
	}
	if (isText(name, "@path")) {
		*length = pathBytes;
		return request->path.text != NULL && isAscii(&request->path);
	}
	if (isText(name, "@query")) {
		*length = 1 + (uint64_t)request->query.length;
		return request->query.text != NULL && isAscii(&request->query);
	}
	if (isText(name, "@target-uri")) {
		if (request->protocol.text == NULL ||
			request->path.text == NULL ||
			request->query.text == NULL ||
			isAscii(&request->protocol) == false ||
			isAscii(&request->path) == false ||
			isAscii(&request->query) == false ||
			authorityBytes(e, length) == false) {
			return false;
		}
		*length += request->protocol.length + sizeof("://") - 1 + pathBytes +
			(request->query.length == 0 ?
				0 : 1 + (uint64_t)request->query.length);
		return true;
	}
	return false;
}

// The number of bytes in the value of a covered component. Answers false where
// it cannot be rebuilt from the request.
static bool componentBytes(
	evaluation *e,
	const item *component,
	uint64_t *length) {
	const range *parameters = &component->parameters;
	const value *name = &component->value;
	const fiftyoneDegreesWebBotAuthField *header;
	const dictionary *found;
	const parameter *key;
	const member *named;
	if (name->type != VALUE_STRING ||
		// A part of a related request, which only a response has.
		findParameter(&e->inputs, parameters, "req") != NULL) {
		return false;
	}
	// These ask for a value to be written another way, or to be read from the
	// trailers, whatever the component is.
	if (findParameter(&e->inputs, parameters, "sf") != NULL ||
		findParameter(&e->inputs, parameters, "bs") != NULL ||
		findParameter(&e->inputs, parameters, "tr") != NULL) {
		return false;
	}
	if (name->length > 0 && *name->text == '@') {
		return derivedBytes(e, name, length);
	}
	key = findParameter(&e->inputs, parameters, "key");
	if (equalsIgnoreCase(name->text, name->length, "signature")) {
		header = &e->request.signature;
		found = &e->signatures;
	}
	else if (equalsIgnoreCase(name->text, name->length, "signature-input")) {
		header = &e->request.signatureInput;
		found = &e->inputs;
	}
	else if (equalsIgnoreCase(name->text, name->length, "signature-agent")) {
		header = &e->request.signatureAgent;
		found = e->agentsOlderForm ? NULL : &e->agents;
	}
	else if (equalsIgnoreCase(name->text, name->length, "host")) {
		header = &e->request.host;
		found = key == NULL ? NULL : getHeaderDictionary(header, &e->host);
	}
	else if (equalsIgnoreCase(name->text, name->length, "protocol")) {
		header = &e->request.protocol;
		found = key == NULL ? NULL : getHeaderDictionary(header, &e->protocol);
	}
	else {
		return false;
	}
	if (header->text == NULL) {
		return false;
	}
	if (key == NULL) {
		*length = header->length;
		return isAscii(header);
	}
	// The key is a String that names a member (RFC 9421 section 2.1.2).
	if (key->value.type != VALUE_STRING || found == NULL) {
		return false;
	}
	named = findMember(found, key->value.text, key->value.length);
	if (named == NULL) {
		return false;
	}
	*length = memberBytes(found, named);
	return true;
}

// Whether the signature base can be built (RFC 9421 section 2.5), adding up
// its length and stopping where it passes the limit. Sets the reason and
// answers false where it cannot.
static bool checkBase(
	evaluation *e,
	const member *input,
	fiftyoneDegreesWebBotAuthReason *reason) {
	// The line with the signature parameters is the last, and has no newline.
	uint64_t length = sizeof("\"@signature-params\": ") - 1 +
		memberBytes(&e->inputs, input), valueLength;
	const item *component;
	size_t i;
	for (i = 0; i < input->items.count; i++) {
		component = &e->inputs.items[input->items.first + i];
		if (componentBytes(e, component, &valueLength) == false) {
			*reason = FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_COMPONENT_UNAVAILABLE;
			return false;
		}
		// The identifier, a colon and a space, the value, and a newline.
		length += itemBytes(&e->inputs, component) + 2 + valueLength + 1;
		if (length > FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_SIGNATURE_BASE_BYTES) {
			*reason = FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_BASE_TOO_LARGE;
			return false;
		}
	}
	return true;
}

// The Signature-Agent member the signature covers, or NULL where it covers
// none, or where which one is in doubt.
static const member* findAgent(const evaluation *e, const member *input) {
	const item *component = e->inputs.items + input->items.first;
	const parameter *key;
	size_t i;
	for (i = 0; i < input->items.count; i++, component++) {
		if (isString(&component->value, "signature-agent") == false) {
			continue;
		}
		key = findParameter(&e->inputs, &component->parameters, "key");
		if (key == NULL) {
			return e->agents.membersCount == 1 ? e->agents.members : NULL;
		}
		return key->value.type != VALUE_STRING ? NULL : findMember(
			&e->agents, key->value.text, key->value.length);
	}
	return NULL;
}

// Whether the signature covers a part of the request that says which site it
// was sent to.
static bool isBound(const evaluation *e, const member *input) {
	const item *component = e->inputs.items + input->items.first;
	size_t i;
	for (i = 0; i < input->items.count; i++, component++) {
		if (isString(&component->value, "@authority") ||
			isString(&component->value, "@target-uri")) {
			return true;
		}
	}
	return false;
}

static void setString(
	fiftyoneDegreesWebBotAuthString *target,
	const value *source) {
	if (source->length > 0) {
		target->text = source->text;
		target->length = source->length;
		target->noValue = FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NONE;
	}
}

// Sets a property from a parameter that is a String. One of another type is
// read as absent (RFC 9421 section 2.3).
static void setStringParameter(
	const evaluation *e,
	const member *input,
	const char *name,
	fiftyoneDegreesWebBotAuthString *target) {
	const parameter *found =
		findParameter(&e->inputs, &input->parameters, name);
	if (found != NULL && found->value.type == VALUE_STRING) {
		setString(target, &found->value);
	}
}

// Sets a property from a parameter that is an Integer, being a time in seconds
// since the start of 1970. Answers false where the time is out of range.
static bool setTimeParameter(
	const evaluation *e,
	const member *input,
	const char *name,
	fiftyoneDegreesWebBotAuthTime *target) {
	const parameter *found =
		findParameter(&e->inputs, &input->parameters, name);
	int64_t seconds = 0;
	size_t i;
	if (found == NULL || found->value.type != VALUE_INTEGER) {
		return true;
	}
	// An Integer has 15 digits at most.
	for (i = 0; i < found->value.length; i++) {
		seconds = seconds * 10 + (found->value.text[i] - '0');
	}
	if (found->value.negative) {
		seconds = -seconds;
	}
	if (seconds < FIFTYONE_DEGREES_WEB_BOT_AUTH_MIN_TIME_SECONDS ||
		seconds > FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_TIME_SECONDS) {
		return false;
	}
	target->seconds = seconds;
	target->noValue = FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NONE;
	return true;
}

static void setNoValue(
	fiftyoneDegreesWebBotAuthNoValue *current,
	fiftyoneDegreesWebBotAuthNoValue noValue) {
	if (*current != FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NONE) {
		*current = noValue;
	}
}

// Sets the outcome, and why each property still without a value has none.
static void finish(
	fiftyoneDegreesWebBotAuthResult *result,
	fiftyoneDegreesWebBotAuthReason reason,
	fiftyoneDegreesWebBotAuthNoValue noValue) {
	result->reason = reason;
	result->status = reasons[reason].status;
	setNoValue(&result->agent.noValue, noValue);
	setNoValue(&result->keyId.noValue, noValue);
	setNoValue(&result->algorithm.noValue, noValue);
	setNoValue(&result->nonce.noValue, noValue);
	setNoValue(&result->created.noValue, noValue);
	setNoValue(&result->expires.noValue, noValue);
}

// Checks one signature, in the order the specification's process has.
static void evaluateSignature(
	evaluation *e,
	const member *input,
	fiftyoneDegreesWebBotAuthResult *result) {
	const member *agent;
	fiftyoneDegreesWebBotAuthReason reason;

	setStringParameter(e, input, "keyid", &result->keyId);
	setStringParameter(e, input, "alg", &result->algorithm);
	setStringParameter(e, input, "nonce", &result->nonce);

	if (hasRepeatedIdentifier(&e->inputs, &input->items) ||
		setTimeParameter(e, input, "created", &result->created) == false ||
		setTimeParameter(e, input, "expires", &result->expires) == false) {
		finish(
			result,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_MALFORMED,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_MALFORMED);
		return;
	}
	if (result->created.noValue != FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NONE ||
		result->expires.noValue != FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NONE ||
		result->keyId.noValue != FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NONE) {
		finish(
			result,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_MISSING_PARAMETER,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NOT_CARRIED);
		return;
	}

	if (result->created.seconds - e->clockSkew > e->now) {
		finish(
			result,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_NOT_YET_VALID,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NOT_CARRIED);
		return;
	}
	if (result->expires.seconds + e->clockSkew < e->now || (
		e->maxLifetime > 0 &&
		result->expires.seconds - result->created.seconds >
			e->maxLifetime)) {
		finish(
			result,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_EXPIRED,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NOT_CARRIED);
		return;
	}

	agent = findAgent(e, input);
	if (agent == NULL) {
		finish(
			result,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_NO_AGENT,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NO_AGENT);
		return;
	}
	setString(&result->agent, &agent->value);
	if (isDataUri(agent->value.text, agent->value.length)) {
		finish(
			result,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_INLINE_DIRECTORY,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_INLINE_DIRECTORY);
		return;
	}

	if (isBound(e, input) == false) {
		finish(
			result,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_UNBOUND_SIGNATURE,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_UNBOUND_SIGNATURE);
		return;
	}
	if (checkBase(e, input, &reason) == false) {
		finish(result, reason, FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NOT_CARRIED);
		return;
	}
	finish(
		result,
		reasonHeadersPassed,
		FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NOT_CARRIED);
}

// Checks each signature with the Web Bot Auth tag, up to the limit. None can
// be verified here, so the first one's outcome is the request's.
static void evaluateSignatures(
	evaluation *e,
	fiftyoneDegreesWebBotAuthResult *result) {
	fiftyoneDegreesWebBotAuthResult current;
	const fiftyoneDegreesWebBotAuthString agent = result->agent;
	const char *position = NULL;
	const member *input;
	while (result->checkedCount < FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_SIGNATURES_CHECKED &&
		(input = findMemberFrom(&e->inputs, position, isTagged)) != NULL) {
		if (result->checkedCount == 0) {
			evaluateSignature(e, input, result);
			result->checkedReasons[0] = result->reason;
		}
		else {
			current = noSignatureResult;
			current.agent = agent;
			evaluateSignature(e, input, &current);
			result->checkedReasons[result->checkedCount] = current.reason;
		}
		result->checkedCount++;
		position = input->position + 1;
	}
	if (result->checkedCount == 0) {
		finish(
			result,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_TAG_MISMATCH,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_TAG_MISMATCH);
	}
}

static bool isOutOfMemory(const evaluation *e) {
	return e->signatures.state == DICTIONARY_NO_MEMORY ||
		e->inputs.state == DICTIONARY_NO_MEMORY ||
		e->agents.state == DICTIONARY_NO_MEMORY ||
		e->host.state == DICTIONARY_NO_MEMORY ||
		e->protocol.state == DICTIONARY_NO_MEMORY;
}

// The nearest period that the options can hold.
static int64_t limitPeriod(int64_t seconds) {
	return seconds < 0 ? 0 : (
		seconds > FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_PERIOD_SECONDS ?
		FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_PERIOD_SECONDS : seconds);
}

bool fiftyoneDegreesWebBotAuthOptionsCheck(
	const fiftyoneDegreesWebBotAuthOptions *options) {
	return limitPeriod(options->clockSkewSeconds) ==
			options->clockSkewSeconds &&
		limitPeriod(options->maxLifetimeSeconds) ==
			options->maxLifetimeSeconds;
}

void fiftyoneDegreesWebBotAuthEvaluate(
	const fiftyoneDegreesWebBotAuthRequest *request,
	const fiftyoneDegreesWebBotAuthOptions *options,
	int64_t now,
	fiftyoneDegreesWebBotAuthResult *result,
	fiftyoneDegreesException *exception) {
	(void)exception; // Not used when exceptions are disabled.
	storage signatureStorage, inputStorage, agentStorage;
	const member *agent;
	evaluation e;
	bool carries;

	*result = noSignatureResult;
	// Nearly every request carries neither header.
	if (request->signature.text == NULL &&
		request->signatureInput.text == NULL) {
		return;
	}
	if (request->signature.text == NULL ||
		request->signatureInput.text == NULL) {
		finish(
			result,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_MALFORMED,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_MALFORMED);
		return;
	}
	if (options == NULL) {
		options = &fiftyoneDegreesWebBotAuthDefaultOptions;
	}

	e.request.signature = trim(request->signature);
	e.request.signatureInput = trim(request->signatureInput);
	e.request.signatureAgent = trim(request->signatureAgent);
	e.request.host = trim(request->host);
	e.request.protocol = trim(request->protocol);
	e.request.method = request->method;
	e.request.path = request->path;
	e.request.query = request->query;
	e.now = now;
	e.clockSkew = limitPeriod(options->clockSkewSeconds);
	e.maxLifetime = limitPeriod(options->maxLifetimeSeconds);
	e.agentsOlderForm = false;
	initDictionary(&e.signatures, &signatureStorage);
	initDictionary(&e.inputs, &inputStorage);
	initDictionary(&e.agents, &agentStorage);
	initDictionary(&e.host, NULL);
	initDictionary(&e.protocol, NULL);

	if (readDictionary(
			request->signatureInput.text,
			request->signatureInput.length,
			&e.inputs) &&
		readDictionary(
			request->signature.text,
			request->signature.length,
			&e.signatures)) {
		result->carriesSignature = anyTaggedSigned(&e.inputs, &e.signatures);
		if (arePaired(&e.inputs, &e.signatures) &&
			readAgents(
				&e,
				&request->signatureAgent,
				options->allowOlderSignatureAgent)) {
			agent = findMemberFrom(&e.agents, NULL, NULL);
			if (agent != NULL) {
				setString(&result->agent, &agent->value);
			}
			evaluateSignatures(&e, result);
		}
	}
	if (result->reason == FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_NO_SIGNATURE) {
		finish(
			result,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_MALFORMED,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_MALFORMED);
	}
	if (isOutOfMemory(&e)) {
		EXCEPTION_SET(FIFTYONE_DEGREES_STATUS_INSUFFICIENT_MEMORY);
		carries = result->carriesSignature;
		*result = noSignatureResult;
		result->carriesSignature = carries;
		finish(
			result,
			reasonHeadersPassed,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NOT_CARRIED);
	}
	freeDictionary(&e.signatures);
	freeDictionary(&e.inputs);
	freeDictionary(&e.agents);
	freeDictionary(&e.host);
	freeDictionary(&e.protocol);
}

const char* fiftyoneDegreesWebBotAuthStatusGetText(
	fiftyoneDegreesWebBotAuthStatus status) {
	const int index = (int)status;
	return index >= 0 && index < (int)FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_COUNT ?
		statusText[index] : NULL;
}

const char* fiftyoneDegreesWebBotAuthReasonGetText(
	fiftyoneDegreesWebBotAuthReason reason) {
	const int index = (int)reason;
	return index >= 0 && index < (int)FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_COUNT ?
		reasons[index].text : NULL;
}

fiftyoneDegreesWebBotAuthStatus fiftyoneDegreesWebBotAuthReasonGetStatus(
	fiftyoneDegreesWebBotAuthReason reason) {
	const int index = (int)reason;
	return index >= 0 && index < (int)FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_COUNT ?
		reasons[index].status : FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_COUNT;
}

const char* fiftyoneDegreesWebBotAuthNoValueGetMessage(
	fiftyoneDegreesWebBotAuthNoValue noValue) {
	const int index = (int)noValue;
	return index >= 0 && index < (int)FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_COUNT ?
		noValueMessages[index] : NULL;
}

const char* fiftyoneDegreesWebBotAuthGetPropertyName(
	fiftyoneDegreesWebBotAuthProperty property) {
	const int index = (int)property;
	return index >= 0 && index < (int)FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_COUNT ?
		propertyNames[index] : NULL;
}

fiftyoneDegreesWebBotAuthProperty fiftyoneDegreesWebBotAuthGetPropertyFromName(
	const char *name) {
	int i;
	for (i = 0; i < (int)FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_COUNT; i++) {
		if (StringCompare(name, propertyNames[i]) == 0) {
			return (fiftyoneDegreesWebBotAuthProperty)i;
		}
	}
	return FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_UNKNOWN;
}

const char* fiftyoneDegreesWebBotAuthGetEvidenceKey(uint32_t index) {
	return index < FIFTYONE_DEGREES_WEB_BOT_AUTH_EVIDENCE_KEYS_COUNT ?
		evidenceKeys[index] : NULL;
}

// Text being copied to a buffer that may not hold all of it.
typedef struct output_t {
	char *buffer;
	size_t length;
	size_t written;
} output;

static void writeCharacter(output *o, char c) {
	// One byte is kept for the NUL.
	if (o->length > 0 && o->written < o->length - 1) {
		o->buffer[o->written] = c;
	}
	o->written++;
}

static void appendText(output *o, const char *text) {
	while (*text != '\0') {
		writeCharacter(o, *text++);
	}
}

// Writes a String without the backslash before a quote or a backslash.
static void writeString(
	output *o,
	const fiftyoneDegreesWebBotAuthString *source) {
	size_t i;
	for (i = 0; i < source->length; i++) {
		if (source->text[i] == '\\' && i + 1 < source->length) {
			i++;
		}
		writeCharacter(o, source->text[i]);
	}
}

static void writeNumber(output *o, int64_t number, int64_t largestDigit) {
	for (; largestDigit > 0; largestDigit /= 10) {
		writeCharacter(o, (char)('0' + number / largestDigit % 10));
	}
}

// Writes a time as an ISO 8601 date, time, and offset, in the Gregorian
// calendar for every year.
static void writeTime(output *o, int64_t seconds) {
	// Counts from 1 March of year 0, so a leap day is the last of its year.
	static const int64_t daysToYear1970 = 719468;
	static const int64_t daysIn400Years = 146097;
	const int64_t fromYear1 =
		seconds - FIFTYONE_DEGREES_WEB_BOT_AUTH_MIN_TIME_SECONDS;
	const int64_t secondOfDay = fromYear1 % secondsInDay;
	const int64_t days = fromYear1 / secondsInDay + daysToYear1970 +
		FIFTYONE_DEGREES_WEB_BOT_AUTH_MIN_TIME_SECONDS / secondsInDay;
	const int64_t era = days / daysIn400Years;
	const int64_t dayOfEra = days % daysIn400Years;
	const int64_t yearOfEra = (dayOfEra - dayOfEra / 1460 +
		dayOfEra / 36524 - dayOfEra / 146096) / 365;
	const int64_t dayOfYear = dayOfEra -
		(365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
	const int64_t monthFromMarch = (5 * dayOfYear + 2) / 153;
	const int64_t day = dayOfYear - (153 * monthFromMarch + 2) / 5 + 1;
	const int64_t month =
		monthFromMarch < 10 ? monthFromMarch + 3 : monthFromMarch - 9;
	const int64_t year = yearOfEra + era * 400 + (month <= 2 ? 1 : 0);
	writeNumber(o, year, 1000);
	writeCharacter(o, '-');
	writeNumber(o, month, 10);
	writeCharacter(o, '-');
	writeNumber(o, day, 10);
	writeCharacter(o, 'T');
	writeNumber(o, secondOfDay / 3600, 10);
	writeCharacter(o, ':');
	writeNumber(o, secondOfDay / 60 % 60, 10);
	writeCharacter(o, ':');
	writeNumber(o, secondOfDay % 60, 10);
	appendText(o, "+00:00");
}

fiftyoneDegreesWebBotAuthNoValue fiftyoneDegreesWebBotAuthGetNoValue(
	const fiftyoneDegreesWebBotAuthResult *result,
	fiftyoneDegreesWebBotAuthProperty property) {
	switch (property) {
	case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_STATUS:
	case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_REASON:
		return FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NONE;
	case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_AGENT:
		return result->agent.noValue;
	case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_KEY_ID:
		return result->keyId.noValue;
	case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_ALGORITHM:
		return result->algorithm.noValue;
	case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_CREATED:
		return result->created.noValue;
	case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_EXPIRES:
		return result->expires.noValue;
	case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_NONCE:
		return result->nonce.noValue;
	case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_PURPOSE:
		return FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_DIRECTORY_NOT_READ;
	case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_NAME:
	case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_PRODUCT_TOKEN:
	case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_CARD_URL:
		return FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NO_CARD;
	default:
		return FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_COUNT;
	}
}

size_t fiftyoneDegreesWebBotAuthGetValueString(
	const fiftyoneDegreesWebBotAuthResult *result,
	fiftyoneDegreesWebBotAuthProperty property,
	char *buffer,
	size_t length,
	bool *hasValue) {
	output o = { buffer, length, 0 };
	const fiftyoneDegreesWebBotAuthNoValue noValue =
		fiftyoneDegreesWebBotAuthGetNoValue(result, property);
	const char *message =
		fiftyoneDegreesWebBotAuthNoValueGetMessage(noValue);
	*hasValue = noValue == FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NONE;
	if (message != NULL) {
		appendText(&o, message);
	}
	else if (*hasValue) {
		switch (property) {
		case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_STATUS:
			appendText(&o, statusText[result->status]);
			break;
		case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_REASON:
			appendText(&o, reasons[result->reason].text);
			break;
		case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_AGENT:
			writeString(&o, &result->agent);
			break;
		case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_KEY_ID:
			writeString(&o, &result->keyId);
			break;
		case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_ALGORITHM:
			writeString(&o, &result->algorithm);
			break;
		case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_CREATED:
			writeTime(&o, result->created.seconds);
			break;
		case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_EXPIRES:
			writeTime(&o, result->expires.seconds);
			break;
		case FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_NONCE:
			writeString(&o, &result->nonce);
			break;
		default:
			break;
		}
	}
	if (length > 0) {
		buffer[o.written < length ? o.written : length - 1] = '\0';
	}
	return o.written;
}

size_t fiftyoneDegreesWebBotAuthGetValueStringByName(
	const fiftyoneDegreesWebBotAuthResult *result,
	const char *name,
	char *buffer,
	size_t length,
	bool *hasValue) {
	return fiftyoneDegreesWebBotAuthGetValueString(
		result,
		fiftyoneDegreesWebBotAuthGetPropertyFromName(name),
		buffer,
		length,
		hasValue);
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
