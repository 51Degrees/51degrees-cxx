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

/**
 * @file IpiValueTextAllocationTests.cpp
 * @brief Makes the string that takes a value's text fail to allocate when the
 * text is too long for the buffer on the stack and so is held on the heap. A
 * reader must throw std::bad_alloc and leave nothing allocated.
 */

#include <cstdlib>
#include <functional>
#include <memory>
#include <new>
#include <sstream>
#include <string>
#include "Constants.hpp"
#include "../common/Base.hpp"
#include "../../src/ipi/EngineIpi.hpp"
#include "../../src/ipi/fiftyone.h"

using std::string;
namespace Ipi = FiftyoneDegrees::IpIntelligence;

/** The first, the step and the last of the IPv4 spread. */
static const int textAllocationIpv4First = 1;
static const int textAllocationIpv4Step = 4;
static const int textAllocationIpv4Last = 223;

/** IPv6 addresses in regions the IPv4 spread does not reach. */
static const char* textAllocationIpv6Addresses[] = {
	"2400:cb00::1",
	"2600:1f18::1",
	"2804:14c::1",
	"2a01:4f8::1",
	"2c0f:fb50::1",
};

/** Set to make the next C allocation fail the next C++ allocation. */
static thread_local bool failAfterNextMalloc = false;

/** Set to make the next C++ allocation throw std::bad_alloc. */
static thread_local bool failNextNew = false;

static void* FIFTYONE_DEGREES_CALL_CONV failingMalloc(size_t size) {
	void* const memory = fiftyoneDegreesMemoryTrackingMalloc(size);
	if (failAfterNextMalloc) {
		failAfterNextMalloc = false;
		failNextNew = true;
	}
	return memory;
}

void* operator new(size_t size) {
	if (failNextNew) {
		failNextNew = false;
		throw std::bad_alloc();
	}
	void* const memory = malloc(size > 0 ? size : 1);
	if (memory == nullptr) {
		throw std::bad_alloc();
	}
	return memory;
}

/** Replaced too, as its memory is also given to the delete below. */
void* operator new(size_t size, const std::nothrow_t&) noexcept {
	return malloc(size > 0 ? size : 1);
}

void operator delete(void* memory) noexcept {
	free(memory);
}

void operator delete(void* memory, size_t) noexcept {
	free(memory);
}

/** A reader of the text of a property's values. */
struct TextAllocationReader {
	const char* name;
	std::function<void(Ipi::ResultsIpi*, const string&)> read;
};

static const TextAllocationReader textAllocationReaders[] = {
	{ "getValuesAsWeightedStringList",
		[](Ipi::ResultsIpi* results, const string& property) {
			results->getValuesAsWeightedStringList(property);
		} },
	{ "getValuesAsWeightedUTF8StringList",
		[](Ipi::ResultsIpi* results, const string& property) {
			results->getValuesAsWeightedUTF8StringList(property);
		} },
	{ "getValueAsUTF8String",
		[](Ipi::ResultsIpi* results, const string& property) {
			results->getValueAsUTF8String(property);
		} },
	{ "getValuesAsWeightedWKTStringList",
		[](Ipi::ResultsIpi* results, const string& property) {
			results->getValuesAsWeightedWKTStringList(
				property,
				fiftyoneDegreesDefaultWktDecimalPlaces);
		} },
};

class IpiValueTextAllocationTests : public Base {
public:
	void SetUp() override {
		Base::SetUp();
		for (int i = 0; i < _IpiFileNamesLength && dataFilePath.empty(); i++) {
			dataFilePath = GetFilePath(_dataFolderName, _IpiFileNames[i]);
		}
		if (dataFilePath.empty()) {
			GTEST_SKIP() << "No data file was found.";
		}
		// In memory, so reading a value allocates nothing but its text.
		config.setMaxPerformance();
		fiftyoneDegreesSetUpMemoryTracking();
		tracking = true;
		fiftyoneDegreesMalloc = failingMalloc;
		engine = std::make_unique<Ipi::EngineIpi>(
			dataFilePath,
			&config,
			&properties);
	}

	void TearDown() override {
		engine.reset();
		if (tracking) {
			EXPECT_EQ((size_t)0, fiftyoneDegreesUnsetMemoryTracking()) <<
				"Nothing should be left allocated.";
		}
		string().swap(dataFilePath);
		Base::TearDown();
	}

protected:
	string dataFilePath;
	bool tracking = false;
	Ipi::ConfigIpi config;
	FiftyoneDegrees::Common::RequiredPropertiesConfig properties;
	std::unique_ptr<Ipi::EngineIpi> engine;

	/**
	 * Reads every property for the address with each reader, then reads it
	 * again failing the allocation that follows the first C allocation, and
	 * expects the read to leave nothing allocated. Returns the reads that
	 * threw, which are those whose text was held on the heap.
	 */
	int expectNothingLeft(const char* address) {
		int failed = 0;
		std::unique_ptr<Ipi::ResultsIpi> results(engine->process(address));
		for (const string& property : results->getProperties()) {
			for (const TextAllocationReader& reader : textAllocationReaders) {
				// Read once first, so that the results already hold what
				// they make on a first read and the only allocation left is
				// the text's.
				reader.read(results.get(), property);
				const size_t before =
					fiftyoneDegreesMemoryTrackingGetAllocated();
				failAfterNextMalloc = true;
				try {
					reader.read(results.get(), property);
				}
				catch (const std::bad_alloc&) {
					failed++;
				}
				failAfterNextMalloc = false;
				failNextNew = false;
				EXPECT_EQ(before, fiftyoneDegreesMemoryTrackingGetAllocated())
					<< reader.name << " left memory allocated for " <<
					property << " of " << address;
			}
		}
		return failed;
	}
};

TEST_F(IpiValueTextAllocationTests, NothingLeftWhenTheTextCannotBeCopied) {
	int failed = 0;
	for (int a = textAllocationIpv4First; a <= textAllocationIpv4Last;
		a += textAllocationIpv4Step) {
		std::stringstream address;
		address << a << "." << (a * 37) % 256 << "." << (a * 101) % 256 <<
			".1";
		failed += expectNothingLeft(address.str().c_str());
	}
	for (const char* address : textAllocationIpv6Addresses) {
		failed += expectNothingLeft(address);
	}
	if (failed == 0) {
		GTEST_SKIP() << "No value's text in this data file is too long for "
			"the buffer on the stack, so no copy was made to fail.";
	}
	std::cout << failed << " reads were made to fail.\n";
}
