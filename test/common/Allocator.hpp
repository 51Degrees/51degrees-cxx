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

#ifndef FIFTYONE_DEGREES_TEST_ALLOCATOR_HPP
#define FIFTYONE_DEGREES_TEST_ALLOCATOR_HPP

#include "../../src/common/memory.h"

/**
 * Gives the library another pair of methods to allocate and free memory, and
 * puts the ones in use back when it goes out of scope.
 */
class Allocator {
public:
	Allocator(
		fiftyoneDegreesMallocFunction allocate,
		fiftyoneDegreesFreeFunction release) :
		originalMalloc(fiftyoneDegreesMalloc),
		originalFree(fiftyoneDegreesFree) {
		fiftyoneDegreesMalloc = allocate;
		fiftyoneDegreesFree = release;
	}
	~Allocator() {
		fiftyoneDegreesMalloc = originalMalloc;
		fiftyoneDegreesFree = originalFree;
	}
	Allocator(const Allocator&) = delete;
	Allocator& operator=(const Allocator&) = delete;
protected:
	const fiftyoneDegreesMallocFunction originalMalloc;
	const fiftyoneDegreesFreeFunction originalFree;
};

/**
 * Has the library run out of memory after a number of allocations, until it
 * goes out of scope.
 */
class LimitedAllocator : public Allocator {
public:
	LimitedAllocator(int allocations) :
		Allocator(allocate, fiftyoneDegreesFree) {
		remaining = allocations;
		next = originalMalloc;
	}
private:
	static void* FIFTYONE_DEGREES_CALL_CONV allocate(size_t size) {
		return remaining-- > 0 ? next(size) : NULL;
	}
	static inline int remaining = 0;
	static inline fiftyoneDegreesMallocFunction next = nullptr;
};

#endif
