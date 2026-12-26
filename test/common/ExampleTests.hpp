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

#ifndef FIFTYONE_DEGREES_EXAMPLE_TESTS_HPP
#define FIFTYONE_DEGREES_EXAMPLE_TESTS_HPP

#include "Base.hpp"

class ExampleTests : public Base {
protected:
	virtual void SetUp();
	virtual void TearDown();

	/**
	 * Names the file an example reads its input from. TearDown deletes it,
	 * however the test ends.
	 * @param name of the file, to which this process's id is added
	 * @return the path to write the input to
	 */
	const string &makeStdinPath(const char *name);

	/** Makes stdin read the file that makeStdinPath named. */
	void readStdinFile();

private:
	void readStdinFrom(const char *path);

	/** The file stdin reads, or empty where the test has none. */
	string stdinPath;
};

#endif
