/* *********************************************************************
 * This Original Work is copyright of 51 Degrees Mobile Experts Limited.
 * Copyright 2027 51 Degrees Mobile Experts Limited, Davidson House,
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
 
#include "pch.h"
#include "EvidenceTests.hpp"
#include "memory.h"
#include "../../src/common/EvidenceBase.hpp"
#include "../../src/common/fiftyone.h"
#include <climits>
#if defined(__has_include) && __has_include(<string_view>)
#include <string_view>
#endif

using namespace FiftyoneDegrees::Common;

void assertStringHeaderAdded(
	fiftyoneDegreesEvidenceKeyValuePair *pair,
	const char *expectedField,
	const char *expectedValue) {
	EXPECT_EQ((int)pair->prefix, (int)FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING) <<
		L"Expected 'header' prefix.";
	EXPECT_STREQ(pair->item.key, expectedField) <<
		L"Expected name '" << expectedField << "' not '" << pair->item.key << "'";
	EXPECT_TRUE(strcmp((const char*)pair->item.value, expectedValue) == 0) <<
		L"Expected value '" << expectedValue << "' not '" << pair->item.value << "'";
}

TEST_F(Evidence, Get_PrefixString) {
	struct {
		fiftyoneDegreesEvidencePrefix prefix;
		const char* expected;
	} testData[4] = {
		{FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "header."},
		{FIFTYONE_DEGREES_EVIDENCE_SERVER, "server."},
		{FIFTYONE_DEGREES_EVIDENCE_QUERY, "query."},
		{FIFTYONE_DEGREES_EVIDENCE_COOKIE, "cookie."}
	};

	for (int i = 0; i < 4; i++) {
		const char* prefixStr = fiftyoneDegreesEvidencePrefixString(
			testData[i].prefix);
		EXPECT_TRUE(
			strcmp(
				testData[i].expected,
				prefixStr) == 0) <<
			L"Expected prefix string " << testData[i].expected << " "
			L"For prefix " << testData[i].prefix << " "
			L"But get " << prefixStr << ".";
	}
}

/*
 * Check that a single string can be added to evidence.
 */
TEST_F(Evidence, Add_SingleString) {
	CreateEvidence(1);
	fiftyoneDegreesEvidenceAddString(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		"some-header-name",
		"some-header-value");
	assertStringHeaderAdded(&evidence->items[0], "some-header-name", "some-header-value");
}

/*
 * Check that multiple strings can be added to evidence.
 */
TEST_F(Evidence, Add_MultipleStrings)
{
	CreateEvidence(2);
	fiftyoneDegreesEvidenceAddString(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		"some-header-name",
		"some-header-value");
	fiftyoneDegreesEvidenceAddString(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		"some-other-header-name",
		"some-header-value");
	assertStringHeaderAdded(&evidence->items[0], "some-header-name", "some-header-value");
	assertStringHeaderAdded(&evidence->items[1], "some-other-header-name", "some-header-value");
}

bool onMatchIterateString(void * /*state*/, fiftyoneDegreesEvidenceKeyValuePair *pair)
{
	if (strcmp((const char*)pair->item.key, "some-header-name") == 0) {
		EXPECT_TRUE(strcmp((const char*)pair->item.value, (const char*)pair->parsedValue) == 0) <<
			L"Expected parsed value to be '" << (const char*)pair->item.value << "' not '" <<
			(const char*)pair->parsedValue << "'";
	}
	return true;
}

/*
 *Check that the parsed version of a string evidence value will be the same string.
 */
TEST_F(Evidence, Iterate_String)
{
	CreateEvidence(1);
	fiftyoneDegreesEvidenceAddString(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		"some-header-name",
		"some-header-value");
	evidence->items[0].parsedValue = NULL;
	fiftyoneDegreesEvidenceIterate(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		NULL, 
		onMatchIterateString);
}


const char* parsedValue = "already-parsed";
bool onMatchIterateStringAlreadyParsed(void * /*state*/, fiftyoneDegreesEvidenceKeyValuePair *pair)
{
	EXPECT_TRUE(strcmp(parsedValue, (const char*)pair->parsedValue) == 0) <<
		L"Expected parsed value to be '" << parsedValue << "' not '" <<
		(const char*)pair->parsedValue << "'";
	return true;
}

/*
 * Check that an evidence value is not parsed again if it has already been parsed.
 */
TEST_F(Evidence, Iterate_String_AlreadyParsed) {
	CreateEvidence(1);
	const size_t parsedSize = sizeof(char) * (strlen(parsedValue) + 1);
	char* parsed = (char*)malloc(parsedSize);
	memcpy(parsed, parsedValue, parsedSize);
	fiftyoneDegreesEvidenceAddString(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		"some-header-name",
		"some-header-value");
	evidence->items[0].parsedValue = parsed;
	fiftyoneDegreesEvidenceIterate(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		NULL,
		onMatchIterateStringAlreadyParsed);
	free(parsed);
}

// This is mock implementation of the method so not all arguments are used
static bool countEvidence(
	void* state,
	fiftyoneDegreesEvidenceKeyValuePair* /*pair*/) {
	(*(int*)state)++;
	return true;
}

/*
 * Check that the iteration API only iterate through the main evidence list
 */
TEST_F(Evidence, Iterate_String_without_pseudo_evidence) {
	CreateEvidence(1);
	fiftyoneDegreesEvidenceAddString(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		"header1",
		"value1");

	int count = 0;
	fiftyoneDegreesEvidenceIterate(
		evidence,
		FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
		&count,
		countEvidence);

	EXPECT_EQ(1, count) <<
		"Number of evidence should be 1\n";
}

bool callback1(void* state, fiftyoneDegreesEvidenceKeyValuePair* pair) {
    std::vector<std::string> *results = (std::vector<std::string> *) state;
    results->push_back(pair->item.value);
    return true;
}

TEST_F(Evidence, MapPrefix) {
    auto map = fiftyoneDegreesEvidenceMapPrefix("server.param1");
    EXPECT_EQ(map->prefixEnum, FIFTYONE_DEGREES_EVIDENCE_SERVER);
    map = fiftyoneDegreesEvidenceMapPrefix("query.PARAM");
    EXPECT_EQ(map->prefixEnum, FIFTYONE_DEGREES_EVIDENCE_QUERY);
    map = fiftyoneDegreesEvidenceMapPrefix("cookie.some_value");
    EXPECT_EQ(map->prefixEnum, FIFTYONE_DEGREES_EVIDENCE_COOKIE);
    map = fiftyoneDegreesEvidenceMapPrefix("header.HTTP_STRING");
    EXPECT_EQ(map->prefixEnum, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING);
    map = fiftyoneDegreesEvidenceMapPrefix("header."); // a string without a param does not have a prefix NULL
    EXPECT_EQ(map, nullptr);
    map = fiftyoneDegreesEvidenceMapPrefix("nonsense");
    EXPECT_EQ(map, nullptr);
    map = fiftyoneDegreesEvidenceMapPrefix("HEADER."); // nor in another case
    EXPECT_EQ(map, nullptr);
}

// Evidence keys are case-insensitive, so a prefix is found whatever its case.
TEST_F(Evidence, MapPrefix_IgnoresCase) {
    const struct {
        const char *key;
        fiftyoneDegreesEvidencePrefix prefix;
    } keys[] = {
        { "HEADER.User-Agent", FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING },
        { "Header.user-agent", FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING },
        { "SERVER.client-ip", FIFTYONE_DEGREES_EVIDENCE_SERVER },
        { "Query.param", FIFTYONE_DEGREES_EVIDENCE_QUERY },
        { "COOKIE.name", FIFTYONE_DEGREES_EVIDENCE_COOKIE },
    };
    for (const auto &key : keys) {
        auto map = fiftyoneDegreesEvidenceMapPrefix(key.key);
        ASSERT_NE(nullptr, map) << key.key << " has no prefix";
        EXPECT_EQ(key.prefix, map->prefixEnum) << key.key;
    }
}

// Evidence given under a key whose prefix is not in lower case reaches the
// evidence the engines read, with the field as it was given.
TEST_F(Evidence, EvidenceBase_PrefixIgnoresCase) {
    EvidenceBase given;
    given["Header.User-Agent"] = "Mozilla/5.0";
    fiftyoneDegreesEvidenceKeyValuePairArray *pairs = given.get();
    ASSERT_NE(nullptr, pairs);
    ASSERT_EQ(1u, pairs->count) << "Header.User-Agent was dropped";
    EXPECT_EQ(FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
        pairs->items[0].prefix);
    EXPECT_STREQ("User-Agent", pairs->items[0].item.key);
}

// A copy has the evidence, and its own C structure, after the original has
// gone. Assigning replaces the evidence an instance had.
TEST_F(Evidence, EvidenceBase_CopyHasItsOwnEvidence) {
    EvidenceBase *original = new EvidenceBase();
    (*original)["header.User-Agent"] = "Mozilla/5.0";
    ASSERT_NE(nullptr, original->get());
    EvidenceBase copied(*original);
    EvidenceBase assigned;
    assigned["header.Other"] = "other";
    ASSERT_NE(nullptr, assigned.get());
    assigned = *original;
    delete original;
    for (EvidenceBase *given : { &copied, &assigned }) {
        fiftyoneDegreesEvidenceKeyValuePairArray *pairs = given->get();
        ASSERT_NE(nullptr, pairs);
        ASSERT_EQ(1u, pairs->count);
        assertStringHeaderAdded(
            &pairs->items[0],
            "User-Agent",
            "Mozilla/5.0");
    }
    const EvidenceBase &same = copied;
    copied = same;
    EXPECT_EQ(1u, copied.size());
}
                                                          
// A value set under a key already present, ignoring case, replaces the value
// held (evidence.md, "Adding Evidence values"). The C evidence has it once.
TEST_F(Evidence, EvidenceBase_SameKeyInAnotherCaseReplaces) {
    EvidenceBase given;
    given["header.user-agent"] = "first";
    given["Header.User-Agent"] = "second";
    given["query.user-agent"] = "other";
    EXPECT_EQ(given.size(), 2u);
    EXPECT_EQ(given.begin()->first, "header.user-agent");
    EXPECT_EQ(given["HEADER.USER-AGENT"], "second");

    const fiftyoneDegreesEvidenceKeyValuePairArray * const pairs = given.get();
    ASSERT_NE(nullptr, pairs);
    ASSERT_EQ(pairs->count, 2u);
    EXPECT_STREQ((const char*)pairs->items[0].item.value, "second");
    EXPECT_STREQ((const char*)pairs->items[1].item.value, "other");
}

// Every way of looking for a key ignores its case.
TEST_F(Evidence, EvidenceBase_KeysAreFoundInAnyCase) {
    EvidenceBase given;
    given["Cookie.Name"] = "value";
    const EvidenceBase &constant = given;
    ASSERT_EQ(given.count("cookie.name"), 1u);
    EXPECT_EQ(given.find("cookie.name")->second, "value");
    EXPECT_EQ(constant.find("COOKIE.NAME")->second, "value");
    EXPECT_EQ(constant.at("cookie.NAME"), "value");
    given.at("cookie.name") = "changed";
    EXPECT_EQ(constant.at("Cookie.Name"), "changed");
    EXPECT_EQ(constant.count("cookie.name"), 1u);
    EXPECT_EQ(constant.count("cookie.name2"), 0u);
    EXPECT_TRUE(constant.find("cookie.nam") == constant.end());
    EXPECT_THROW(given.at("cookie"), std::out_of_range);
    EXPECT_THROW(constant.at("cookie"), std::out_of_range);
    // Only the letters A to Z have another case.
    given["query.\xC3\x89@["] = "1";
    EXPECT_EQ(given.count("query.\xC3\xA9@["), 0u);
    EXPECT_EQ(given.count("query.\xC3\x89`{"), 0u);
}

// The ways of adding that keep a value already held still do.
TEST_F(Evidence, EvidenceBase_InsertKeepsTheValueHeld) {
    typedef std::pair<const std::string, std::string> EvidencePair;
    EvidenceBase given;
    EXPECT_TRUE(given.insert({"query.a", "1"}).second);
    const EvidencePair item("Query.A", "2");
    EXPECT_FALSE(given.insert(item).second);
    EXPECT_FALSE(given.insert({"QUERY.A", "3"}).second);
    EXPECT_FALSE(given.insert(std::make_pair("QUERY.a", "4")).second);
    EXPECT_FALSE(given.emplace("query.A", "5").second);
    EXPECT_EQ(given.insert(given.end(), item)->second, "1");
    const std::map<std::string, std::string> more = {
        {"QUERY.A", "6"}, {"query.b", "1"}, {"query.B", "2"} };
    given.insert(more.begin(), more.end());
    given.insert({ EvidencePair("query.B", "3"), EvidencePair("query.c", "1") });
    EXPECT_EQ(given.size(), 3u);
    EXPECT_EQ(given["query.a"], "1");
    // In the order of the map the items came from, capitals are first.
    EXPECT_EQ(given["query.b"], "2");
    EXPECT_FALSE(given.insert_or_assign("QUERY.C", "2").second);
    EXPECT_TRUE(given.insert_or_assign("query.d", "1").second);
    EXPECT_EQ(given["query.c"], "2");
    EXPECT_EQ(given.size(), 4u);
}

// Keys are still found after items are removed, or are added and removed with
// the map's own methods.
TEST_F(Evidence, EvidenceBase_KeysAreFoundAfterOtherChanges) {
    EvidenceBase given;
    given["query.a"] = "1";
    given["query.b"] = "1";
    ASSERT_TRUE(given.find("QUERY.A") != given.end());
    given.erase(given.find("QUERY.A"));
    EXPECT_EQ(given.count("query.a"), 0u);
    given["Query.A"] = "2";
    EXPECT_EQ(given.size(), 2u);
    EXPECT_EQ(given.find("query.a")->first, "Query.A");

    std::map<std::string, std::string> &own = given;
    own["query.c"] = "1";
    EXPECT_EQ(given.at("QUERY.C"), "1");
    own.erase("query.b");
    given["Query.B"] = "2";
    EXPECT_EQ(given.find("query.b")->first, "Query.B");

    given.clear();
    EXPECT_EQ(given.count("query.a"), 0u);
    given["QUERY.a"] = "3";
    EXPECT_EQ(given.size(), 1u);
    EXPECT_EQ(given.at("query.A"), "3");
}

// The same with more items than are compared one by one.
TEST_F(Evidence, EvidenceBase_ManyKeysAreFoundInAnyCase) {
    EvidenceBase given;
    for (int i = 0; i < 100; i++) {
        given["query.name" + std::to_string(i)] = "first";
        given["Query.Name" + std::to_string(i)] = std::to_string(i);
        ASSERT_EQ(given.size(), (size_t)i + 1);
    }
    for (int i = 0; i < 100; i++) {
        ASSERT_EQ(
            given.at("QUERY.NAME" + std::to_string(i)), std::to_string(i));
    }
    EXPECT_EQ(given.count("QUERY.NAME100"), 0u);

    // One is replaced by another with the map's own methods.
    std::map<std::string, std::string> &own = given;
    own.erase("query.name0");
    EXPECT_EQ(given.count("QUERY.NAME0"), 0u);
    own["query.other"] = "1";
    EXPECT_EQ(given.at("QUERY.OTHER"), "1");
    given.erase(given.find("Query.Other"));
    given["Query.Other"] = "2";
    EXPECT_EQ(given.find("query.other")->first, "Query.Other");

    const EvidenceBase copy = given;
    EXPECT_EQ(copy.at("QUERY.NAME99"), "99");
}

// The number of items goes over and under the number compared one by one.
TEST_F(Evidence, EvidenceBase_KeysAreFoundAsTheNumberChanges) {
    const int listed = 33;
    EvidenceBase given;
    for (int i = 0; i < listed; i++) {
        given["query.k" + std::to_string(i)] = "1";
    }
    EXPECT_EQ(given.count("query.absent"), 0u);
    given.erase(given.find("query.k0"));
    given["Query.New"] = "1";
    EXPECT_EQ(given.count("query.new"), 1u);
    given["query.new"] = "2";
    EXPECT_EQ(given.size(), (size_t)listed);

    // Other keys, as many as before, once all of them have been removed.
    for (const bool all : { true, false }) {
        EXPECT_EQ(given.count("query.absent"), 0u);
        if (all) {
            given.clear();
        }
        else {
            given.erase(given.begin(), given.end());
        }
        const std::string prefix = all ? "Query.All" : "Query.Range";
        std::map<std::string, std::string> &own = given;
        for (int i = 0; i < listed; i++) {
            own[prefix + std::to_string(i)] = "1";
        }
        EXPECT_EQ(given.count(all ? "query.all0" : "query.range0"), 1u);
    }

    // The map's own methods take it under the number and back.
    EXPECT_EQ(given.count("query.absent"), 0u);
    std::map<std::string, std::string> &own = given;
    own.erase("Query.Range0");
    EXPECT_EQ(given.count("query.range0"), 0u);
    own["Query.Range"] = "1";
    EXPECT_EQ(given.count("query.range"), 1u);
}

// Each form of insert and insert_or_assign that a std::map has builds, and
// ignores the case of the key.
TEST_F(Evidence, EvidenceBase_HasEachFormOfInsert) {
    typedef std::map<std::string, std::string> Map;
    EvidenceBase given;
    const std::string key("Query.A");
    const std::string value("2");
    given["query.a"] = "1";

    EXPECT_EQ(given.insert(given.end(), { "QUERY.A", "2" })->second, "1");
    EXPECT_EQ(given.insert(
        given.end(), std::make_pair("QUERY.A", "2"))->second, "1");
    EXPECT_EQ(given.insert(
        given.end(), Map::value_type("QUERY.A", "2"))->second, "1");
    EXPECT_TRUE(given.insert(
        given.end(), std::make_pair("query.b", "1"))->first == "query.b");

    EXPECT_FALSE(given.insert_or_assign(key, value).second);
    EXPECT_EQ(given["query.a"], "2");
    EXPECT_FALSE(given.insert_or_assign("QUERY.A", std::string("3")).second);
    EXPECT_EQ(given["query.a"], "3");
    EXPECT_EQ(given.insert_or_assign(given.end(), key, value)->second, "2");
    EXPECT_EQ(given.insert_or_assign(given.end(), "Query.C", "1")->first,
        "Query.C");
    EXPECT_EQ(given.size(), 3u);

#ifdef __cpp_lib_string_view
    const std::string_view view("4");
    EXPECT_FALSE(given.insert_or_assign("QUERY.A", view).second);
    EXPECT_EQ(given["query.a"], "4");
    typedef std::pair<std::string_view, std::string_view> Views;
    EXPECT_FALSE(given.insert(Views("QUERY.A", "5")).second);
    EXPECT_EQ(given.insert(given.end(), Views("QUERY.A", "5"))->second, "4");
    EXPECT_EQ(given.insert_or_assign(given.end(), key, view)->second, "4");
#endif

#ifdef __cpp_lib_node_extract
    Map other = { {"QUERY.A", "6"}, {"QUERY.D", "1"} };
    EvidenceBase::insert_return_type present =
        given.insert(other.extract("QUERY.A"));
    EXPECT_FALSE(present.inserted);
    EXPECT_EQ(present.position->second, "4");
    ASSERT_FALSE(present.node.empty());
    EXPECT_EQ(given.insert(given.end(), std::move(present.node))->first,
        "query.a");
    EXPECT_TRUE(given.insert(other.extract("QUERY.D")).inserted);
    EXPECT_EQ(given.count("query.d"), 1u);
    const EvidenceBase::insert_return_type none =
        given.insert(EvidenceBase::node_type());
    EXPECT_FALSE(none.inserted);
    EXPECT_TRUE(none.position == given.end());
    EvidenceBase::node_type kept = given.extract("query.b");
    given["QUERY.B"] = "2";
    EXPECT_EQ(given.insert(given.end(), std::move(kept))->second, "2");
    EXPECT_FALSE(kept.empty());
    EXPECT_EQ(given.size(), 4u);
#endif
}

// The methods the class says compare keys exactly do.
TEST_F(Evidence, EvidenceBase_OtherMethodsCompareExactly) {
    typedef std::map<std::string, std::string> Map;
    EvidenceBase given;
    given["query.a"] = "1";
    const Map &own = given;
    EXPECT_EQ(own.count("Query.A"), 0u);
    EXPECT_TRUE(own.find("Query.A") == own.end());
    EXPECT_TRUE(given.lower_bound("Query.A") == given.begin());
    EXPECT_TRUE(given.equal_range("Query.A").first ==
        given.equal_range("Query.A").second);
    given.emplace_hint(given.end(), "Query.A", "2");
    EXPECT_EQ(given.size(), 2u);
}

TEST_F(Evidence, IterateForHeaders_Order) {
    const char *headers[] = {
        (char *)"Material",
        (char *)"Size",
        (char *)"Color"
    };
    headersContainer.CreateHeaders(headers, 3, false);
    CreateEvidence(3);
    
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "Big");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "Green");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "Apple");
    
    std::vector<std::string> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, headersContainer.headerPointers, buffer, bufferSize, &results, callback1);
    EXPECT_FALSE(res);
    EXPECT_EQ(results[0], "Apple");
    EXPECT_EQ(results[1], "Big");
    EXPECT_EQ(results[2], "Green");
}

TEST_F(Evidence, IterateForHeaders_NoMatchingPrefix) {
    const char *headers[] = {
        (char *)"Material",
        (char *)"Size",
        (char *)"Color"
    };
    headersContainer.CreateHeaders(headers, 3, false);
    CreateEvidence(3);
    
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_QUERY, "Size", "Big");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "Green");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_QUERY, "Material", "Apple");
    
    std::vector<std::string> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, headersContainer.headerPointers, buffer, bufferSize, &results, callback1);
    EXPECT_FALSE(res);
    EXPECT_EQ(results[0], "Green"); // only Color is the header string
    EXPECT_EQ(results.size(), 1u);
}

TEST_F(Evidence, IterateForHeaders_PrefixPrecedence) {
    const char *headers[] = {
        (char *)"Material",
        (char *)"Size",
        (char *)"Color"
    };
    headersContainer.CreateHeaders(headers, 3, false);
    CreateEvidence(7);
    
    // at this level no prefix precedence is enforced -
    // the first evidence matching the prefix mask will be used
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "BigHeader");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_COOKIE, "Size", "BigCookie");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_QUERY, "Size", "BigQuery");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "Green");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_QUERY, "Material", "AppleQuery");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_COOKIE, "Material", "AppleCookie");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "AppleHeader");
    
    
    std::vector<std::string> results;
    uint32_t prefixMask = FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING | FIFTYONE_DEGREES_EVIDENCE_QUERY | FIFTYONE_DEGREES_EVIDENCE_COOKIE;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, prefixMask, headersContainer.headerPointers, buffer, bufferSize, &results, callback1);
    EXPECT_FALSE(res);
    EXPECT_EQ(results.size(), 3u);
    EXPECT_EQ(results[0], "AppleQuery"); // only Color is the header string
    EXPECT_EQ(results[1], "BigHeader"); // only Color is the header string
    EXPECT_EQ(results[2], "Green"); // only Color is the header string
}

TEST_F(Evidence, IterateForHeaders_MissingOneEvidence) {
    const char *headers[] = {
        (char *)"Material",
        (char *)"Size",
        (char *)"Color"
    };
    headersContainer.CreateHeaders(headers, 3, false);
    CreateEvidence(3);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "Green");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "Apple");
    
    
    std::vector<std::string> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, headersContainer.headerPointers, buffer, bufferSize, &results, callback1);
    EXPECT_FALSE(res);
    EXPECT_EQ(results[0], "Apple");
    EXPECT_EQ(results[1], "Green");
}

TEST_F(Evidence, IterateForHeaders_ConstructPseudoHeader) {
    const char *headers[] = {
        "Material",
        "Size\x1FTaste", //Taste is a missing evidence, this pseudoheader should not be constructed
        "Size\x1F""Color",
        "Size\x1F""Color\x1F""Material",
        
    };
    headersContainer.CreateHeaders(headers, 4, false);
    CreateEvidence(3);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "Big");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "Green");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "Apple");
    

    std::vector<std::string> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, headersContainer.headerPointers, buffer, bufferSize, &results, callback1);
    EXPECT_FALSE(res);
    EXPECT_EQ(results.size(), 3u);
    EXPECT_EQ(results[0], "Apple");
    EXPECT_EQ(results[1], "Big\x1FGreen");
    EXPECT_EQ(results[2], "Big\x1FGreen\x1F""Apple");
}

TEST_F(Evidence, IterateForHeaders_ConstructPseudoHeader_Missing_or_Empty) {
    const char *headers[] = {
        "Taste\x1FObject", //Taste is a missing evidence, this pseudoheader should not be constructed
        "Size\x1FTaste", //Taste is a missing evidence, this pseudoheader should not be constructed
        "Size\x1F""Color", //Color is going to be empty evidence, so this header is to be constructed
        "Size\x1F""Color\x1F""Object",
    };
    
    headersContainer.CreateHeaders(headers, 4, false);
    CreateEvidence(3);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "Green");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Object", "Apple");
    std::vector<std::string> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, headersContainer.headerPointers, buffer, bufferSize, &results, callback1);
    EXPECT_FALSE(res);
    EXPECT_EQ(results.size(), 2u);
    EXPECT_EQ(results[0], "\x1FGreen");
    EXPECT_EQ(results[1], "\x1FGreen\x1F""Apple");
}

bool callback2(void* state, fiftyoneDegreesEvidenceKeyValuePair *pair) {
    std::vector<std::string> *results = (std::vector<std::string> *) state;
    results->push_back(pair->item.value);
    return results->size() <= 1; // on the second header we signal early exit by returning false
}

TEST_F(Evidence, IterateForHeaders_CallbackSignalsEarlyExit) {
    const char *headers[] = {
        "Material",
        "Size\x1FTaste", //Taste is a missing evidence, this pseudoheader should not be constructed
        "Size\x1F""Color",
        "Size\x1F""Color\x1F""Material",
    };
    headersContainer.CreateHeaders(headers, 4, false);
    CreateEvidence(3);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "Big");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "Green");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "Apple");
    
    std::vector<std::string> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, headersContainer.headerPointers, buffer, bufferSize, &results, callback2);
    EXPECT_TRUE(res);
    EXPECT_EQ(results.size(), 2u);
    EXPECT_EQ(results[0], "Apple");
    EXPECT_EQ(results[1], "Big\x1FGreen");
}

bool callback_false(void*, fiftyoneDegreesEvidenceKeyValuePair*) {
    return false;
}

TEST_F(Evidence, IterateForHeaders_CallbackSignalsEarlyExit_OrdinaryHeader) {
    const char *headers[] = {
        "Material"
    };
    headersContainer.CreateHeaders(headers, 1, false);
    CreateEvidence(1);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "Apple");
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, headersContainer.headerPointers, buffer, bufferSize, NULL, callback_false);
    EXPECT_TRUE(res);
}

TEST_F(Evidence, IterateForHeaders_SmallBuffer) {
    const char *headers[] = {
        "Size\x1F""Color",
        "Size\x1F""Color\x1F""Material",
    };
    headersContainer.CreateHeaders(headers, 2, false);
    CreateEvidence(3);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "Big");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "Green");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "Apple");

    std::vector<std::string> results;
    
    // Big\x1FGreen\x1FApple => 15 characters, buffer size must be 16,
    // let's make it exactly 15, and the last result should not be formed
    
    size_t length = 15;
    char *buf = (char *) fiftyoneDegreesMalloc(length);
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, headersContainer.headerPointers, buf, length, &results, callback1);
    EXPECT_FALSE(res);
    EXPECT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0], "Big\x1F""Green");
    fiftyoneDegreesFree(buf);
    
    // now let's make it 16 and it should be formed
    results.clear();
    length = 16;
    buf = (char *) fiftyoneDegreesMalloc(length);
    res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, headersContainer.headerPointers, buf, length, &results, callback1);
    EXPECT_FALSE(res);
    EXPECT_EQ(results.size(), 2u);
    EXPECT_EQ(results[1], "Big\x1F""Green\x1F""Apple");
    fiftyoneDegreesFree(buf);
}

TEST_F(Evidence, freeNullEvidence) {
    fiftyoneDegreesEvidenceKeyValuePairArray *evidence2 = NULL;
    EvidenceFree(evidence2);
}

TEST_F(Evidence, emptyEvidence) {
    EvidenceBase emptyEvidence;
    //this produces an empty array, but items pointer is set to 1 past the end of array structure,
    //so we do not always segfault if we attempt to iterate over it
    //address sanitizer always reveals this heap overflow however
    fiftyoneDegreesEvidenceKeyValuePairArray *emptyEvidenceKVPA = emptyEvidence.get();

    std::vector<std::string> results;
    auto iterations = EvidenceIterate(emptyEvidenceKVPA, FIFTYONE_DEGREES_EVIDENCE_QUERY,
     &results, callback1);

    EXPECT_EQ(iterations, 0u);
}

struct PseudoHeaderLengthResult {
    std::string value;
    size_t valueLength;
    std::string parsedValue;
    size_t parsedLength;
};

bool callbackValidateLengths(void* state, fiftyoneDegreesEvidenceKeyValuePair* pair) {
    std::vector<PseudoHeaderLengthResult>* results =
        (std::vector<PseudoHeaderLengthResult>*) state;
    PseudoHeaderLengthResult result;
    result.value = std::string((const char*)pair->item.value);
    result.valueLength = pair->item.valueLength;
    result.parsedValue = std::string((const char*)pair->parsedValue);
    result.parsedLength = pair->parsedLength;
    results->push_back(result);
    return true;
}

TEST_F(Evidence, IterateForHeaders_PseudoHeader_Lengths) {
    const char *headers[] = {
        "Size\x1F""Color",
    };
    headersContainer.CreateHeaders(headers, 1, false);
    CreateEvidence(2);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "Big");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "Green");

    std::vector<PseudoHeaderLengthResult> results;
    fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
        headersContainer.headerPointers, buffer, bufferSize, &results, callbackValidateLengths);

    EXPECT_EQ(results.size(), 1u);
    // "Big\x1FGreen" = 9 characters
    EXPECT_EQ(results[0].value, "Big\x1FGreen");
    EXPECT_EQ(results[0].valueLength, strlen(results[0].value.c_str()));
    EXPECT_EQ(results[0].valueLength, 9u);
    EXPECT_EQ(results[0].parsedValue, "Big\x1FGreen");
    EXPECT_EQ(results[0].parsedLength, strlen(results[0].parsedValue.c_str()));
    EXPECT_EQ(results[0].parsedLength, 9u);
}

// A pseudo header longer than the buffer is ignored, so the callback is not
// called for it. The buffer has a fixed length so that assembling a pseudo
// header never allocates memory. The headers after it are still processed,
// including a pseudo header that fits.
TEST_F(Evidence, IterateForHeaders_PseudoHeader_LongerThanBuffer) {
    const char *headers[] = {
        "Size\x1F""Color",
        "Material",
        "Size\x1F""Material",
    };
    headersContainer.CreateHeaders(headers, 3, false);
    CreateEvidence(3);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "Big");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "GreenWithAVeryLongName");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "Apple");

    // The first pseudo header needs 27 bytes and the second needs 10.
    const size_t length = 16;
    char *buf = (char *)fiftyoneDegreesMalloc(length);
    std::vector<PseudoHeaderLengthResult> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
        headersContainer.headerPointers, buf, length, &results, callbackValidateLengths);
    EXPECT_FALSE(res);
    EXPECT_EQ(results.size(), 2u);
    EXPECT_EQ(results[0].value, "Apple");
    EXPECT_EQ(results[0].valueLength, 5u);
    EXPECT_EQ(results[1].value, "Big\x1F""Apple");
    EXPECT_EQ(results[1].valueLength, 9u);
    EXPECT_EQ(results[1].parsedLength, 9u);
    fiftyoneDegreesFree(buf);
}

// A first segment longer than the buffer is ignored in the same way, and the
// plain header after it is still processed.
TEST_F(Evidence, IterateForHeaders_PseudoHeader_FirstSegmentLongerThanBuffer) {
    const char *headers[] = {
        "Size\x1F""Color",
        "Material",
    };
    headersContainer.CreateHeaders(headers, 2, false);
    CreateEvidence(3);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "Enormous");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "Red");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "Tin");

    const size_t length = 5;
    char *buf = (char *)fiftyoneDegreesMalloc(length);
    std::vector<PseudoHeaderLengthResult> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
        headersContainer.headerPointers, buf, length, &results, callbackValidateLengths);
    EXPECT_FALSE(res);
    EXPECT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].value, "Tin");
    fiftyoneDegreesFree(buf);
}

// A value that exactly fits the buffer, with its null terminator, is used.
TEST_F(Evidence, IterateForHeaders_PseudoHeader_ExactlyFitsBuffer) {
    const char *headers[] = {
        "Size\x1F""Color",
    };
    headersContainer.CreateHeaders(headers, 1, false);
    CreateEvidence(2);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "Big");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "Green");

    // "Big\x1FGreen" is 9 characters and the null terminator makes 10 bytes.
    const size_t length = 10;
    char *buf = (char *)fiftyoneDegreesMalloc(length);
    std::vector<PseudoHeaderLengthResult> results;
    fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
        headersContainer.headerPointers, buf, length, &results, callbackValidateLengths);
    EXPECT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].value, "Big\x1FGreen");
    EXPECT_EQ(results[0].valueLength, 9u);
    EXPECT_EQ(results[0].parsedValue, "Big\x1FGreen");
    EXPECT_EQ(results[0].parsedLength, 9u);
    fiftyoneDegreesFree(buf);
}

// A value one byte longer than the buffer holds is ignored.
TEST_F(Evidence, IterateForHeaders_PseudoHeader_OneByteOverBuffer) {
    const char *headers[] = {
        "Size\x1F""Color",
    };
    headersContainer.CreateHeaders(headers, 1, false);
    CreateEvidence(2);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "Big");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "Green");

    const size_t length = 9;
    char *buf = (char *)fiftyoneDegreesMalloc(length);
    std::vector<PseudoHeaderLengthResult> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
        headersContainer.headerPointers, buf, length, &results, callbackValidateLengths);
    EXPECT_FALSE(res);
    EXPECT_TRUE(results.empty());
    fiftyoneDegreesFree(buf);
}

// The separator counts towards the length, so a pseudo header is ignored when
// the first value fills the buffer and the second value is empty.
TEST_F(Evidence, IterateForHeaders_PseudoHeader_NoRoomForSeparator) {
    const char *headers[] = {
        "Size\x1F""Color",
    };
    headersContainer.CreateHeaders(headers, 1, false);
    CreateEvidence(2);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "Big");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "");

    const size_t length = 4;
    char *buf = (char *)fiftyoneDegreesMalloc(length);
    std::vector<PseudoHeaderLengthResult> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
        headersContainer.headerPointers, buf, length, &results, callbackValidateLengths);
    EXPECT_FALSE(res);
    EXPECT_TRUE(results.empty());
    fiftyoneDegreesFree(buf);
}

// A zero length buffer has no room for the null terminator, so every header is
// ignored and nothing is written to the buffer.
TEST_F(Evidence, IterateForHeaders_PseudoHeader_ZeroLengthBuffer) {
    const char *headers[] = {
        "Size\x1F""Color",
        "Material",
    };
    headersContainer.CreateHeaders(headers, 2, false);
    CreateEvidence(3);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "Big");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Color", "Green");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "Apple");

    char buf[1] = { 'x' };
    std::vector<PseudoHeaderLengthResult> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
        headersContainer.headerPointers, buf, 0, &results, callbackValidateLengths);
    EXPECT_FALSE(res);
    EXPECT_TRUE(results.empty());
    EXPECT_EQ(buf[0], 'x');
}

// A single header has the same limit as a pseudo header, so one longer than
// the buffer is ignored even though it does not use the buffer.
TEST_F(Evidence, IterateForHeaders_SingleHeader_LongerThanBuffer) {
    const char *headers[] = {
        "Material",
    };
    headersContainer.CreateHeaders(headers, 1, false);
    CreateEvidence(1);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "AppleAndPear");

    const size_t length = 5;
    char *buf = (char *)fiftyoneDegreesMalloc(length);
    std::vector<PseudoHeaderLengthResult> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
        headersContainer.headerPointers, buf, length, &results, callbackValidateLengths);
    EXPECT_FALSE(res);
    EXPECT_TRUE(results.empty());
    fiftyoneDegreesFree(buf);
}

// A single header exactly at the limit, which is the buffer length less the
// null terminator, is used.
TEST_F(Evidence, IterateForHeaders_SingleHeader_AtLimit) {
    const char *headers[] = {
        "Material",
    };
    headersContainer.CreateHeaders(headers, 1, false);
    CreateEvidence(1);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "Apple");

    const size_t length = 6;
    char *buf = (char *)fiftyoneDegreesMalloc(length);
    std::vector<PseudoHeaderLengthResult> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
        headersContainer.headerPointers, buf, length, &results, callbackValidateLengths);
    EXPECT_FALSE(res);
    EXPECT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].value, "Apple");
    EXPECT_EQ(results[0].valueLength, 5u);
    fiftyoneDegreesFree(buf);
}

// A single header one byte over the limit is ignored and the header after it
// is still processed.
TEST_F(Evidence, IterateForHeaders_SingleHeader_OneByteOverLimit) {
    const char *headers[] = {
        "Material",
        "Size",
    };
    headersContainer.CreateHeaders(headers, 2, false);
    CreateEvidence(2);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "Apples");
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "Big");

    const size_t length = 6;
    char *buf = (char *)fiftyoneDegreesMalloc(length);
    std::vector<PseudoHeaderLengthResult> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
        headersContainer.headerPointers, buf, length, &results, callbackValidateLengths);
    EXPECT_FALSE(res);
    EXPECT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].value, "Big");
    fiftyoneDegreesFree(buf);
}

// A null buffer means nothing is assembled and no limit applies, as for a
// caller only checking which headers are present.
TEST_F(Evidence, IterateForHeaders_SingleHeader_NullBuffer) {
    const char *headers[] = {
        "Material",
    };
    headersContainer.CreateHeaders(headers, 1, false);
    CreateEvidence(1);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "AppleAndPear");

    std::vector<PseudoHeaderLengthResult> results;
    bool res = fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
        headersContainer.headerPointers, NULL, 0, &results, callbackValidateLengths);
    EXPECT_FALSE(res);
    EXPECT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0].value, "AppleAndPear");
}

// Adds a header to the evidence that has a length but no value.
static void addLengthWithoutValue(
    fiftyoneDegreesEvidenceKeyValuePairArray* evidence,
    const char* key,
    size_t length) {
    const fiftyoneDegreesKeyValuePair pair = {
        key, strlen(key), NULL, length };
    fiftyoneDegreesEvidenceAddPair(
        evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, pair);
}

// Keeps the values the callback is given, with one that is null as "(null)".
static bool callbackNullOrValue(
    void* state,
    fiftyoneDegreesEvidenceKeyValuePair* pair) {
    const char* const value = (const char*)pair->parsedValue;
    ((std::vector<std::string>*)state)->push_back(
        value == NULL ? "(null)" : value);
    return true;
}

// A header that has a length but no value is ignored, and the header after it
// is still processed, with a buffer and without one.
TEST_F(Evidence, IterateForHeaders_SingleHeader_LengthWithoutValue) {
    const char *headers[] = {
        "Color",
        "Size",
    };
    headersContainer.CreateHeaders(headers, 2, false);
    CreateEvidence(2);
    addLengthWithoutValue(evidence, "Color", 5);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "Big");

    char* const buffers[] = { buffer, NULL };
    for (char* const assembled : buffers) {
        std::vector<std::string> results;
        EXPECT_FALSE(fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
            headersContainer.headerPointers, assembled, assembled == NULL ? 0 : bufferSize, &results, callbackNullOrValue));
        ASSERT_EQ(results.size(), 1u);
        EXPECT_EQ(results[0], "Big");
    }
}

// A pseudo header is not assembled when one of its headers has a length but no
// value, whichever segment that is. Nothing is left in the buffer for the
// pseudo header after it.
TEST_F(Evidence, IterateForHeaders_PseudoHeader_LengthWithoutValue) {
    const char *headers[] = {
        "Size\x1F""Color",
        "Color\x1F""Size",
        "Size\x1F""Color\x1F""Material",
        "Size\x1F""Material",
    };
    headersContainer.CreateHeaders(headers, 4, false);
    CreateEvidence(3);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Size", "Big");
    addLengthWithoutValue(evidence, "Color", 5);
    fiftyoneDegreesEvidenceAddString(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING, "Material", "Apple");

    std::vector<std::string> results;
    EXPECT_FALSE(fiftyoneDegreesEvidenceIterateForHeaders(evidence, FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
        headersContainer.headerPointers, buffer, bufferSize, &results, callbackNullOrValue));
    ASSERT_EQ(results.size(), 1u);
    EXPECT_EQ(results[0], "Big\x1F""Apple");
}

/** The text of a value ends at its first null, or at its length. */
TEST(EvidenceTextTests, Length) {
	std::vector<char> text = { '1', '2', '3' };
	text.shrink_to_fit();
	EXPECT_EQ(3u, fiftyoneDegreesEvidenceTextLength(text.data(), 3));
	EXPECT_EQ(2u, fiftyoneDegreesEvidenceTextLength(text.data(), 2));
	EXPECT_EQ(0u, fiftyoneDegreesEvidenceTextLength(text.data(), 0));
	EXPECT_EQ(1u, fiftyoneDegreesEvidenceTextLength("1\0" "3", 3));
	EXPECT_EQ(0u, fiftyoneDegreesEvidenceTextLength(nullptr, 3));
}

/** An integer is read as atoi reads it, up to the length. */
TEST(EvidenceTextTests, ToInteger) {
	std::vector<char> text = { '1', '2', '3' };
	text.shrink_to_fit();
	EXPECT_EQ(123, fiftyoneDegreesEvidenceTextToInteger(text.data(), 3));
	EXPECT_EQ(12, fiftyoneDegreesEvidenceTextToInteger(text.data(), 2));
	EXPECT_EQ(0, fiftyoneDegreesEvidenceTextToInteger(text.data(), 0));
	EXPECT_EQ(0, fiftyoneDegreesEvidenceTextToInteger(nullptr, 3));
	for (const char * const same : {
		"", "0", "-5-6", " 7", "+8", "9x", "x9", "12-34", "2147483647" }) {
		EXPECT_EQ(
			atoi(same),
			fiftyoneDegreesEvidenceTextToInteger(same, strlen(same))) << same;
	}
	// A number outside the range of an int is read as the end of the range.
	for (const char * const above : {
		"2147483648", "3000000000", "99999999999999999999999999" }) {
		EXPECT_EQ(INT_MAX, fiftyoneDegreesEvidenceTextToInteger(
			above, strlen(above))) << above;
	}
	for (const char * const below : {
		"-2147483649", "-3000000000", "-99999999999999999999999999" }) {
		EXPECT_EQ(INT_MIN, fiftyoneDegreesEvidenceTextToInteger(
			below, strlen(below))) << below;
	}
	EXPECT_EQ(INT_MAX - 1, fiftyoneDegreesEvidenceTextToInteger(
		"2147483646", 10));
	EXPECT_EQ(INT_MIN + 1, fiftyoneDegreesEvidenceTextToInteger(
		"-2147483647", 11));
	EXPECT_EQ(INT_MIN, fiftyoneDegreesEvidenceTextToInteger(
		"-2147483648", 11));
	// Zeros and spaces before the integer don't count towards a limit.
	for (const char before : { '0', ' ' }) {
		const std::string many = std::string(100, before) + "12";
		EXPECT_EQ(12, fiftyoneDegreesEvidenceTextToInteger(
			many.data(), many.size()));
	}
}
