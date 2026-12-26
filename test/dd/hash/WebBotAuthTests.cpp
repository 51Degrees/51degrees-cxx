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

#include "../../common/pch.h"
#include <algorithm>
#include <fstream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include "../Constants.hpp"
#include "../../common/Base.hpp"
#include "../../../src/dd/WebBotAuth.hpp"
#include "../../../src/dd/hash/EngineHash.hpp"
#include "../../../src/dd/hash/fiftyone.h"

using std::string;
using std::vector;

/*
 * The Web Bot Auth check, run over the cases in WebBotAuthCorpus.txt, and
 * IsCrawler as Hash results give it once the check has set it.
 *
 * Each line of the corpus is a case, with tab separated fields:
 *
 *  1. its name
 *  2. 1 where the request carries a Web Bot Auth signature, 0 where not
 *  3. how a key directory answers for a check that fetches one (key, error,
 *     or held), which nothing here reads
 *  4. the Signature-Agent header (fixture for the one the signed cases name,
 *     none, or a value)
 *  5. the Signature header
 *  6. the Signature-Input header
 *  7. the rest of the request, as host|protocol|method|path|query, or default
 *     for example.com over https with no request line
 *  8. the options, as any of skew=, lifetime=, older=off, and now=, separated
 *     by commas, or default
 *  9. the expected status
 * 10. the expected reason
 * 11. to 16. the expected agent, key id, algorithm, nonce, created, and
 *     expires, or <none>
 *
 * In a value, \\ is a backslash, \t a tab, and \xHH the byte HH. <absent> is a
 * value the request does not have and <empty> one that is empty. Lines
 * starting # are comments. The expected answers are those of the agent
 * signature element specification, and of the RFCs it names, for a request
 * whose key directory cannot be fetched.
 */

static const char corpusFolder[] = "test/dd/hash";
static const char corpusFile[] = "WebBotAuthCorpus.txt";
static const char absentValue[] = "<absent>";
static const char emptyValue[] = "<empty>";
static const char noneValue[] = "<none>";
static const size_t corpusFields = 16;

// The time every case is evaluated at, unless its options say another.
static const int64_t corpusNow = 1735689700;

// The Signature-Agent header of the signed cases.
static const char fixtureAgent[] =
	"agent1=\"https://signature-agent.test\"";

// A desktop Chrome on Windows, which device detection finds is no crawler.
static const char desktopChrome[] =
	"Mozilla/5.0 (Windows NT 10.0; Win64; x64) "
	"AppleWebKit/537.36 (KHTML, like Gecko) "
	"Chrome/143.0.0.0 Safari/537.36";

static const char isCrawler[] = "IsCrawler";

static const size_t jsonBufferBytes = 65536;

struct WebBotAuthCase {
	string name;
	bool expected = false;
	bool hasSignature = false;
	string signature;
	bool hasSignatureInput = false;
	string signatureInput;
	// Signature-Agent, host, protocol, method, path, and query.
	bool hasPart[6] = {};
	string part[6];
	fiftyoneDegreesWebBotAuthOptions options =
		fiftyoneDegreesWebBotAuthDefaultOptions;
	int64_t now = corpusNow;
	// Status, reason, agent, key id, algorithm, nonce, created, and expires.
	vector<string> values;
};

static bool unescape(const string &field, bool *present, string *value) {
	*present = field != absentValue;
	value->clear();
	if (*present == false || field == emptyValue) {
		return true;
	}
	for (size_t i = 0; i < field.size(); i++) {
		if (field[i] != '\\') {
			value->push_back(field[i]);
			continue;
		}
		if (++i >= field.size()) {
			return false;
		}
		switch (field[i]) {
		case '\\':
			value->push_back('\\');
			break;
		case 't':
			value->push_back('\t');
			break;
		case 'x':
			if (i + 2 >= field.size()) {
				return false;
			}
			value->push_back((char)std::stoi(
				field.substr(i + 1, 2), nullptr, 16));
			i += 2;
			break;
		default:
			return false;
		}
	}
	return true;
}

static vector<string> split(const string &line, char separator = '\t') {
	vector<string> fields;
	std::stringstream stream(line);
	string field;
	while (std::getline(stream, field, separator)) {
		fields.push_back(field);
	}
	if (line.empty() == false && line.back() == separator) {
		fields.push_back("");
	}
	return fields;
}

static bool readOptions(const string &field, WebBotAuthCase *item) {
	if (field == "default") {
		return true;
	}
	for (const string &option : split(field, ',')) {
		const size_t equals = option.find('=');
		if (equals == string::npos) {
			return false;
		}
		const string name = option.substr(0, equals);
		const string value = option.substr(equals + 1);
		if (name == "skew") {
			item->options.clockSkewSeconds = std::stoll(value);
		}
		else if (name == "lifetime") {
			item->options.maxLifetimeSeconds = std::stoll(value);
		}
		else if (name == "now") {
			item->now = std::stoll(value);
		}
		else if (name == "older") {
			item->options.allowOlderSignatureAgent = value != "off";
		}
		else {
			return false;
		}
	}
	return true;
}

// Reads the Signature-Agent header and the rest of the request.
static bool readParts(
	const string &agent,
	const string &request,
	WebBotAuthCase *item) {
	vector<string> parts = split(request == "default" ?
		"example.com|https|<absent>|<absent>|<absent>" : request, '|');
	parts.insert(parts.begin(), agent == "fixture" ?
		fixtureAgent : (agent == "none" ? absentValue : agent));
	if (parts.size() != 6) {
		return false;
	}
	for (size_t i = 0; i < parts.size(); i++) {
		if (unescape(parts[i], &item->hasPart[i], &item->part[i]) == false) {
			return false;
		}
	}
	return true;
}

// Reads every case, adding a failure for any line that cannot be read.
static vector<WebBotAuthCase> readCorpus() {
	vector<WebBotAuthCase> cases;
	char path[FIFTYONE_DEGREES_FILE_MAX_PATH];
	if (fiftyoneDegreesFileGetPath(
		corpusFolder,
		corpusFile,
		path,
		sizeof(path)) != FIFTYONE_DEGREES_STATUS_SUCCESS) {
		ADD_FAILURE() << corpusFile << " was not found above the working "
			"directory.";
		return cases;
	}
	std::ifstream file(path, std::ios::binary);
	string line;
	int number = 0;
	while (std::getline(file, line)) {
		number++;
		if (line.empty() == false && line.back() == '\r') {
			line.pop_back();
		}
		if (line.empty() || line[0] == '#') {
			continue;
		}
		vector<string> fields = split(line);
		WebBotAuthCase item;
		if (fields.size() != corpusFields ||
			(fields[1] != "0" && fields[1] != "1") ||
			unescape(fields[4], &item.hasSignature, &item.signature) ==
				false ||
			unescape(fields[5], &item.hasSignatureInput,
				&item.signatureInput) == false ||
			readParts(fields[3], fields[6], &item) == false ||
			readOptions(fields[7], &item) == false) {
			ADD_FAILURE() << corpusFile << " line " << number <<
				" cannot be read.";
			continue;
		}
		item.name = fields[0];
		item.expected = fields[1] == "1";
		item.values.assign(fields.begin() + 8, fields.end());
		cases.push_back(item);
	}
	return cases;
}

static bool hasSignature(const WebBotAuthCase &item) {
	EXCEPTION_CREATE;
	bool result = fiftyoneDegreesWebBotAuthHasSignature(
		item.hasSignature ? item.signature.data() : nullptr,
		item.signature.size(),
		item.hasSignatureInput ? item.signatureInput.data() : nullptr,
		item.signatureInput.size(),
		exception);
	EXCEPTION_THROW;
	return result;
}

/*
 * Every case gives the answer the corpus expects, through the C function and
 * the C++ wrapper, and the corpus holds cases of both kinds.
 */
TEST(WebBotAuth, CorpusCases) {
	vector<WebBotAuthCase> cases = readCorpus();
	int counted = 0;
	for (const WebBotAuthCase &item : cases) {
		EXPECT_EQ(item.expected, hasSignature(item)) << item.name;
		EXPECT_EQ(item.expected,
			FiftyoneDegrees::DeviceDetection::WebBotAuth::hasSignature(
				item.signature,
				item.signatureInput)) << item.name << " (C++)";
		counted += item.expected ? 1 : 0;
	}
	EXPECT_GT(counted, 0) << "The corpus has no case that counts.";
	EXPECT_GT((int)cases.size() - counted, 0) <<
		"The corpus has no case that does not count.";
}

// The parts of a request, each in memory of exactly its own length, so that a
// read past the end of one is found by the address sanitizer.
class RequestBuffers {
public:
	explicit RequestBuffers(const WebBotAuthCase &item) {
		set(0, item.hasSignature, item.signature);
		set(1, item.hasSignatureInput, item.signatureInput);
		for (size_t i = 0; i < 6; i++) {
			set(i + 2, item.hasPart[i], item.part[i]);
		}
	}

	fiftyoneDegreesWebBotAuthRequest get() const {
		fiftyoneDegreesWebBotAuthRequest request;
		fiftyoneDegreesWebBotAuthField *fields[] = {
			&request.signature,
			&request.signatureInput,
			&request.signatureAgent,
			&request.host,
			&request.protocol,
			&request.method,
			&request.path,
			&request.query };
		for (size_t i = 0; i < 8; i++) {
			fields[i]->text = buffers[i].get();
			fields[i]->length = lengths[i];
		}
		return request;
	}

private:
	void set(size_t index, bool present, const string &value) {
		lengths[index] = present ? value.size() : 0;
		if (present) {
			buffers[index].reset(new char[value.size()]);
			std::copy(value.begin(), value.end(), buffers[index].get());
		}
	}

	std::unique_ptr<char[]> buffers[8];
	size_t lengths[8] = {};
};

static string propertyText(
	const fiftyoneDegreesWebBotAuthResult &result,
	fiftyoneDegreesWebBotAuthProperty property,
	bool *hasValue) {
	const size_t length = fiftyoneDegreesWebBotAuthGetValueString(
		&result, property, nullptr, 0, hasValue);
	vector<char> buffer(length + 1);
	EXPECT_EQ(length, fiftyoneDegreesWebBotAuthGetValueString(
		&result, property, buffer.data(), buffer.size(), hasValue));
	return string(buffer.data());
}

// The specification's message for a detail that has no value, by reason.
static const char* expectedMessage(const string &reason) {
	return
		reason == "NoSignature" ?
			"No signature headers were present in the request" :
		reason == "Malformed" ? "The signature headers could not be read" :
		reason == "TagMismatch" ?
			"No signature in the request was made for automated agent "
			"traffic" :
		reason == "NoAgent" ?
			"The signature named no agent, so there was nowhere to fetch a "
			"key from" :
		reason == "UnboundSignature" ?
			"The signature covered nothing that ties it to this request, so "
			"it was not checked." :
		reason == "InlineDirectory" ?
			"The agent sent its key with the request rather than publishing "
			"it, which this element does not accept." :
			"The signature did not carry this information";
}

// Properties in the order the corpus has their values.
static const fiftyoneDegreesWebBotAuthProperty corpusProperties[] = {
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_STATUS,
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_REASON,
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_AGENT,
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_KEY_ID,
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_ALGORITHM,
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_NONCE,
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_CREATED,
	FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_EXPIRES };

/*
 * Every case gives the status, the reason, and the values the corpus expects,
 * and the specification's message for each detail with no value, through the C
 * function and the C++ wrapper. The purpose and the agent card properties
 * never have a value.
 */
TEST(WebBotAuth, CorpusOutcomes) {
	using namespace FiftyoneDegrees;
	for (const WebBotAuthCase &item : readCorpus()) {
		SCOPED_TRACE(item.name);
		EXCEPTION_CREATE;
		const RequestBuffers buffers(item);
		const fiftyoneDegreesWebBotAuthRequest request = buffers.get();
		fiftyoneDegreesWebBotAuthResult result;
		fiftyoneDegreesWebBotAuthEvaluate(
			&request, &item.options, item.now, &result, exception);
		EXPECT_TRUE(EXCEPTION_OKAY);
		EXPECT_EQ(item.expected, result.carriesSignature);

		DeviceDetection::WebBotAuthRequest cppRequest;
		const string **parts[] = {
			&cppRequest.signatureAgent,
			&cppRequest.host,
			&cppRequest.protocol,
			&cppRequest.method,
			&cppRequest.path,
			&cppRequest.query };
		cppRequest.signature = item.hasSignature ? &item.signature : nullptr;
		cppRequest.signatureInput =
			item.hasSignatureInput ? &item.signatureInput : nullptr;
		for (size_t i = 0; i < 6; i++) {
			*parts[i] = item.hasPart[i] ? &item.part[i] : nullptr;
		}
		const DeviceDetection::WebBotAuthResult cppResult =
			DeviceDetection::WebBotAuth::evaluate(
				cppRequest, item.now, item.options);
		EXPECT_EQ(result.status, cppResult.getStatus());
		EXPECT_EQ(result.reason, cppResult.getReason());
		EXPECT_EQ(result.carriesSignature, cppResult.carriesSignature());

		for (size_t i = 0; i < item.values.size(); i++) {
			const char *name =
				fiftyoneDegreesWebBotAuthGetPropertyName(corpusProperties[i]);
			const bool expectValue = item.values[i] != noneValue;
			const string expected = expectValue ?
				item.values[i] : expectedMessage(item.values[1]);
			bool hasValue = false;
			EXPECT_EQ(expected, propertyText(
				result, corpusProperties[i], &hasValue)) << name;
			EXPECT_EQ(expectValue, hasValue) << name;
			const Common::Value<string> value =
				cppResult.getValueAsString(name);
			EXPECT_EQ(expectValue, value.hasValue()) << name;
			EXPECT_EQ(expected, value.hasValue() ?
				value.getValue() : string(value.getNoValueMessage())) << name;
		}

		bool hasValue = true;
		EXPECT_EQ(
			"The signature was not verified so the directory was not read",
			propertyText(
				result,
				FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_PURPOSE,
				&hasValue));
		EXPECT_FALSE(hasValue);
		for (fiftyoneDegreesWebBotAuthProperty property : {
			FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_NAME,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_PRODUCT_TOKEN,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_CARD_URL }) {
			hasValue = true;
			EXPECT_EQ("No agent card available",
				propertyText(result, property, &hasValue));
			EXPECT_FALSE(hasValue);
		}
	}
}

/*
 * Every reason has the text and the status of the specification's table, and
 * there are no others.
 */
TEST(WebBotAuth, ReasonsAndStatuses) {
	const vector<std::pair<string, string>> expected = {
		{ "NoSignature", "Absent" },
		{ "Malformed", "Invalid" },
		{ "TagMismatch", "Invalid" },
		{ "MissingParameter", "Invalid" },
		{ "Expired", "Invalid" },
		{ "NotYetValid", "Invalid" },
		{ "NoAgent", "Unverified" },
		{ "InlineDirectory", "Unverified" },
		{ "UnboundSignature", "Invalid" },
		{ "ComponentUnavailable", "Unverified" },
		{ "DirectoryPending", "Timeout" },
		{ "DirectoryUnavailable", "Unverified" },
		{ "UnknownKey", "Invalid" },
		{ "KeyExpired", "Invalid" },
		{ "UnsupportedAlgorithm", "Unverified" },
		{ "BaseTooLarge", "Unverified" },
		{ "SignatureMismatch", "Invalid" },
		{ "Verified", "Verified" } };
	ASSERT_EQ(expected.size(),
		(size_t)FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_COUNT);
	for (size_t i = 0; i < expected.size(); i++) {
		const fiftyoneDegreesWebBotAuthReason reason =
			(fiftyoneDegreesWebBotAuthReason)i;
		EXPECT_EQ(expected[i].first,
			fiftyoneDegreesWebBotAuthReasonGetText(reason));
		EXPECT_EQ(expected[i].second, fiftyoneDegreesWebBotAuthStatusGetText(
			fiftyoneDegreesWebBotAuthReasonGetStatus(reason)));
	}
	EXPECT_EQ(nullptr, fiftyoneDegreesWebBotAuthReasonGetText(
		FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_COUNT));
	EXPECT_EQ(nullptr, fiftyoneDegreesWebBotAuthStatusGetText(
		FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_COUNT));
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_COUNT,
		fiftyoneDegreesWebBotAuthReasonGetStatus(
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_COUNT));
	EXPECT_EQ(nullptr, fiftyoneDegreesWebBotAuthNoValueGetMessage(
		FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NONE));
	EXPECT_EQ(nullptr, fiftyoneDegreesWebBotAuthNoValueGetMessage(
		FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_COUNT));
}

// A signature that passes every check of the headers.
static WebBotAuthCase passing() {
	WebBotAuthCase item;
	item.hasSignature = true;
	item.signature = "sig1=:AAAA:";
	item.hasSignatureInput = true;
	item.signatureInput =
		"sig1=(\"@authority\" \"signature-agent\";key=\"sig1\");"
		"created=1735689600;expires=1735693200;keyid=\"key \\\"1\\\"\";"
		"tag=\"web-bot-auth\"";
	item.hasPart[0] = true;
	item.part[0] = "sig1=\"https://agent.example\"";
	item.hasPart[1] = true;
	item.part[1] = "example.com";
	item.hasPart[2] = true;
	item.part[2] = "https";
	return item;
}

static fiftyoneDegreesWebBotAuthResult evaluate(const WebBotAuthCase &item) {
	EXCEPTION_CREATE;
	const RequestBuffers buffers(item);
	const fiftyoneDegreesWebBotAuthRequest request = buffers.get();
	fiftyoneDegreesWebBotAuthResult result;
	fiftyoneDegreesWebBotAuthEvaluate(
		&request, &item.options, item.now, &result, exception);
	EXPECT_TRUE(EXCEPTION_OKAY);
	return result;
}

/*
 * Every property is found by its name without regard to case, and no other
 * name is.
 */
TEST(WebBotAuth, PropertiesByName) {
	const vector<string> names = {
		"AgentSignature", "AgentSignatureReason", "AgentSignatureAgent",
		"AgentSignatureKeyId", "AgentSignatureAlgorithm",
		"AgentSignatureCreated", "AgentSignatureExpires",
		"AgentSignatureNonce", "AgentSignaturePurpose", "AgentSignatureName",
		"AgentSignatureProductToken", "AgentSignatureCardUrl" };
	ASSERT_EQ(names.size(),
		(size_t)FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_COUNT);
	const RequestBuffers buffers(passing());
	const fiftyoneDegreesWebBotAuthRequest request = buffers.get();
	fiftyoneDegreesWebBotAuthResult result;
	EXCEPTION_CREATE;
	fiftyoneDegreesWebBotAuthEvaluate(
		&request, nullptr, corpusNow, &result, exception);
	EXCEPTION_THROW;
	for (size_t i = 0; i < names.size(); i++) {
		const fiftyoneDegreesWebBotAuthProperty property =
			(fiftyoneDegreesWebBotAuthProperty)i;
		string lower = names[i], upper = names[i];
		std::transform(lower.begin(), lower.end(), lower.begin(),
			[](char c) { return (char)tolower(c); });
		std::transform(upper.begin(), upper.end(), upper.begin(),
			[](char c) { return (char)toupper(c); });
		EXPECT_EQ(names[i], fiftyoneDegreesWebBotAuthGetPropertyName(property));
		bool expectedHasValue, hasValue;
		const string expected =
			propertyText(result, property, &expectedHasValue);
		for (const string &name : { names[i], lower, upper }) {
			char buffer[256];
			EXPECT_EQ(property,
				fiftyoneDegreesWebBotAuthGetPropertyFromName(name.c_str()));
			EXPECT_EQ(expected.size(),
				fiftyoneDegreesWebBotAuthGetValueStringByName(
					&result, name.c_str(), buffer, sizeof(buffer), &hasValue));
			EXPECT_EQ(expected, buffer);
			EXPECT_EQ(expectedHasValue, hasValue);
		}
	}
	for (const char *name : { "", "Agent", "AgentSignatureX", "IsCrawler" }) {
		char buffer[8] = "before";
		bool hasValue = true;
		EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_UNKNOWN,
			fiftyoneDegreesWebBotAuthGetPropertyFromName(name));
		EXPECT_EQ((size_t)0, fiftyoneDegreesWebBotAuthGetValueStringByName(
			&result, name, buffer, sizeof(buffer), &hasValue));
		EXPECT_FALSE(hasValue);
		EXPECT_STREQ("", buffer);
	}
	EXPECT_EQ(nullptr, fiftyoneDegreesWebBotAuthGetPropertyName(
		FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_UNKNOWN));
}

/*
 * A buffer of any length gets as much of the text as fits and a NUL, and the
 * whole length is returned.
 */
TEST(WebBotAuth, ValueIsCutToTheBuffer) {
	const WebBotAuthCase item = passing();
	const RequestBuffers buffers(item);
	const fiftyoneDegreesWebBotAuthRequest request = buffers.get();
	fiftyoneDegreesWebBotAuthResult result;
	EXCEPTION_CREATE;
	fiftyoneDegreesWebBotAuthEvaluate(
		&request, nullptr, corpusNow, &result, exception);
	EXCEPTION_THROW;
	const string expected = "key \"1\"";
	for (size_t length = 0; length < expected.size() + 3; length++) {
		// The byte after the buffer is not to be written.
		vector<char> buffer(length + 1, '#');
		bool hasValue = false;
		EXPECT_EQ(expected.size(), fiftyoneDegreesWebBotAuthGetValueString(
			&result,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_KEY_ID,
			buffer.data(),
			length,
			&hasValue));
		EXPECT_TRUE(hasValue);
		EXPECT_EQ('#', buffer[length]) << length;
		if (length > 0) {
			EXPECT_EQ(expected.substr(0, length - 1), buffer.data());
		}
	}
}

/*
 * The eight evidence keys that can change a result, for a cache key and Vary.
 */
TEST(WebBotAuth, EvidenceKeys) {
	const vector<string> expected = {
		"header.signature", "header.signature-input",
		"header.signature-agent", "header.host", "header.protocol",
		"server.request-method", "server.request-path",
		"server.request-query" };
	ASSERT_EQ(expected.size(),
		(size_t)FIFTYONE_DEGREES_WEB_BOT_AUTH_EVIDENCE_KEYS_COUNT);
	for (size_t i = 0; i < expected.size(); i++) {
		EXPECT_EQ(expected[i],
			fiftyoneDegreesWebBotAuthGetEvidenceKey((uint32_t)i));
	}
	EXPECT_EQ(nullptr, fiftyoneDegreesWebBotAuthGetEvidenceKey(
		(uint32_t)expected.size()));
}

/*
 * The default options, and the periods the check allows.
 */
TEST(WebBotAuth, OptionsCheck) {
	const int64_t year = 365 * 24 * 60 * 60;
	fiftyoneDegreesWebBotAuthOptions options =
		fiftyoneDegreesWebBotAuthDefaultOptions;
	EXPECT_EQ(60, options.clockSkewSeconds);
	EXPECT_EQ(0, options.maxLifetimeSeconds);
	EXPECT_TRUE(options.allowOlderSignatureAgent);
	for (int64_t *period :
		{ &options.clockSkewSeconds, &options.maxLifetimeSeconds }) {
		options = fiftyoneDegreesWebBotAuthDefaultOptions;
		for (int64_t allowed : { (int64_t)0, (int64_t)1, year }) {
			*period = allowed;
			EXPECT_TRUE(fiftyoneDegreesWebBotAuthOptionsCheck(&options)) <<
				allowed;
		}
		for (int64_t refused : { (int64_t)-1, year + 1, (int64_t)INT64_MIN,
			(int64_t)INT64_MAX }) {
			*period = refused;
			EXPECT_FALSE(fiftyoneDegreesWebBotAuthOptionsCheck(&options)) <<
				refused;
			// It is still safe to use, as the nearest allowed.
			WebBotAuthCase item = passing();
			item.options = options;
			for (int64_t now : { corpusNow, (int64_t)INT64_MIN,
				(int64_t)INT64_MAX }) {
				item.now = now;
				evaluate(item);
			}
		}
	}
}

/*
 * Three signatures with the tag are checked, each on its own, and the first in
 * the header gives the outcome. Those with another tag are not counted.
 */
TEST(WebBotAuth, SignaturesCheckedAreBounded) {
	const string passes = passing().signatureInput.substr(strlen("sig1="));
	const string expired =
		"(\"@authority\");created=1;expires=2;keyid=\"old\";"
		"tag=\"web-bot-auth\"";
	const string bare = "();tag=\"web-bot-auth\"";
	const string other = "();tag=\"other\"";
	WebBotAuthCase item = passing();
	item.signature = "a=:AAAA:, b=:AAAA:, c=:AAAA:, d=:AAAA:, e=:AAAA:";
	item.signatureInput = "e=" + other + ", d=" + expired + ", c=" + passes +
		", b=" + bare + ", a=" + passes;
	fiftyoneDegreesWebBotAuthResult result = evaluate(item);
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_EXPIRED, result.reason);
	EXPECT_EQ(1, result.created.seconds);
	ASSERT_EQ((uint32_t)3, result.checkedCount);
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_EXPIRED,
		result.checkedReasons[0]);
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_DIRECTORY_UNAVAILABLE,
		result.checkedReasons[1]);
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_MISSING_PARAMETER,
		result.checkedReasons[2]);

	item.signatureInput = "e=" + other + ", d=" + other + ", c=" + other +
		", b=" + other + ", a=" + passes;
	result = evaluate(item);
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_DIRECTORY_UNAVAILABLE,
		result.reason);
	EXPECT_EQ((uint32_t)1, result.checkedCount);
	EXPECT_EQ((uint32_t)0, evaluate(WebBotAuthCase()).checkedCount);
}

/*
 * The signature base may hold 65,536 bytes and no more. Each case gives the
 * base as RFC 9421 section 2.5 has it, in the strict form of RFC 8941, up to
 * the path, whose length then decides. The path is never read, so it needs no
 * text of its own.
 */
TEST(WebBotAuth, SignatureBaseLimit) {
	struct BaseCase {
		const char *components; // As sent
		const char *parameters;
		const char *lines; // Before the path
		const char *strictComponents;
		const char *strictParameters;
	};
	const char times[] = ";created=1735689600;expires=1735693200;keyid=\"k\""
		";tag=\"web-bot-auth\"";
	const string agent = "\"signature-agent\";key=\"sig1\"";
	const string agentLine = agent + ": \"https://agent.example\"\n";
	const vector<BaseCase> cases = {
		{ "\"@authority\"", "",
			"\"@authority\": example.com\n",
			"\"@authority\"", "" },
		{ "\"@target-uri\"   \"@scheme\";x=?1;y=01;y=-02.500", ";n=:YQ:;b=?0",
			nullptr,
			"\"@target-uri\" \"@scheme\";x;y=-2.5", ";n=:YQ==:;b=?0" },
		{ "\"@authority\" \"host\" \"@method\" \"@query\" \"protocol\"",
			";q=\"a\\\"\\\\b\"",
			"\"@authority\": example.com\n\"host\": Example.com:443\n"
			"\"@method\": GET\n\"@query\": ?a=1\n\"protocol\": HTTPS\n",
			"\"@authority\" \"host\" \"@method\" \"@query\" \"protocol\"",
			";q=\"a\\\"\\\\b\"" },
		{ "\"@authority\" \"signature\" \"signature\";key=\"sig1\"", "",
			"\"@authority\": example.com\n\"signature\": sig1=:YR:\n"
			"\"signature\";key=\"sig1\": :YQ==:\n",
			"\"@authority\" \"signature\" \"signature\";key=\"sig1\"", "" } };
	for (const BaseCase &base : cases) {
		SCOPED_TRACE(base.components);
		WebBotAuthCase item = passing();
		item.signature = " sig1=:YR: ";
		item.signatureInput = "sig1=( " + agent + " " + base.components +
			" \"@path\")" + times + base.parameters;
		const string parts[] = {
			item.part[0], " Example.com:443 ", " HTTPS", "GET", "", "a=1" };
		for (size_t i = 0; i < 6; i++) {
			item.hasPart[i] = true;
			item.part[i] = parts[i];
		}
		const string lines = agentLine + (base.lines == nullptr ? "" :
			base.lines) + "\"@path\": ";
		const string last = "\n\"@signature-params\": (" + agent + " " +
			base.strictComponents + " \"@path\")" + times +
			base.strictParameters;
		size_t used = lines.size() + last.size();
		size_t pathCopies = 1;
		if (base.lines == nullptr) {
			// The address holds the path as well.
			used += strlen("\"@target-uri\": https://example.com?a=1\n"
				"\"@scheme\";x;y=-2.5: https\n");
			pathCopies = 2;
		}
		const size_t limit =
			FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_SIGNATURE_BASE_BYTES;
		const size_t longest = (limit - used) / pathCopies;
		if (pathCopies == 1) {
			ASSERT_EQ((size_t)65536, used + longest);
		}
		item.part[4] = string(longest, '/');
		EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_DIRECTORY_UNAVAILABLE,
			evaluate(item).reason);
		item.part[4] += '/';
		EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_BASE_TOO_LARGE,
			evaluate(item).reason);

		// A component after the one that passes the limit is not read, and
		// one before it is.
		const string withLater = item.signatureInput;
		const size_t end = withLater.find("\"@path\"");
		item.signatureInput = withLater;
		item.signatureInput.insert(end + strlen("\"@path\""), " \"date\"");
		EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_BASE_TOO_LARGE,
			evaluate(item).reason);
		item.signatureInput = withLater;
		item.signatureInput.insert(end, "\"date\" ");
		EXPECT_EQ(
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_COMPONENT_UNAVAILABLE,
			evaluate(item).reason);
	}
}

/*
 * The authority without the default port of its scheme, and an empty path as a
 * single slash, are what count towards the limit. The query fills the rest of
 * the base.
 */
TEST(WebBotAuth, AuthorityAndPathAtTheLimit) {
	struct AuthorityCase {
		const char *protocol;
		const char *host;
		const char *path;
		const char *authority; // As RFC 9421 section 2.2 has it
		const char *strictPath;
	};
	const vector<AuthorityCase> cases = {
		{ "https", "example.com", "/a", "example.com", "/a" },
		{ "https", "example.com", "", "example.com", "/" },
		{ "https", "example.com:443", "/", "example.com", "/" },
		{ "https", "example.com:80", "/", "example.com:80", "/" },
		{ "http", "example.com:80", "/", "example.com", "/" },
		{ "http", "example.com:443", "/", "example.com:443", "/" },
		{ "https", "[2001:db8::1]", "/", "[2001:db8::1]", "/" },
		{ "https", "[2001:db8::1]:443", "/", "[2001:db8::1]", "/" },
		{ "https", "[2001:db8::1]:8443", "/", "[2001:db8::1]:8443", "/" },
		{ "http", "[2001:db8::80]:80", "", "[2001:db8::80]", "/" } };
	const string agent = "\"signature-agent\";key=\"sig1\"";
	const string parameters = ";created=1735689600;expires=1735693200;"
		"keyid=\"k\";tag=\"web-bot-auth\"";
	for (const AuthorityCase &authority : cases) {
		SCOPED_TRACE(string(authority.protocol) + " " + authority.host +
			" " + authority.path);
		const string address = string(authority.protocol) + "://" +
			authority.authority + authority.strictPath + "?";
		// The components, and their lines without the query.
		const vector<std::pair<string, string>> bases = {
			{ "\"@authority\" \"@path\" \"@query\"",
				string("\"@authority\": ") + authority.authority +
				"\n\"@path\": " + authority.strictPath +
				"\n\"@query\": ?\n" },
			{ "\"@target-uri\"", "\"@target-uri\": " + address + "\n" } };
		for (const std::pair<string, string> &base : bases) {
			const string input = "(" + agent + " " + base.first + ")" +
				parameters;
			const size_t used = (agent + ": \"https://agent.example\"\n" +
				base.second + "\"@signature-params\": " + input).size();
			WebBotAuthCase item = passing();
			item.signatureInput = "sig1=" + input;
			const string parts[] = { item.part[0], authority.host,
				authority.protocol, "GET", authority.path, "" };
			for (size_t i = 0; i < 6; i++) {
				item.hasPart[i] = true;
				item.part[i] = parts[i];
			}
			item.part[5] = string(
				FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_SIGNATURE_BASE_BYTES - used,
				'q');
			EXPECT_EQ(
				FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_DIRECTORY_UNAVAILABLE,
				evaluate(item).reason) << base.first;
			item.part[5] += 'q';
			EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_BASE_TOO_LARGE,
				evaluate(item).reason) << base.first;
		}
	}
}

/*
 * A repeated component identifier is found among any number of them, and so
 * is the last of a repeated parameter.
 */
TEST(WebBotAuth, ManyComponentsAndParameters) {
	const int count = 2000;
	string components = "\"@authority\" \"signature-agent\";key=\"sig1\"";
	string parameters;
	for (int i = 0; i < count; i++) {
		components += " \"@authority\";p" + std::to_string(i * 7919 % count);
		parameters += ";keyid=\"k" + std::to_string(i) + "\";p" +
			std::to_string(i);
	}
	const string end = ";created=1735689600;expires=1735693200" + parameters +
		";tag=\"web-bot-auth\"";
	WebBotAuthCase item = passing();
	item.signatureInput = "sig1=(" + components + ")" + end;
	{
		const RequestBuffers buffers(item);
		const fiftyoneDegreesWebBotAuthRequest request = buffers.get();
		fiftyoneDegreesWebBotAuthResult result;
		EXCEPTION_CREATE;
		fiftyoneDegreesWebBotAuthEvaluate(
			&request, nullptr, corpusNow, &result, exception);
		EXCEPTION_THROW;
		// The identifiers differ, and the base is over the limit.
		EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_BASE_TOO_LARGE,
			result.reason);
		bool hasValue = false;
		EXPECT_EQ("k" + std::to_string(count - 1), propertyText(
			result, FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_KEY_ID, &hasValue));
	}
	item.signatureInput = "sig1=(" + components + " \"@authority\";p1000)" +
		end;
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_MALFORMED,
		evaluate(item).reason);
}

// A value as sent, and as RFC 8941 section 4.1 serializes it.
struct SentValue {
	const char *sent;
	const char *strict;
};

// Values of every type, with those that are equal but written in another way.
static const vector<SentValue> sentValues = {
	{ "0", "0" }, { "-0", "0" }, { "00", "0" }, { "1", "1" }, { "01", "1" },
	{ "-1", "-1" }, { "-01", "-1" }, { "10", "10" },
	{ "0.0", "0.0" }, { "-0.00", "0.0" }, { "1.0", "1.0" },
	{ "01.000", "1.0" }, { "1.5", "1.5" }, { "1.50", "1.5" },
	{ "-1.5", "-1.5" },
	{ "\"\"", "\"\"" }, { "\"1\"", "\"1\"" }, { "\"a\"", "\"a\"" },
	{ "\"A\"", "\"A\"" }, { "\"a\\\"\"", "\"a\\\"\"" },
	{ "\"a\\\\\"", "\"a\\\\\"" },
	{ "a", "a" }, { "A", "A" }, { "ab", "ab" }, { "*a", "*a" },
	{ "::", "::" }, { ":AA==:", ":AA==:" }, { ":AB:", ":AA==:" },
	{ ":AC:", ":AA==:" }, { ":AQ:", ":AQ==:" }, { ":AAA=:", ":AAA=:" },
	{ ":AAB:", ":AAA=:" }, { ":ABw:", ":ABw=:" }, { ":ABx:", ":ABw=:" },
	{ ":AAAA:", ":AAAA:" }, { ":AAAB:", ":AAAB:" },
	{ ":AAAAAA:", ":AAAAAA==:" }, { ":AAAAAB==:", ":AAAAAA==:" },
	{ "?0", "?0" }, { "?1", "?1" } };

// Gives the values as the covered components, in every order of every choice
// of that many, and checks that the header is malformed where, and only where,
// two of them are one identifier. A value is given as the component when the
// prefix is empty, and as a parameter's value otherwise.
static void checkEveryOrder(
	const vector<SentValue> &values,
	const string &prefix,
	size_t length) {
	WebBotAuthCase item = passing();
	const string end = ");created=1735689600;expires=1735693200;keyid=\"k\""
		";tag=\"web-bot-auth\"";
	vector<size_t> chosen(length, 0);
	size_t position = 0;
	int wrong = 0;
	while (position < length) {
		string components;
		bool repeated = false;
		for (size_t i = 0; i < length; i++) {
			components += (i > 0 ? " " : "") + prefix + values[chosen[i]].sent;
			for (size_t j = 0; j < i; j++) {
				repeated = repeated || strcmp(
					values[chosen[i]].strict,
					values[chosen[j]].strict) == 0;
			}
		}
		item.signatureInput = "sig1=(" + components + end;
		if ((evaluate(item).reason ==
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_MALFORMED) != repeated) {
			wrong++;
			// The first few say enough.
			if (wrong <= 5) {
				ADD_FAILURE() << components << " should " <<
					(repeated ? "" : "not ") << "repeat an identifier.";
			}
		}
		for (position = 0; position < length &&
			++chosen[position] == values.size(); position++) {
			chosen[position] = 0;
		}
	}
	EXPECT_EQ(0, wrong);
}

/*
 * Section 2.1 of RFC 9421 has two component identifiers be one where their
 * serializations are, so a repeated one is found wherever the two are in the
 * list, whatever is around them, and however each is written.
 */
TEST(WebBotAuth, RepeatIsFoundInEveryOrder) {
	checkEveryOrder(sentValues, "", 3);
	checkEveryOrder(sentValues, "\"@authority\";x=", 3);
	vector<SentValue> bytes;
	for (const SentValue &value : sentValues) {
		if (value.sent[0] == ':') {
			bytes.push_back(value);
		}
	}
	checkEveryOrder(bytes, "\"@authority\";x=", 4);
	const vector<SentValue> parameters = {
		{ "", "" }, { ";a", ";a" }, { ";a=?1", ";a" }, { ";  a", ";a" },
		{ ";a=1;a", ";a" }, { ";a=?0", ";a=?0" }, { ";b", ";b" },
		{ ";ab", ";ab" }, { ";a;b", ";a;b" }, { ";b;a", ";b;a" },
		{ ";a=:AC:;b", ";a=:AA==:;b" }, { ";a=:AA:;b=?1", ";a=:AA==:;b" },
		{ ";a=:ABx:;b", ";a=:ABw=:;b" } };
	checkEveryOrder(parameters, "\"@authority\"", 4);
}

// Stands in for the allocator, and gives no memory.
static void* FIFTYONE_DEGREES_CALL_CONV noMemory(size_t) {
	return nullptr;
}

/*
 * A request with no signature, and an ordinary signed request, need no
 * memory. Where a long one gets none the exception is set, and the outcome
 * says that the signature was not checked.
 */
TEST(WebBotAuth, NoMemory) {
	WebBotAuthCase absent = passing();
	absent.hasSignature = false;
	absent.hasSignatureInput = false;
	WebBotAuthCase ordinary = passing();
	WebBotAuthCase large = passing();
	for (int i = 0; i < 20; i++) {
		large.signature += ", s" + std::to_string(i) + "=:AAAA:";
		large.signatureInput += ", s" + std::to_string(i) + "=()";
	}
	// Only the Signature-Agent header is long.
	WebBotAuthCase largeAgent = passing();
	for (int i = 0; i < 20; i++) {
		largeAgent.part[0] += ", s" + std::to_string(i) +
			"=\"https://agent.example\"";
	}
	const RequestBuffers absentBuffers(absent), ordinaryBuffers(ordinary),
		largeBuffers(large), largeAgentBuffers(largeAgent);
	const fiftyoneDegreesWebBotAuthRequest requests[] = {
		absentBuffers.get(), ordinaryBuffers.get(), largeBuffers.get(),
		largeAgentBuffers.get() };
	const int count = 4;
	fiftyoneDegreesWebBotAuthResult results[count];
	bool okay[count], has[count], hasOkay[count];
	void *(FIFTYONE_DEGREES_CALL_CONV *before)(size_t) = fiftyoneDegreesMalloc;
	fiftyoneDegreesMalloc = noMemory;
	for (int i = 0; i < count; i++) {
		EXCEPTION_CREATE;
		fiftyoneDegreesWebBotAuthEvaluate(
			&requests[i], nullptr, corpusNow, &results[i], exception);
		okay[i] = EXCEPTION_OKAY;
		EXCEPTION_CLEAR;
		has[i] = fiftyoneDegreesWebBotAuthHasSignature(
			requests[i].signature.text,
			requests[i].signature.length,
			requests[i].signatureInput.text,
			requests[i].signatureInput.length,
			exception);
		hasOkay[i] = EXCEPTION_OKAY;
	}
	fiftyoneDegreesMalloc = before;
	for (int i = 0; i < count; i++) {
		EXPECT_EQ(has[i], results[i].carriesSignature) << i;
	}
	EXPECT_FALSE(has[0]);
	EXPECT_TRUE(has[1]);
	EXPECT_FALSE(has[2]);
	EXPECT_TRUE(has[3]);
	EXPECT_TRUE(hasOkay[0]);
	EXPECT_TRUE(hasOkay[1]);
	EXPECT_TRUE(hasOkay[3]);
	EXPECT_TRUE(okay[0]);
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_NO_SIGNATURE,
		results[0].reason);
	EXPECT_TRUE(okay[1]);
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_DIRECTORY_UNAVAILABLE,
		results[1].reason);
	EXPECT_TRUE(results[1].carriesSignature);
#ifndef FIFTYONE_DEGREES_EXCEPTIONS_DISABLED
	EXPECT_FALSE(okay[2]);
	EXPECT_FALSE(okay[3]);
	EXPECT_FALSE(hasOkay[2]);
#endif
	for (int i = 2; i < count; i++) {
		EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_UNVERIFIED,
			results[i].status);
		EXPECT_EQ(nullptr, results[i].keyId.text);
		EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_NO_VALUE_NOT_CARRIED,
			results[i].keyId.noValue);
	}
	EXPECT_TRUE(hasSignature(large));
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_DIRECTORY_UNAVAILABLE,
		evaluate(large).reason);
}

// Checks what is true of every answer, whatever the headers hold.
static void checkAnswer(const WebBotAuthCase &item) {
	const RequestBuffers buffers(item);
	const fiftyoneDegreesWebBotAuthRequest request = buffers.get();
	fiftyoneDegreesWebBotAuthResult result;
	EXCEPTION_CREATE;
	fiftyoneDegreesWebBotAuthEvaluate(
		&request, &item.options, item.now, &result, exception);
	EXPECT_TRUE(EXCEPTION_OKAY);
	EXPECT_EQ(fiftyoneDegreesWebBotAuthReasonGetStatus(result.reason),
		result.status);
	EXPECT_NE(FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_VERIFIED, result.status);
	EXPECT_NE(FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_TIMEOUT, result.status);
	EXPECT_NE(FIFTYONE_DEGREES_WEB_BOT_AUTH_STATUS_ABSENT, result.status);
	EXPECT_LE(result.checkedCount, (uint32_t)
		FIFTYONE_DEGREES_WEB_BOT_AUTH_MAX_SIGNATURES_CHECKED);
	EXPECT_EQ(hasSignature(item), result.carriesSignature);
	for (int i = 0; i < FIFTYONE_DEGREES_WEB_BOT_AUTH_PROPERTY_COUNT; i++) {
		bool hasValue = false;
		EXPECT_NE("", propertyText(
			result, (fiftyoneDegreesWebBotAuthProperty)i, &hasValue));
	}
}

/*
 * Headers cut short at every place, with every byte changed, and of random
 * bytes and random pieces of headers, all give an answer.
 */
TEST(WebBotAuth, AnyHeaderContentGivesAnAnswer) {
	vector<WebBotAuthCase> cases;
	for (const WebBotAuthCase &item : readCorpus()) {
		// Those with a parity case for each outcome are enough here.
		if (item.hasSignature && item.hasSignatureInput && (
			item.name.compare(0, 8, "outcome-") == 0 ||
			item.name.compare(0, 8, "several-") == 0 ||
			item.name.compare(0, 7, "string-") == 0 ||
			item.name.compare(0, 7, "repeat-") == 0)) {
			cases.push_back(item);
		}
	}
	ASSERT_FALSE(cases.empty());
	const string special("\0\x01\t \"\\();,:=?*-.9az@\x7f\x80\xff", 24);
	std::mt19937 random(292);
	for (const WebBotAuthCase &original : cases) {
		WebBotAuthCase item = original;
		string *headers[] = {
			&item.signature, &item.signatureInput, &item.part[0] };
		for (string *header : headers) {
			const string whole = *header;
			for (size_t i = 0; i < whole.size(); i++) {
				*header = whole.substr(0, i);
				checkAnswer(item);
				*header = whole;
				(*header)[i] = special[random() % special.size()];
				checkAnswer(item);
			}
			*header = whole;
		}
	}
	const vector<string> pieces = {
		"sig1=", "b=", "(", ")", "\"@authority\"", "\"signature-agent\"",
		";key=\"sig1\"", ";key=\"b\"", ";tag=\"web-bot-auth\"",
		";created=1735689600", ";expires=1735693200", ";keyid=\"k\"", ", ",
		" ", ":AAAA:", "\"https://agent.example\"", ";type=cimd", "\"data:",
		"-", "0", "1.5", "?1", "\"host\"", "\"@target-uri\"", ";", "=" };
	for (int i = 0; i < 20000; i++) {
		WebBotAuthCase item = passing();
		for (string *header :
			{ &item.signature, &item.signatureInput, &item.part[0] }) {
			if (random() % 3 == 0) {
				continue;
			}
			const bool bytes = random() % 4 == 0;
			header->clear();
			for (size_t j = random() % 24; j > 0; j--) {
				if (bytes) {
					header->push_back((char)(random() % 256));
				}
				else {
					*header += pieces[random() % pieces.size()];
				}
			}
		}
		checkAnswer(item);
	}
}

#ifndef FIFTYONE_DEGREES_NO_THREADING
/*
 * Any number of threads evaluate at once, and each gets the answer for its own
 * request.
 */
TEST(WebBotAuth, ManyThreads) {
	const vector<WebBotAuthCase> cases = readCorpus();
	vector<int> wrong(8, 0);
	vector<std::thread> threads;
	for (size_t t = 0; t < wrong.size(); t++) {
		threads.emplace_back([&cases, &wrong, t]() {
			for (size_t i = 0; i < cases.size() * 4; i++) {
				const WebBotAuthCase &item = cases[(i + t * 37) % cases.size()];
				const RequestBuffers buffers(item);
				const fiftyoneDegreesWebBotAuthRequest request =
					buffers.get();
				fiftyoneDegreesWebBotAuthResult result;
				EXCEPTION_CREATE;
				fiftyoneDegreesWebBotAuthEvaluate(
					&request, &item.options, item.now, &result, exception);
				wrong[t] += item.values[1] !=
					fiftyoneDegreesWebBotAuthReasonGetText(result.reason);
			}
		});
	}
	for (std::thread &thread : threads) {
		thread.join();
	}
	EXPECT_EQ(vector<int>(wrong.size(), 0), wrong);
}
#endif

/*
 * In C++ an empty header is present, and a missing one is not. The two headers
 * passed as strings say the same of IsCrawler either way.
 */
TEST(WebBotAuth, EmptyHeaderIsPresentInCpp) {
	using namespace FiftyoneDegrees::DeviceDetection;
	const string empty;
	::WebBotAuthCase item = passing();
	FiftyoneDegrees::DeviceDetection::WebBotAuthRequest request;
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_NO_SIGNATURE,
		WebBotAuth::evaluate(request, corpusNow).getReason());
	request.signature = &empty;
	request.signatureInput = &empty;
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_MALFORMED,
		WebBotAuth::evaluate(request, corpusNow).getReason());
	request.signature = &item.signature;
	request.signatureInput = &item.signatureInput;
	request.signatureAgent = &item.part[0];
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_COMPONENT_UNAVAILABLE,
		WebBotAuth::evaluate(request, corpusNow).getReason());
	request.host = &item.part[1];
	const FiftyoneDegrees::DeviceDetection::WebBotAuthResult result =
		WebBotAuth::evaluate(request, corpusNow);
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REASON_DIRECTORY_UNAVAILABLE,
		result.getReason());
	EXPECT_EQ(FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_INVALID_PROPERTY,
		result.getValueAsString("IsCrawler").getNoValueReason());
	EXPECT_FALSE(WebBotAuth::hasSignature(empty, empty));
	EXPECT_FALSE(WebBotAuth::hasSignature(empty, item.signatureInput));
	EXPECT_FALSE(WebBotAuth::hasSignature(item.signature, empty));
}

/*
 * A Signature-Input member is the covered components as an Inner List, with
 * the signature parameters on it (RFC 9421 section 4.1), and tag is one of
 * those parameters (draft-ietf-webbotauth-httpsig-protocol-01 section 5.2).
 * So the tag counts only on an Inner List.
 */
static bool inputCounts(const char *input) {
	return FiftyoneDegrees::DeviceDetection::WebBotAuth::hasSignature(
		"sig1=:AAAA:", input);
}

TEST(WebBotAuth, BareItemWithTagDoesNotCount) {
	EXPECT_FALSE(inputCounts("sig1=?1;tag=\"web-bot-auth\""));
}

TEST(WebBotAuth, InnerListWithTagCounts) {
	EXPECT_TRUE(inputCounts("sig1=(\"@authority\");tag=\"web-bot-auth\""));
}

TEST(WebBotAuth, TagAsTokenDoesNotCount) {
	// The tag parameter is a String (RFC 9421 section 2.3).
	EXPECT_FALSE(inputCounts("sig1=(\"@authority\");tag=web-bot-auth"));
}

TEST(WebBotAuth, InnerListWithoutTagDoesNotCount) {
	EXPECT_FALSE(inputCounts("sig1=(\"@authority\")"));
}

/*
 * A Signature member's value is the signature, a Byte Sequence (RFC 9421
 * section 4.2), so a member of any other kind is no signature for its label.
 */
TEST(WebBotAuth, SignatureMustBeByteSequence) {
	const char input[] = "sig1=(\"@authority\");tag=\"web-bot-auth\"";
	EXPECT_TRUE(FiftyoneDegrees::DeviceDetection::WebBotAuth::hasSignature(
		"sig1=:AAAA:", input));
	EXPECT_FALSE(FiftyoneDegrees::DeviceDetection::WebBotAuth::hasSignature(
		"sig1=?1", input));
	EXPECT_FALSE(FiftyoneDegrees::DeviceDetection::WebBotAuth::hasSignature(
		"sig1=abc", input));
}

/*
 * A component identifier that occurs twice in a signature input fails
 * verification (RFC 9421 section 2.1). The check reads the headers and does
 * not verify the signature, so the request still counts.
 */
TEST(WebBotAuth, RepeatedComponentIdentifierCounts) {
	EXPECT_TRUE(inputCounts(
		"sig1=(\"@method\" \"@method\");tag=\"web-bot-auth\""));
}

/*
 * A header value is a byte range, so nothing past its length is read, and
 * the value needs no terminating NUL.
 */
TEST(WebBotAuth, ReadsOnlyTheLengthGiven) {
	EXCEPTION_CREATE;
	const char signature[] = "sig1=:AAAA:, broken(";
	const char input[] = "sig1=();tag=\"web-bot-auth\"trailing";
	EXPECT_TRUE(fiftyoneDegreesWebBotAuthHasSignature(
		signature, strlen("sig1=:AAAA:"),
		input, strlen("sig1=();tag=\"web-bot-auth\""),
		exception));
	EXPECT_FALSE(fiftyoneDegreesWebBotAuthHasSignature(
		signature, strlen(signature),
		input, strlen("sig1=();tag=\"web-bot-auth\""),
		exception));
	EXCEPTION_THROW;
}

/*
 * Headers far longer than any agent sends, and with many more members than
 * are held without an allocation, are read in full. The tagged member is
 * last in Signature-Input and first in Signature, so it is found only once
 * both are read and sorted.
 */
TEST(WebBotAuth, LongValuesAndManyMembers) {
	const int members = 2000;
	const string nonce(4096, 'n');
	string signature = "tagged=:AAAA:";
	string input;
	for (int i = 0; i < members; i++) {
		string label = "m" + std::to_string(i);
		signature += ", " + label + "=:AAAA:";
		input += label + "=(\"@authority\");nonce=\"" + nonce + "\", ";
	}
	input += "tagged=();tag=\"web-bot-auth\"";
	EXPECT_TRUE(FiftyoneDegrees::DeviceDetection::WebBotAuth::hasSignature(
		signature, input));

	// The same with the tagged member missing from Signature.
	string notSigned = signature.substr(strlen("tagged=:AAAA:, "));
	EXPECT_FALSE(FiftyoneDegrees::DeviceDetection::WebBotAuth::hasSignature(
		notSigned, input));

	// And with one byte that can't be read at the very end.
	EXPECT_FALSE(FiftyoneDegrees::DeviceDetection::WebBotAuth::hasSignature(
		signature, input + "\x01"));
}

/*
 * IsCrawler as Hash results give it, for a desktop Chrome request, with and
 * without a Web Bot Auth signature.
 */
class WebBotAuthHashTests : public Base {
public:
	// Base's leak check compares the heap at its TearDown with the heap at
	// its SetUp, so the fixture makes everything it holds after Base's
	// SetUp, and frees it before Base's TearDown: the data file path, the
	// cases read from the corpus, and the manager.
	void SetUp() {
		Base::SetUp();
		for (int i = 0; i < _HashFileNamesLength && dataFilePath.empty();
			i++) {
			dataFilePath = GetFilePath(_dataFolderName, _HashFileNames[i]);
		}
		cases = readCorpus();
		init(nullptr);
	}

	void TearDown() {
		if (initialized) {
			ResourceManagerFree(&manager);
			initialized = false;
		}
		vector<WebBotAuthCase>().swap(cases);
		string().swap(dataFilePath);
		Base::TearDown();
	}

protected:
	void init(const char *required) {
		EXCEPTION_CREATE;
		if (initialized) {
			ResourceManagerFree(&manager);
			// Not freed again where the next one cannot be made.
			initialized = false;
		}
		PropertiesRequired properties = PropertiesDefault;
		properties.string = required;
		ConfigHash config = HashDefaultConfig;
		HashInitManagerFromFile(
			&manager,
			&config,
			&properties,
			dataFilePath.c_str(),
			exception);
		EXCEPTION_THROW;
		initialized = true;
	}

	// Results for a desktop Chrome request, with any further evidence.
	ResultsHash *detect(
		uint32_t overridesCapacity,
		EvidenceKeyValuePairArray *evidence) {
		EXCEPTION_CREATE;
		ResultsHash *results = ResultsHashCreate(&manager, overridesCapacity);
		ResultsHashFromEvidence(results, evidence, exception);
		EXCEPTION_THROW;
		return results;
	}

	EvidenceKeyValuePairArray *desktopChromeEvidence(uint32_t more) {
		EvidenceKeyValuePairArray *evidence = EvidenceCreate(1 + more);
		EvidenceAddString(
			evidence,
			FIFTYONE_DEGREES_EVIDENCE_HTTP_HEADER_STRING,
			"User-Agent",
			desktopChrome);
		return evidence;
	}

	static string value(ResultsHash *results, const char *property) {
		EXCEPTION_CREATE;
		char buffer[1024] = "";
		ResultsHashGetValuesString(
			results, property, buffer, sizeof(buffer), (char*)",",
			exception);
		EXCEPTION_THROW;
		return string(buffer);
	}

	// The JSON of every property, in a buffer grown until it fits.
	static string json(ResultsHash *results) {
		EXCEPTION_CREATE;
		vector<char> buffer(jsonBufferBytes, '\0');
		size_t length = ResultsHashGetValuesJson(
			results, buffer.data(), buffer.size(), exception);
		EXCEPTION_THROW;
		if (length >= buffer.size()) {
			buffer.assign(length + 1, '\0');
			ResultsHashGetValuesJson(
				results, buffer.data(), buffer.size(), exception);
			EXCEPTION_THROW;
		}
		return string(buffer.data());
	}

	// Whether IsCrawler has values, at the index Web Bot Auth gives, which
	// works whether or not the data set has IsCrawler.
	static bool isCrawlerHasValues(ResultsHash *results) {
		EXCEPTION_CREATE;
		int index = WebBotAuthGetRequiredPropertyIndex(&results->b);
		bool result = ResultsHashGetHasValues(results, index, exception);
		EXCEPTION_THROW;
		return result;
	}

	// Applies the case to fresh results, and gives what the check returned.
	bool apply(const WebBotAuthCase &item, ResultsHash *results) {
		EXCEPTION_CREATE;
		bool result = WebBotAuthSetIsCrawlerFromHeaders(
			&results->b,
			item.hasSignature ? item.signature.data() : nullptr,
			item.signature.size(),
			item.hasSignatureInput ? item.signatureInput.data() : nullptr,
			item.signatureInput.size(),
			exception);
		EXCEPTION_THROW;
		return result;
	}

	vector<WebBotAuthCase> casesStartingWith(const string &prefix) {
		vector<WebBotAuthCase> found;
		for (const WebBotAuthCase &item : cases) {
			if (item.name.compare(0, prefix.size(), prefix) == 0) {
				found.push_back(item);
			}
		}
		return found;
	}

	// The case that a fetched key verifies, which every test that needs one
	// signature uses.
	WebBotAuthCase verified() {
		vector<WebBotAuthCase> found = casesStartingWith("outcome-verified");
		if (found.empty()) {
			ADD_FAILURE() << "The corpus has no outcome-verified case.";
			return WebBotAuthCase();
		}
		return found[0];
	}

	// Whether the data set has an IsCrawler property. The Lite file has not.
	bool dataHasIsCrawler() {
		DataSetHash *dataSet = (DataSetHash*)DataSetGet(&manager);
		bool has = PropertiesGetAvailableIndexFromName(
			dataSet->b.b.available, isCrawler) >= 0;
		DataSetHashRelease(dataSet);
		return has;
	}

	// IsCrawler as a string for a desktop Chrome with no signature: False
	// where the data set has IsCrawler, and no value where it has not.
	string unsignedIsCrawler() {
		return dataHasIsCrawler() ? "False" : "";
	}

	vector<string> overridableNames() {
		vector<string> names;
		DataSetHash *dataSet = (DataSetHash*)DataSetGet(&manager);
		for (uint32_t i = 0; dataSet->b.b.overridable != nullptr &&
			i < dataSet->b.b.overridable->count; i++) {
			names.push_back(string(STRING(
				dataSet->b.b.overridable->items[i]
					.available->name.data.ptr)));
		}
		DataSetHashRelease(dataSet);
		return names;
	}

	string dataFilePath;
	ResourceManager manager;
	bool initialized = false;
	vector<WebBotAuthCase> cases;
};

/*
 * A desktop Chrome request with a signature that counts gives IsCrawler
 * True through every way of getting a value, for a header set of each outcome
 * that the specification sets it for.
 */
TEST_F(WebBotAuthHashTests, SignedDesktopChromeIsCrawler) {
	vector<WebBotAuthCase> outcomes = casesStartingWith("outcome-");
	EXPECT_GE(outcomes.size(), (size_t)4) <<
		"The corpus should hold a case for each outcome.";
	for (const WebBotAuthCase &item : outcomes) {
		ASSERT_TRUE(item.expected) << item.name;
		EvidenceKeyValuePairArray *evidence = desktopChromeEvidence(0);
		ResultsHash *results = detect(1, evidence);
		EXPECT_EQ(unsignedIsCrawler(), value(results, isCrawler)) <<
			dataFilePath << " should find that a desktop Chrome is no "
			"crawler.";
		EXPECT_TRUE(apply(item, results)) << item.name;
		EXPECT_EQ("True", value(results, isCrawler)) << item.name;
		EXPECT_TRUE(isCrawlerHasValues(results)) << item.name;
		EXPECT_NE(string::npos,
			json(results).find("\"IsCrawler\":\"True\"")) << item.name;
		ResultsHashFree(results);
		EvidenceFree(evidence);
	}
}

/*
 * The same through the C++ engine and wrapper, read as a bool.
 */
TEST_F(WebBotAuthHashTests, SignedDesktopChromeIsCrawlerInCpp) {
	using namespace FiftyoneDegrees;
	const bool hasIsCrawler = dataHasIsCrawler();
	Common::RequiredPropertiesConfig properties;
	DeviceDetection::Hash::ConfigHash config;
	DeviceDetection::Hash::EngineHash engine(
		dataFilePath, &config, &properties);
	DeviceDetection::EvidenceDeviceDetection evidence;
	evidence["header.user-agent"] = desktopChrome;
	const vector<WebBotAuthCase> outcomes = casesStartingWith("outcome-");
	EXPECT_GE(outcomes.size(), (size_t)4) <<
		"The corpus should hold a case for each outcome.";
	for (const WebBotAuthCase &item : outcomes) {
		std::unique_ptr<DeviceDetection::Hash::ResultsHash> results(
			engine.process(&evidence));
		Common::Value<bool> before =
			DeviceDetection::WebBotAuth::getIsCrawler(results.get());
		EXPECT_EQ(hasIsCrawler, before.hasValue()) << item.name;
		if (before.hasValue()) {
			EXPECT_FALSE(*before) << item.name;
		}
		EXPECT_TRUE(DeviceDetection::WebBotAuth::setIsCrawlerFromHeaders(
			results.get(), item.signature, item.signatureInput)) <<
			item.name;
		Common::Value<bool> crawler =
			DeviceDetection::WebBotAuth::getIsCrawler(results.get());
		ASSERT_TRUE(crawler.hasValue()) << item.name;
		EXPECT_TRUE(*crawler) << item.name;
	}
}

/*
 * A request with no signature, and each case that doesn't count, leaves
 * every value as device detection gave it.
 */
TEST_F(WebBotAuthHashTests, NoSignatureIsUnchanged) {
	EvidenceKeyValuePairArray *evidence = desktopChromeEvidence(0);
	ResultsHash *reference = detect(1, evidence);
	string expected = json(reference);
	ResultsHashFree(reference);
	int checked = 0;
	for (const WebBotAuthCase &item : cases) {
		if (item.expected) {
			continue;
		}
		ResultsHash *results = detect(1, evidence);
		EXPECT_FALSE(apply(item, results)) << item.name;
		EXPECT_EQ(unsignedIsCrawler(), value(results, isCrawler)) <<
			item.name;
		EXPECT_EQ(expected, json(results)) << item.name;
		ResultsHashFree(results);
		checked++;
	}
	EXPECT_GT(checked, 0);
	EvidenceFree(evidence);
}

/*
 * A signature sets IsCrawler and changes no other value.
 */
TEST_F(WebBotAuthHashTests, OnlyIsCrawlerChanges) {
	EvidenceKeyValuePairArray *evidence = desktopChromeEvidence(0);
	ResultsHash *reference = detect(1, evidence);
	string expected = json(reference);
	ResultsHashFree(reference);
	size_t at = expected.find("\"IsCrawler\":\"False\"");
	if (at != string::npos) {
		expected.replace(at, strlen("\"IsCrawler\":\"False\""),
			"\"IsCrawler\":\"True\"");
	}
	else {
		// A data set without IsCrawler gives it last.
		ASSERT_FALSE(dataHasIsCrawler());
		expected.insert(expected.size() - 1,
			string(expected.size() > 2 ? "," : "") +
			"\"IsCrawler\":\"True\"");
	}
	ResultsHash *results = detect(1, evidence);
	EXPECT_TRUE(apply(verified(), results));
	EXPECT_EQ(expected, json(results));
	ResultsHashFree(results);
	EvidenceFree(evidence);
}

/*
 * The value always fits, even where the evidence gives a value for every
 * property it can override, and those values all still apply.
 */
TEST_F(WebBotAuthHashTests, FitsWithEveryOverrideFromEvidence) {
	vector<string> names = overridableNames();
	if (names.empty()) {
		SUCCEED() << "The data file offers no properties that evidence can "
			"override, so the list cannot be filled.";
		return;
	}
	vector<string> keys;
	for (const string &name : names) {
		keys.push_back("51D_" + name);
	}
	EvidenceKeyValuePairArray *evidence =
		desktopChromeEvidence((uint32_t)keys.size());
	for (const string &key : keys) {
		EvidenceAddString(
			evidence, FIFTYONE_DEGREES_EVIDENCE_QUERY, key.c_str(), "1");
	}
	ResultsHash *results = detect(1, evidence);
	EXPECT_EQ(names.size(), (size_t)results->b.b.overrides->count) <<
		"The evidence should fill a value for every property it can "
		"override.";
	EXPECT_TRUE(apply(verified(), results));
	EXPECT_EQ("True", value(results, isCrawler));
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		results->b.b.overrides->status);
	ResultsHashFree(results);
	EvidenceFree(evidence);
}

/*
 * Results created with overrides off cannot hold the value, and say so.
 */
TEST_F(WebBotAuthHashTests, OverridesOffIsReported) {
	EvidenceKeyValuePairArray *evidence = desktopChromeEvidence(0);
	ResultsHash *results = detect(0, evidence);
	EXCEPTION_CREATE;
	EXPECT_FALSE(WebBotAuthSetIsCrawler(&results->b, exception));
	EXPECT_TRUE(EXCEPTION_CHECK(
		FIFTYONE_DEGREES_STATUS_INSUFFICIENT_CAPACITY));
	EXPECT_EQ(unsignedIsCrawler(), value(results, isCrawler));

	// The headers carry a signature all the same.
	EXCEPTION_CLEAR;
	const WebBotAuthCase item = verified();
	EXPECT_TRUE(WebBotAuthSetIsCrawlerFromHeaders(
		&results->b,
		item.signature.data(),
		item.signature.size(),
		item.signatureInput.data(),
		item.signatureInput.size(),
		exception));
	EXPECT_TRUE(EXCEPTION_CHECK(
		FIFTYONE_DEGREES_STATUS_INSUFFICIENT_CAPACITY));

	// The C++ results free the C ones. The manager belongs to the fixture, so
	// nothing is freed for it here.
	{
		using namespace FiftyoneDegrees::DeviceDetection;
		using FiftyoneDegrees::Common::StatusCodeException;
		Hash::ResultsHash cppResults(results, shared_ptr<ResourceManager>(
			&manager, [](ResourceManager*) {}));
#ifndef FIFTYONE_DEGREES_EXCEPTIONS_DISABLED
		EXPECT_THROW(WebBotAuth::setIsCrawler(&cppResults), StatusCodeException);
		EXPECT_THROW(
			WebBotAuth::setIsCrawlerFromHeaders(
				&cppResults, item.signature, item.signatureInput),
			StatusCodeException);
#else
		EXPECT_FALSE(WebBotAuth::setIsCrawler(&cppResults));
#endif
	}
	EvidenceFree(evidence);
}

/*
 * Where the caller did not ask for IsCrawler the results still give it once
 * a signature sets it, as the specification has it written into the device
 * data whatever device detection holds.
 */
TEST_F(WebBotAuthHashTests, IsCrawlerNotRequired) {
	init("IsMobile");
	EvidenceKeyValuePairArray *evidence = desktopChromeEvidence(0);
	ResultsHash *results = detect(1, evidence);
	EXPECT_EQ("", value(results, isCrawler));
	EXCEPTION_CREATE;
	EXPECT_TRUE(WebBotAuthSetIsCrawler(&results->b, exception));
	EXPECT_TRUE(EXCEPTION_OKAY);
	EXPECT_EQ("True", value(results, isCrawler));
	ResultsHashFree(results);
	EvidenceFree(evidence);
}

/*
 * Results used for more than one request are reset between them, after
 * which a request with no signature gives IsCrawler as device detection
 * found it.
 */
TEST_F(WebBotAuthHashTests, ResetClearsTheValue) {
	EvidenceKeyValuePairArray *evidence = desktopChromeEvidence(0);
	ResultsHash *results = detect(1, evidence);
	EXPECT_TRUE(apply(verified(), results));
	EXPECT_EQ("True", value(results, isCrawler));
	EXCEPTION_CREATE;
	fiftyoneDegreesOverrideValuesReset(results->b.b.overrides);
	ResultsHashFromEvidence(results, evidence, exception);
	EXCEPTION_THROW;
	EXPECT_EQ(unsignedIsCrawler(), value(results, isCrawler));
	ResultsHashFree(results);
	EvidenceFree(evidence);
}

/*
 * Where the caller names IsCrawler and the data file does not have it, its
 * own required property index gives it as well, and so does the list of every
 * value, which keeps one line for each name.
 */
TEST_F(WebBotAuthHashTests, NamedIsCrawlerNotInDataFile) {
	const string lite = GetFilePath(_dataFolderName, "51Degrees-LiteV4.1.hash");
	if (lite.empty()) {
		SUCCEED() << "The Lite data file, which has no IsCrawler, was not "
			"found, so there is nothing to check.";
		return;
	}
	dataFilePath = lite;
	init("IsMobile,iscrawler,NotAProperty");
	EvidenceKeyValuePairArray *evidence = desktopChromeEvidence(0);
	ResultsHash *results = detect(1, evidence);
	EXCEPTION_CREATE;
	const auto all = [&]() {
		char buffer[64] = "";
		fiftyoneDegreesResultsHashGetValuesStringAllProperties(
			results, buffer, sizeof(buffer), (char*)",", exception);
		return string(buffer);
	};
	const auto byIndex = [&](int index) {
		char buffer[16] = "";
		ResultsHashGetValuesStringByRequiredPropertyIndex(
			results, index, buffer, sizeof(buffer), (char*)",", exception);
		return string(buffer);
	};
	EXPECT_EQ("False\r\r\r", all());
	EXPECT_EQ("", byIndex(1));
	EXPECT_FALSE(ResultsHashGetHasValues(results, 1, exception));
	EXPECT_EQ(nullptr, ResultsHashGetValues(results, 1, exception));
	EXPECT_TRUE(EXCEPTION_OKAY);

	EXPECT_TRUE(apply(verified(), results));
	EXPECT_EQ("False\rTrue\r\r", all());
	EXPECT_EQ("True", byIndex(1));
	EXPECT_EQ("True", byIndex(FIFTYONE_DEGREES_WEB_BOT_AUTH_REQUIRED_INDEX));
	EXPECT_TRUE(ResultsHashGetHasValues(results, 1, exception));
	EXPECT_NE(nullptr, ResultsHashGetValues(results, 1, exception));
	for (const int index : { -1, 2, 3 }) {
		// No property is at any of these.
		EXPECT_FALSE(ResultsHashGetHasValues(results, index, exception)) <<
			index;
	}
	EXPECT_EQ(FIFTYONE_DEGREES_RESULTS_NO_VALUE_REASON_INVALID_PROPERTY,
		fiftyoneDegreesResultsHashGetNoValueReason(
			results,
			FIFTYONE_DEGREES_WEB_BOT_AUTH_REQUIRED_INDEX,
			exception));
	EXPECT_TRUE(EXCEPTION_OKAY);
	ResultsHashFree(results);
	EvidenceFree(evidence);
}

/*
 * The Lite data file has no IsCrawler property. A signed request still gives
 * IsCrawler True, by name, by the index Web Bot Auth gives, in the JSON, and
 * through the C++ results, as the specification has no exception for a file.
 * A request with no signature gives no IsCrawler, as before.
 */
TEST_F(WebBotAuthHashTests, DataFileWithoutIsCrawler) {
	const string lite = GetFilePath(_dataFolderName, "51Degrees-LiteV4.1.hash");
	if (lite.empty()) {
		// The Visual Studio test project builds against a googletest that
		// has no skip, so the test reports why it checked nothing and
		// returns.
		SUCCEED() << "The Lite data file, which has no IsCrawler, was not "
			"found, so there is nothing to check.";
		return;
	}
	dataFilePath = lite;
	init(nullptr);
	EvidenceKeyValuePairArray *evidence = desktopChromeEvidence(0);
	ResultsHash *results = detect(1, evidence);
	DataSetHash *dataSet = (DataSetHash*)results->b.b.dataSet;
	ASSERT_LT(PropertiesGetAvailableIndexFromName(
		dataSet->b.b.available, isCrawler), 0) <<
		"The Lite file was expected to have no IsCrawler property.";
	const int index = WebBotAuthGetRequiredPropertyIndex(&results->b);
	EXPECT_EQ(FIFTYONE_DEGREES_WEB_BOT_AUTH_REQUIRED_INDEX, index);

	// No signature, no IsCrawler.
	EXCEPTION_CREATE;
	string unsignedJson = json(results);
	EXPECT_EQ("", value(results, isCrawler));
	EXPECT_FALSE(ResultsHashGetHasValues(results, index, exception));
	EXPECT_EQ(nullptr, ResultsHashGetValues(results, index, exception));
	EXPECT_TRUE(EXCEPTION_OKAY);
	EXPECT_EQ(string::npos, unsignedJson.find("IsCrawler"));

	// A signature sets it.
	EXPECT_TRUE(apply(verified(), results));
	EXPECT_EQ("True", value(results, isCrawler));
	EXPECT_EQ("True", value(results, "iscrawler"));
	EXPECT_TRUE(ResultsHashGetHasValues(results, index, exception));
	char buffer[16] = "";
	ResultsHashGetValuesStringByRequiredPropertyIndex(
		results, index, buffer, sizeof(buffer), (char*)",", exception);
	EXPECT_STREQ("True", buffer);
	EXPECT_TRUE(EXCEPTION_OKAY);
	string signedJson = json(results);
	EXPECT_EQ(unsignedJson.substr(0, unsignedJson.size() - 1) +
		",\"IsCrawler\":\"True\"}", signedJson) <<
		"Every other value should be unchanged.";

	// The same results used again without a reset keep the value, and
	// reading the evidence again doesn't treat the value as a property.
	ResultsHashFromEvidence(results, evidence, exception);
	EXCEPTION_THROW;
	EXPECT_EQ("True", value(results, isCrawler));
	fiftyoneDegreesOverrideValuesReset(results->b.b.overrides);
	ResultsHashFromEvidence(results, evidence, exception);
	EXCEPTION_THROW;
	EXPECT_EQ("", value(results, isCrawler));
	ResultsHashFree(results);
	EvidenceFree(evidence);

	// And through the C++ engine.
	using namespace FiftyoneDegrees;
	Common::RequiredPropertiesConfig properties;
	DeviceDetection::Hash::ConfigHash config;
	DeviceDetection::Hash::EngineHash engine(lite, &config, &properties);
	DeviceDetection::EvidenceDeviceDetection cppEvidence;
	cppEvidence["header.user-agent"] = desktopChrome;
	std::unique_ptr<DeviceDetection::Hash::ResultsHash> cppResults(
		engine.process(&cppEvidence));
	EXPECT_FALSE(DeviceDetection::WebBotAuth::getIsCrawler(
		cppResults.get()).hasValue());
	const vector<string> namesBefore = cppResults->getProperties();
	EXPECT_FALSE(cppResults->containsProperty(isCrawler));
	EXPECT_FALSE(cppResults->getValueAsBool(isCrawler).hasValue());
	EXPECT_TRUE(DeviceDetection::WebBotAuth::setIsCrawlerFromHeaders(
		cppResults.get(), verified().signature, verified().signatureInput));
	Common::Value<bool> crawler =
		DeviceDetection::WebBotAuth::getIsCrawler(cppResults.get());
	ASSERT_TRUE(crawler.hasValue());
	EXPECT_TRUE(*crawler);

	// Reading by name finds it, as does listing the properties.
	for (const char *name : { "IsCrawler", "iscrawler" }) {
		EXPECT_TRUE(cppResults->containsProperty(name));
		crawler = cppResults->getValueAsBool(name);
		ASSERT_TRUE(crawler.hasValue());
		EXPECT_TRUE(*crawler);
		EXPECT_EQ("True", *cppResults->getValueAsString(name));
		EXPECT_EQ(vector<string>{ "True" }, *cppResults->getValues(name));
	}
	const vector<string> names = cppResults->getProperties();
	EXPECT_EQ(namesBefore.size() + 1, names.size());
	EXPECT_EQ(1, std::count(names.begin(), names.end(), isCrawler));
	EXPECT_TRUE(std::is_sorted(names.begin(), names.end(),
		[](const string &a, const string &b) {
			return StringCompare(a.c_str(), b.c_str()) < 0;
		}));
}
