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

#include <string>
#include <sstream>
#include <iostream>
#include <cstdlib>
#include <cstring>
#include "../../../../src/ipi/EngineIpi.hpp"
#include "ExampleBase.hpp"
#include "../../Base/ExampleBase.h"

// The name every link this example prints carries as its utm_content.
#define FIFTYONE_DEGREES_EXAMPLE_FILE "examples-cpp-ipintelligence-gettingstartedweb.cpp"

using namespace std;
using namespace FiftyoneDegrees::Common;
using namespace FiftyoneDegrees::IpIntelligence;
using namespace FiftyoneDegrees::Examples::IpIntelligence;

/**
@example IpIntelligence/GettingStartedWeb.cpp
Getting started web example of using 51Degrees IP intelligence.

The example is a CGI program. A web server that supports CGI, such as Apache
HTTP Server, IIS or nginx with fcgiwrap, runs it for each request and sends
what it writes to standard output back to the browser. It finds the IP address
of the client from the request, looks it up with the on-premise IP
intelligence engine, and returns a web page showing the properties.

This example is available in full on [GitHub](https://github.com/51Degrees/51degrees-cxx/blob/main/examples/ipi/CPP/IpIntelligence/GettingStartedWeb.cpp).

@include{doc} example-require-datafile-ipi.txt

@include{doc} example-how-to-run-ipi.txt

Under a web server, set the _51DEGREES_IPI_PATH environment variable to the path
of the data file in the server's configuration, such as with SetEnv in Apache.
Run from a console, it finds its data file as the other examples do, and writes
the page for an example IP address.

In detail, the example shows how to:

1. Find the IP address of the client. The web server gives the address the
connection came from in the REMOTE_ADDR environment variable. When the request
passed through a proxy or load balancer, that is the proxy's address, and the
client's is the first one in the X-Forwarded-For header, which the web server
gives in HTTP_X_FORWARDED_FOR. Only trust X-Forwarded-For when a proxy you
control sets it, as a client can send any value.
```
string ip = GettingStartedWeb::clientIp(
	environment("HTTP_X_FORWARDED_FOR"),
	environment("REMOTE_ADDR"));
```

2. Add the address to the evidence and process it with the engine.
```
EvidenceIpi evidence;
evidence["server.client-ip"] = ip;
unique_ptr<ResultsIpi> results(engine->process(&evidence));
```

3. Write each property to the page, encoding anything that came from the
request, as it is not to be trusted.
```
Value<vector<WeightedValue<string>>> value =
	results->getValuesAsWeightedStringList("RegisteredCountry");
```

The engine is created once for each request here, as a CGI program runs once
for each request. A web server module or an embedded server would create the
engine once when it starts and use it for every request, as the engine can be
used by many threads at once.

*/

namespace FiftyoneDegrees {
	namespace Examples {
		namespace IpIntelligence {
			/**
			 * IP Intelligence Getting Started Web Example.
			 */
			class GettingStartedWeb : public ExampleBase {
			public:
				/**
				 * @copydoc ExampleBase::ExampleBase(string)
				 * Standard output is the response, so the data file in use is
				 * reported to standard error.
				 */
				GettingStartedWeb(string dataFilePath)
					: ExampleBase(dataFilePath, FIFTYONE_DEGREES_EXAMPLE_FILE, stderr) {
				};

				/**
				 * The IP address of the client. That is the first address
				 * in X-Forwarded-For when the header has one, as a proxy
				 * adds the address it received the request from, and
				 * otherwise the address the connection came from.
				 * Anyone can send the header, so use it only behind a proxy
				 * you control that sets it, and otherwise only remoteAddr.
				 * @param forwardedFor value of the X-Forwarded-For header,
				 * or an empty string when the request has none
				 * @param remoteAddr address the connection came from, or an
				 * empty string when it is not known
				 * @return the client's IP address, or an empty string when
				 * there is none
				 */
				static string clientIp(
					const string &forwardedFor,
					const string &remoteAddr) {
					istringstream addresses(forwardedFor);
					string address;
					while (getline(addresses, address, ',')) {
						const size_t first = address.find_first_not_of(" \t");
						if (first != string::npos) {
							const size_t last =
								address.find_last_not_of(" \t");
							return address.substr(first, last - first + 1);
						}
					}
					return remoteAddr;
				}

				/**
				 * Encodes text so a web page shows it as it is, rather than
				 * reading it as HTML.
				 * @param text to encode
				 * @return the encoded text
				 */
				static string htmlEncode(const string &text) {
					string encoded;
					for (const char c : text) {
						switch (c) {
						case '&': encoded += "&amp;"; break;
						case '<': encoded += "&lt;"; break;
						case '>': encoded += "&gt;"; break;
						case '"': encoded += "&quot;"; break;
						case '\'': encoded += "&#39;"; break;
						default: encoded += c; break;
						}
					}
					return encoded;
				}

				/**
				 * The CGI response for a request: the Content-Type header, a
				 * blank line, and a web page with the client's IP address and
				 * its properties.
				 * @param forwardedFor value of the X-Forwarded-For header,
				 * or an empty string when the request has none
				 * @param remoteAddr address the connection came from, or an
				 * empty string when it is not known
				 * @return the response
				 */
				string page(
					const string &forwardedFor,
					const string &remoteAddr) const {
					const string ip = clientIp(forwardedFor, remoteAddr);

					// Look up the client's IP address.
					EvidenceIpi evidence;
					evidence["server.client-ip"] = ip;
					const unique_ptr<FiftyoneDegrees::IpIntelligence::ResultsIpi>
						results(
						engine->process(&evidence));

					ostringstream html;
					// A line feed alone, as standard output on Windows writes
					// it as a carriage return and a line feed.
					html << "Content-Type: text/html; charset=utf-8\n\n";
					html << "<!DOCTYPE html>\n"
						"<html lang=\"en\">\n"
						"<head>\n"
						"<meta charset=\"utf-8\">\n"
						"<title>51Degrees IP Intelligence: Getting Started "
						"Web</title>\n"
						"</head>\n"
						"<body>\n"
						"<h1>51Degrees IP Intelligence</h1>\n";
					html << "<p>Client IP address: <b>" << htmlEncode(ip) <<
						"</b></p>\n";
					html << "<p>X-Forwarded-For: " << htmlEncode(forwardedFor) <<
						"<br>\nConnection from: " << htmlEncode(remoteAddr) <<
						"</p>\n";
					html << "<table>\n"
						"<tr><th>Property</th><th>Value</th>"
						"<th>Weight</th></tr>\n";
					const vector<const char*> props {
						"RegisteredName",
						"RegisteredCountry",
						"IpRangeStart",
						"IpRangeEnd",
						"Latitude",
						"Longitude",
						"Areas",
						"AccuracyRadiusMin",
					};
					for (const char *name : props) {
						if (!hasProperty(name)) {
							html << "<tr><td>" << name << "</td><td>" <<
								htmlEncode(needsEnterprise) <<
								"</td><td></td></tr>\n";
							continue;
						}
						FiftyoneDegrees::Common::Value<
							vector<WeightedValue<string>>> value =
							results->getValuesAsWeightedStringList(name);
						if (value.hasValue() == false) {
							html << "<tr><td>" << name << "</td><td>" <<
								htmlEncode(value.getNoValueMessage()) <<
								"</td><td></td></tr>\n";
							continue;
						}
						for (const WeightedValue<string> &w :
							value.getValue()) {
							html << "<tr><td>" << name << "</td><td>" <<
								htmlEncode(w.getValue()) << "</td><td>" <<
								w.getWeight() << "</td></tr>\n";
						}
					}
					html << "</table>\n";

					// On a free data file, say what the Enterprise data file
					// adds and where to ask for a copy. Only the Enterprise
					// data file has the range properties.
					if (!hasProperty("IpRangeStart")) {
						html << "<p>This example is using a free data file. "
							"The Enterprise data file adds the location, "
							"range and connection properties. Contact us for "
							"a copy at\n<a href=\"" << contactUs << "\">" <<
							contactUs << "</a>\n</p>\n";
					}
					html << "</body>\n</html>\n";
					return html.str();
				}

				/**
				 * @copydoc ExampleBase::run
				 * Run by a web server as a CGI program, the request is read
				 * from the environment the server sets. Run from a console,
				 * the page is for an example IP address.
				 */
				void run() override {
					cout << (underWebServer() ?
						page(
							environment("HTTP_X_FORWARDED_FOR"),
							environment("REMOTE_ADDR")) :
						page("", ipv4Address));
				}

				/**
				 * True when a web server runs the example as a CGI program.
				 * A server sets both variables, but one that is set up by hand
				 * can leave out the first.
				 * @return true when there is a request
				 */
				static bool underWebServer() {
					return environment("GATEWAY_INTERFACE").empty() == false ||
						environment("REQUEST_METHOD").empty() == false;
				}

				/**
				 * Finds the data file. Under a web server only the
				 * _51DEGREES_IPI_PATH environment variable names it, because
				 * the arguments can come from the request. From a console it is
				 * the first argument, the environment variable, or the file
				 * found by searching the parent folders.
				 * @param argument the first argument, or NULL when there is
				 * none
				 * @param destination memory to write the path to
				 * @param size of the destination in bytes
				 * @return the status of the search
				 */
				static fiftyoneDegreesStatusCode findDataFile(
					const char *argument,
					char *destination,
					size_t size) {
					const char *fromEnvironment =
						getDataFilePathFromEnvironment();
					if (argument != nullptr && underWebServer() == false) {
						return copyPath(argument, destination, size);
					}
					if (fromEnvironment != nullptr) {
						return copyPath(fromEnvironment, destination, size);
					}
					if (underWebServer()) {
						return FIFTYONE_DEGREES_STATUS_FILE_NOT_FOUND;
					}
					return getFilePath(
						dataDir, dataFileName, destination, size);
				}

				/**
				 * Reports a data file that can't be used. The reason goes to
				 * standard error, which a web server writes to its log, and the
				 * browser is only told that there was an error.
				 * @param status of the data file
				 * @param fileName path or name of the data file
				 */
				static void reportError(
					fiftyoneDegreesStatusCode status,
					const char *fileName) {
					const char *message =
						fiftyoneDegreesStatusGetMessage(status, fileName);
					cerr << message << "\n";
					fiftyoneDegreesFree((void *)message);
					reportErrorPage();
				}

				/**
				 * Tells the browser that there was an error, and nothing about
				 * it. Does nothing from a console.
				 */
				static void reportErrorPage() {
					if (underWebServer()) {
						cout << "Status: 500 Internal Server Error\n"
							"Content-Type: text/plain; charset=utf-8\n\n"
							"The page could not be made. The web server's log "
							"says why.\n";
					}
				}

			private:
				/**
				 * Reads an environment variable. MSVC deprecates getenv, so
				 * _dupenv_s is used there.
				 * @param name of the variable
				 * @return its value, or an empty string when it is not set
				 */
				static string environment(const char *name) {
#ifdef _MSC_VER
					char *value = nullptr;
					size_t size = 0;
					if (_dupenv_s(&value, &size, name) != 0) {
						value = nullptr;
					}
					const string copy = value == nullptr ? "" : value;
					free(value);
					return copy;
#else
					const char *value = getenv(name);
					return value == nullptr ? "" : value;
#endif
				}

				/** Where to ask for the Enterprise data file. */
				static constexpr const char *contactUs =
					"https://51degrees.com/contact-us?utm_source=code&utm_medium=example&utm_campaign=51degrees-cxx&utm_content=examples-cpp-ipintelligence-gettingstartedweb.cpp&utm_term=free-data-file";
			};
		}
	}
}

#ifndef TEST

int main(int argc, char *argv[]) {
	char dataFilePath[FIFTYONE_DEGREES_FILE_MAX_PATH];
	const fiftyoneDegreesStatusCode status = GettingStartedWeb::findDataFile(
		argc > 1 ? argv[1] : nullptr,
		dataFilePath,
		sizeof(dataFilePath));
	if (status != FIFTYONE_DEGREES_STATUS_SUCCESS) {
		if (status == FIFTYONE_DEGREES_STATUS_FILE_NOT_FOUND &&
			GettingStartedWeb::underWebServer()) {
			cerr << "Set the _51DEGREES_IPI_PATH environment variable to the "
				"path of the data file, in the web server's configuration.\n";
		}
		GettingStartedWeb::reportError(status, dataFileName);
		return 1;
	}

	try {
		GettingStartedWeb(dataFilePath).run();
	}
	catch (const StatusCodeException &e) {
		GettingStartedWeb::reportError(e.getCode(), dataFilePath);
		return 1;
	}
	catch (const exception &e) {
		cerr << e.what() << "\n";
		GettingStartedWeb::reportErrorPage();
		return 1;
	}

	// Standard output is the response, so where to find out more goes to
	// standard error. A CGI program does not wait for a key press.
	cout.flush();
	fiftyoneDegreesExampleFindOutMore(stderr, FIFTYONE_DEGREES_EXAMPLE_FILE);

	return 0;
}

#endif
