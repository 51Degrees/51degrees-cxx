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

#ifndef FIFTYONE_DEGREES_IP_INTELLIGENCE_CONSTANTS_HPP
#define FIFTYONE_DEGREES_IP_INTELLIGENCE_CONSTANTS_HPP

const static char _dataFolderName[] = "data/ip-intelligence";

static const char* const _IpiFileNames[] = {"51Degrees-EnterpriseIpiV41.ipi", "51Degrees-LiteV41.ipi"};

const static int _IpiFileNamesLength = 2;

/**
 * The data files of a test that holds two copies of the data at once with a
 * config that holds the whole file in memory. Off Windows, two copies of the
 * Enterprise file need more memory than a 16 GB runner has, so such a test
 * loads the Lite file, and a property it does not have is left out.
 */
#ifdef _WIN32
static const char* const _IpiTwoCopiesFileNames[] = {"51Degrees-EnterpriseIpiV41.ipi", "51Degrees-LiteV41.ipi"};
const static int _IpiTwoCopiesFileNamesLength = 2;
#else
static const char* const _IpiTwoCopiesFileNames[] = {"51Degrees-LiteV41.ipi"};
const static int _IpiTwoCopiesFileNamesLength = 1;
#endif

/**
 * The data file a reload from memory loads, on every OS. The reload holds the
 * test's buffer and the engine's copy of it, and then the same again for the
 * new data. Four copies of the Enterprise file need about 31 GB, nearly twice
 * what a 16 GB runner has.
 */
static const char _IpiReloadFromMemoryFileName[] = "51Degrees-LiteV41.ipi";

const static char _IpiProduct[] = "IPIV41";

const static char _evidenceFileName[] = "evidence.yml";

/**
 * Calls the callback with the IP address of each record of a YAML evidence
 * file. Defined in examples/ipi/Base/ExampleBase.c, and declared here for
 * the tests that do not include the examples' header, which also defines
 * short names for the C types.
 */
extern "C" void fiftyoneDegreesEvidenceFileIterate(
	const char *fileName,
	char *buffer,
	int length,
	void *state,
	void(*callback)(const char*, void *));

static const char* const _fileTypes[] = {"Enterprise", "Lite"};

#endif
