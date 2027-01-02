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

/**
 * @file ExampleCPPGettingStartedWebTests.cpp
 * @brief Tests the Getting Started Web example, which the IP Intelligence
 * specification's required examples list. It must find the IP address of the
 * client from the request, taking it from X-Forwarded-For where a proxy set
 * it, process it with the IP Intelligence engine, and show the properties in
 * a web page.
 */

#include "ExampleIpIntelligenceTests.hpp"
#include "../common/EnvironmentVariable.hpp"
#include "../../examples/ipi/CPP/IpIntelligence/GettingStartedWeb.cpp"

// The first address in X-Forwarded-For is the client, and the ones after it
// are the proxies the request passed through.
TEST(ExampleCPPGettingStartedWeb, ClientIp_FirstForwardedFor) {
	EXPECT_EQ("203.0.113.7", GettingStartedWeb::clientIp(
		" 203.0.113.7 , 198.51.100.1", "192.0.2.1"));
	EXPECT_EQ("2001:db8::1", GettingStartedWeb::clientIp(
		"2001:db8::1", "192.0.2.1"));
}

// With no X-Forwarded-For, or one with no address in it, the client is the
// address the connection came from.
TEST(ExampleCPPGettingStartedWeb, ClientIp_RemoteAddr) {
	EXPECT_EQ("192.0.2.1", GettingStartedWeb::clientIp("", "192.0.2.1"));
	EXPECT_EQ("192.0.2.1", GettingStartedWeb::clientIp(" , ", "192.0.2.1"));
}

// With neither, there is no address.
TEST(ExampleCPPGettingStartedWeb, ClientIp_None) {
	EXPECT_EQ("", GettingStartedWeb::clientIp("", ""));
}

// The headers come from the client, so the page encodes them before it shows
// them.
TEST(ExampleCPPGettingStartedWeb, HtmlEncode) {
	EXPECT_EQ("&lt;b&gt;&amp;&quot;&#39;",
		GettingStartedWeb::htmlEncode("<b>&\"'"));
	EXPECT_EQ("192.0.2.1", GettingStartedWeb::htmlEncode("192.0.2.1"));
}

// Sets an environment variable for one test, and puts back what was there.
class WebVariable {
public:
	WebVariable(const char *variableName, const char *value)
		: name(variableName) {
		wasSet = readEnvironmentVariable(variableName, before);
		set(value);
	}
	~WebVariable() { set(wasSet ? before.c_str() : ""); }
	WebVariable(const WebVariable &) = delete;
	WebVariable &operator=(const WebVariable &) = delete;
private:
	// An empty value removes the variable, as it always does on Windows.
	void set(const char *value) const {
#ifdef _WIN32
		_putenv_s(name, value);
#else
		if (value[0] == '\0') {
			unsetenv(name);
		}
		else {
			setenv(name, value, 1);
		}
#endif
	}
	const char *name;
	std::string before;
	bool wasSet;
};

// From a console the first argument names the data file, before the
// environment variable does.
TEST(ExampleCPPGettingStartedWeb, DataFile_Console) {
	WebVariable gateway("GATEWAY_INTERFACE", "");
	WebVariable method("REQUEST_METHOD", "");
	WebVariable path("_51DEGREES_IPI_PATH", "environment.ipi");
	char found[FIFTYONE_DEGREES_FILE_MAX_PATH];
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		GettingStartedWeb::findDataFile("argument.ipi", found, sizeof(found)));
	EXPECT_STREQ("argument.ipi", found);
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
		GettingStartedWeb::findDataFile(nullptr, found, sizeof(found)));
	EXPECT_STREQ("environment.ipi", found);
}

// Under a web server only the environment variable names the data file.
TEST(ExampleCPPGettingStartedWeb, DataFile_WebServer) {
	WebVariable gateway("GATEWAY_INTERFACE", "CGI/1.1");
	char found[FIFTYONE_DEGREES_FILE_MAX_PATH];
	{
		WebVariable path("_51DEGREES_IPI_PATH", "environment.ipi");
		EXPECT_EQ(FIFTYONE_DEGREES_STATUS_SUCCESS,
			GettingStartedWeb::findDataFile(
				"argument.ipi", found, sizeof(found)));
		EXPECT_STREQ("environment.ipi", found);
	}
	WebVariable path("_51DEGREES_IPI_PATH", "");
	EXPECT_EQ(FIFTYONE_DEGREES_STATUS_FILE_NOT_FOUND,
		GettingStartedWeb::findDataFile("argument.ipi", found, sizeof(found)));
}

// The browser is told there was an error, and the log is told why.
TEST(ExampleCPPGettingStartedWeb, ReportError_WebServer) {
	WebVariable gateway("GATEWAY_INTERFACE", "CGI/1.1");
	testing::internal::CaptureStdout();
	testing::internal::CaptureStderr();
	GettingStartedWeb::reportError(
		FIFTYONE_DEGREES_STATUS_FILE_NOT_FOUND, "missing.ipi");
	const std::string logged = testing::internal::GetCapturedStderr();
	const std::string page = testing::internal::GetCapturedStdout();
	EXPECT_NE(std::string::npos, logged.find("missing.ipi")) << logged;
	EXPECT_EQ(0u, page.find("Status: 500")) << page;
	EXPECT_NE(std::string::npos, page.find("\n\n")) << page;
	EXPECT_EQ(std::string::npos, page.find("missing.ipi")) << page;
}

// From a console there is no browser to tell.
TEST(ExampleCPPGettingStartedWeb, ReportError_Console) {
	WebVariable gateway("GATEWAY_INTERFACE", "");
	WebVariable method("REQUEST_METHOD", "");
	testing::internal::CaptureStdout();
	testing::internal::CaptureStderr();
	GettingStartedWeb::reportError(
		FIFTYONE_DEGREES_STATUS_FILE_NOT_FOUND, "missing.ipi");
	const std::string logged = testing::internal::GetCapturedStderr();
	EXPECT_NE(std::string::npos, logged.find("missing.ipi")) << logged;
	EXPECT_EQ("", testing::internal::GetCapturedStdout());
}

// Either variable that a web server sets says there is a request.
TEST(ExampleCPPGettingStartedWeb, UnderWebServer) {
	WebVariable gateway("GATEWAY_INTERFACE", "");
	WebVariable method("REQUEST_METHOD", "");
	EXPECT_FALSE(GettingStartedWeb::underWebServer());
	{
		WebVariable set("GATEWAY_INTERFACE", "CGI/1.1");
		EXPECT_TRUE(GettingStartedWeb::underWebServer());
	}
	WebVariable set("REQUEST_METHOD", "GET");
	EXPECT_TRUE(GettingStartedWeb::underWebServer());
}

class ExampleCPPTestGettingStartedWeb : public ExampleIpIntelligenceTest {
protected:
	/**
	 * True when the test can run. The example opens the data file with the
	 * default configuration, which reads from the file.
	 */
	bool canRun() {
		return fiftyoneDegreesCollectionGetIsMemoryOnly() == false;
	}
};

// The page is a CGI response: a Content-Type header, a blank line and an
// HTML page that names the client's address and each property.
TEST_F(ExampleCPPTestGettingStartedWeb, Page) {
	if (canRun() == false) {
		return;
	}
	SKIP_WITHOUT_DATA_FILE();
	GettingStartedWeb example(dataFilePath);
	const std::string page = example.page(
		ExampleBase::ipv4Address, "127.0.0.1");
	EXPECT_EQ(0u, page.find("Content-Type: text/html; charset=utf-8\n\n"))
		<< page;
	EXPECT_NE(std::string::npos, page.find(
		std::string("Client IP address: <b>") + ExampleBase::ipv4Address +
		"</b>")) << page;
	EXPECT_EQ(std::string::npos, page.find(
		"Client IP address: <b>127.0.0.1</b>")) << page;
	// The free and the Enterprise data files both have this country for it.
	EXPECT_NE(std::string::npos, page.find(
		"<tr><td>RegisteredCountry</td><td>CN</td>")) << page;
	EXPECT_NE(std::string::npos, page.find("</html>")) << page;

	// Only a free data file lacks the properties the example marks as needing
	// the Enterprise data file, and only there does the page say where to ask
	// for a copy.
	const bool enterprise =
		dataFilePath.find("Enterprise") != std::string::npos;
	EXPECT_EQ(enterprise, page.find(ExampleBase::needsEnterprise) ==
		std::string::npos) << page;
	EXPECT_EQ(enterprise, page.find("utm_term=free-data-file") ==
		std::string::npos) << page;
}

// A header that is not an address is shown encoded, and the page is still
// made.
TEST_F(ExampleCPPTestGettingStartedWeb, Page_EncodesTheRequest) {
	if (canRun() == false) {
		return;
	}
	SKIP_WITHOUT_DATA_FILE();
	GettingStartedWeb example(dataFilePath);
	const std::string page = example.page("<script>", "127.0.0.1");
	EXPECT_EQ(std::string::npos, page.find("<script>")) << page;
	EXPECT_NE(std::string::npos, page.find(
		"Client IP address: <b>&lt;script&gt;</b>")) << page;
	EXPECT_NE(std::string::npos, page.find("</html>")) << page;
}

// Run as a CGI program, the example reads the request from the environment
// the web server sets.
TEST_F(ExampleCPPTestGettingStartedWeb, Run_WebServer) {
	if (canRun() == false) {
		return;
	}
	SKIP_WITHOUT_DATA_FILE();
	WebVariable gateway("GATEWAY_INTERFACE", "CGI/1.1");
	WebVariable forwardedFor("HTTP_X_FORWARDED_FOR", "203.0.113.7");
	WebVariable remoteAddr("REMOTE_ADDR", "192.0.2.1");
	testing::internal::CaptureStdout();
	{
		GettingStartedWeb example(dataFilePath);
		example.run();
	}
	const std::string output = testing::internal::GetCapturedStdout();
	EXPECT_NE(std::string::npos, output.find(
		"Client IP address: <b>203.0.113.7</b>")) << output;
	EXPECT_NE(std::string::npos, output.find(
		"Connection from: 192.0.2.1")) << output;
}

// Run from a console, with no request, it shows the page for an example
// address.
TEST_F(ExampleCPPTestGettingStartedWeb, Run_Console) {
	if (canRun() == false) {
		return;
	}
	SKIP_WITHOUT_DATA_FILE();
	WebVariable gateway("GATEWAY_INTERFACE", "");
	WebVariable method("REQUEST_METHOD", "");
	testing::internal::CaptureStdout();
	{
		GettingStartedWeb example(dataFilePath);
		example.run();
	}
	const std::string output = testing::internal::GetCapturedStdout();
	EXPECT_EQ(0u, output.find("Content-Type: text/html")) << output;
	EXPECT_NE(std::string::npos, output.find(std::string(
		"Client IP address: <b>") + ExampleBase::ipv4Address)) << output;
	EXPECT_NE(std::string::npos, output.find("</html>")) << output;
}
