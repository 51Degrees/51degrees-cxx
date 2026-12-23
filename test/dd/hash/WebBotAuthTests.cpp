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
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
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
 * Each line of the corpus is a case, with tab separated fields: its name,
 * 1 where the request carries a Web Bot Auth signature and 0 where it does
 * not, how the parity check's stand-in key directory answers (key, error or
 * held), the Signature-Agent header the parity check sends (fixture for the
 * one the signature names, none, or a value), and then the Signature and
 * Signature-Input header values. In a value, \\ is a backslash, \t a tab and
 * \xHH the byte HH. <absent> is a header the request does not have and
 * <empty> one with no value. Lines starting # are comments. The expected
 * answers are those of the agent signature element in the .NET Pipeline,
 * except the inner-list-rule and byte-sequence-rule cases and tag-as-token,
 * where RFC 9421 decides, so the corpus is also the parity check between
 * the two.
 */

static const char corpusFolder[] = "test/dd/hash";
static const char corpusFile[] = "WebBotAuthCorpus.txt";
static const char absentValue[] = "<absent>";
static const char emptyValue[] = "<empty>";
static const size_t corpusFields = 6;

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

static vector<string> split(const string &line) {
	vector<string> fields;
	std::stringstream stream(line);
	string field;
	while (std::getline(stream, field, '\t')) {
		fields.push_back(field);
	}
	if (line.empty() == false && line.back() == '\t') {
		fields.push_back("");
	}
	return fields;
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
				&item.signatureInput) == false) {
			ADD_FAILURE() << corpusFile << " line " << number <<
				" cannot be read.";
			continue;
		}
		item.name = fields[0];
		item.expected = fields[1] == "1";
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

	// The case the .NET element verifies, which every test that needs one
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
 * True through every way of getting a value, for each header set the .NET
 * element gives Invalid, Unverified, Timeout or Verified for.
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
	for (const WebBotAuthCase &item : casesStartingWith("outcome-")) {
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
	ResultsHashFree(results);
	EvidenceFree(evidence);
}

/*
 * Where the caller did not ask for IsCrawler the results still give it once
 * a signature sets it, as the .NET element writes it into the device data
 * whatever device detection holds.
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
 * The Lite data file has no IsCrawler property. A signed request still gives
 * IsCrawler True, by name, by the index Web Bot Auth gives, in the JSON and
 * through the C++ results, as the .NET element gives it with the same file.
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
	EXPECT_NE(string::npos, signedJson.find("\"IsCrawler\":\"True\""));
	EXPECT_EQ(unsignedJson.substr(0, unsignedJson.size() - 1),
		signedJson.substr(0, unsignedJson.size() - 1)) <<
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
	EXPECT_TRUE(DeviceDetection::WebBotAuth::setIsCrawlerFromHeaders(
		cppResults.get(), verified().signature, verified().signatureInput));
	Common::Value<bool> crawler =
		DeviceDetection::WebBotAuth::getIsCrawler(cppResults.get());
	ASSERT_TRUE(crawler.hasValue());
	EXPECT_TRUE(*crawler);
}
