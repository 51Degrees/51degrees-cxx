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

#include "pch.h"
extern "C" {
#include "../../src/common/memory.h"
}

/**
 * Check that a reader advances to the end of its memory and no further,
 * however far it is asked to go.
 */
TEST(Memory, Advance_StaysInsideTheMemory) {
	byte memory[16] = { 0 };
	fiftyoneDegreesMemoryReader reader;
	reader.startByte = reader.current = memory;
	reader.length = sizeof(memory);
	reader.lastByte = memory + sizeof(memory);
	EXPECT_TRUE(fiftyoneDegreesMemoryAdvance(&reader, 4));
	EXPECT_EQ(memory + 4, reader.current);
	for (size_t tooFar : { sizeof(memory) - 3, SIZE_MAX / 2, SIZE_MAX }) {
		EXPECT_FALSE(fiftyoneDegreesMemoryAdvance(&reader, tooFar)) << tooFar;
		EXPECT_EQ(memory + 4, reader.current) << tooFar;
	}
	EXPECT_TRUE(fiftyoneDegreesMemoryAdvance(&reader, sizeof(memory) - 4));
	EXPECT_EQ(reader.lastByte, reader.current);
	EXPECT_TRUE(fiftyoneDegreesMemoryAdvance(&reader, 0));
	EXPECT_FALSE(fiftyoneDegreesMemoryAdvance(&reader, 1));
}
