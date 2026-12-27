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

#ifndef FIFTYONE_DEGREES_TEST_POOL_WAITS_HPP
#define FIFTYONE_DEGREES_TEST_POOL_WAITS_HPP

#include "../../src/common/pool.h"
#include "../../src/common/threading.h"

/**
 * Returns the number of times the pool has made a thread wait for an item,
 * which is always 0 in a single threaded build.
 */
static inline long poolWaits(fiftyoneDegreesPool* pool) {
#ifndef FIFTYONE_DEGREES_NO_THREADING
	FIFTYONE_DEGREES_MUTEX_LOCK(&pool->lock);
	const long waits = pool->waits;
	FIFTYONE_DEGREES_MUTEX_UNLOCK(&pool->lock);
	return waits;
#else
	(void)pool;
	return 0;
#endif
}

#endif
