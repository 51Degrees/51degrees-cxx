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

#include "EvidenceBase.hpp"

#include "fiftyone.h"

using namespace FiftyoneDegrees::Common;

/** The most items that are compared one by one to find a key. */
static const size_t mostToCompare = 32;

/** The character in lower case if it is one of the letters A to Z. */
static char toLower(char character) {
	return character >= 'A' && character <= 'Z' ?
		(char)(character + ('a' - 'A')) :
		character;
}

static string toLower(const string &key) {
	string lower(key);
	for (char &character : lower) {
		character = toLower(character);
	}
	return lower;
}

static bool isSameKey(const string &a, const string &b) {
	if (a.size() != b.size()) {
		return false;
	}
	// The ends are compared first, as most keys start with the same prefix.
	for (size_t i = a.size(); i > 0; i--) {
		if (toLower(a[i - 1]) != toLower(b[i - 1])) {
			return false;
		}
	}
	return true;
}

EvidenceBase::EvidenceBase() {
	evidence = NULL;
}

EvidenceBase::EvidenceBase(const EvidenceBase &other)
	: map<string, string>(other) {
	evidence = NULL;
}

EvidenceBase& EvidenceBase::operator=(const EvidenceBase &other) {
	if (this != &other) {
		clear();
		map<string, string>::operator=(other);
	}
	return *this;
}

EvidenceBase::~EvidenceBase() {
	if (evidence != NULL) {
		EvidenceFree(evidence);
		evidence = NULL;
	}
}

fiftyoneDegreesEvidenceKeyValuePairArray* EvidenceBase::get() {
	if (evidence != NULL) {
		EvidenceFree(evidence);
		evidence = NULL;
	}
	evidence = EvidenceCreate((uint32_t)size());
	if (evidence != NULL) {
		for (map<string, string>::const_iterator iterator = begin();
			iterator != end();
			iterator++) {
			EvidencePrefixMap* map =
				EvidenceMapPrefix(iterator->first.c_str());
			if (map != NULL && isRelevant(map->prefixEnum)) {
				EvidenceAddString(
					evidence,
					map->prefixEnum,
					iterator->first.c_str() + map->prefixLength,
					iterator->second.c_str());
			}
		}
	}
	return evidence;
}

bool EvidenceBase::isRelevant(
	fiftyoneDegreesEvidencePrefix prefix) {
	// The base class treats every prefix as relevant.
	(void)prefix;
	return true;
}

void EvidenceBase::clear() {
	map<string, string>::clear();
	forgetKeys();
	EvidenceFree(evidence);
	evidence = NULL;
}

void EvidenceBase::erase(iterator position) {
	map<string, string>::erase(position);
	forgetKeys();
	EvidenceFree(evidence);
	evidence = NULL;
}

void EvidenceBase::erase(iterator first, iterator last) {
	map<string, string>::erase(first, last);
	forgetKeys();
	EvidenceFree(evidence);
	evidence = NULL;
}

EvidenceBase::const_iterator EvidenceBase::find(const string &key) const {
	const const_iterator exact = map<string, string>::find(key);
	if (exact != end()) {
		return exact;
	}
	if (size() <= mostToCompare) {
		// Items added from here on are not listed.
		if (heldCount > 0) {
			forgetKeys();
		}
		const_iterator item = begin();
		while (item != end() && isSameKey(item->first, key) == false) {
			++item;
		}
		return item;
	}

	// Items can also be added and removed with the map's own methods, so the
	// keys are listed again when the number of items isn't the one expected.
	if (heldCount != size()) {
		heldKeys.clear();
		for (const value_type &item : *this) {
			heldKeys.emplace(toLower(item.first), item.first);
		}
		heldCount = size();
	}
	const map<string, string>::const_iterator held =
		heldKeys.find(toLower(key));
	return held == heldKeys.end() ?
		end() :
		map<string, string>::find(held->second);
}

EvidenceBase::iterator EvidenceBase::find(const string &key) {
	const const_iterator held =
		static_cast<const EvidenceBase*>(this)->find(key);
	// Removing nothing gives the same position to change the item at.
	return map<string, string>::erase(held, held);
}

std::pair<EvidenceBase::iterator, bool> EvidenceBase::insert(
	const value_type &item) {
	const iterator held = find(item.first);
	if (held != end()) {
		return std::pair<iterator, bool>(held, false);
	}
	const std::pair<iterator, bool> added = map<string, string>::insert(item);
	listKey(item.first);
	return added;
}

void EvidenceBase::listKey(const string &key) {
	if (heldCount > 0 && heldCount == size() - 1) {
		heldKeys[toLower(key)] = key;
		heldCount = size();
	}
}

string& EvidenceBase::operator[](const string &key) {
	const iterator held = find(key);
	if (held != end()) {
		return held->second;
	}
	string &value = map<string, string>::operator[](key);
	listKey(key);
	return value;
}

EvidenceBase::size_type EvidenceBase::count(const string &key) const {
	return find(key) == end() ? 0 : 1;
}

string& EvidenceBase::at(const string &key) {
	const iterator held = find(key);
	return held == end() ? map<string, string>::at(key) : held->second;
}

const string& EvidenceBase::at(const string &key) const {
	const const_iterator held = find(key);
	return held == end() ? map<string, string>::at(key) : held->second;
}
