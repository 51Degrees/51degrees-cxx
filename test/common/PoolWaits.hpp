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

#include <atomic>
#include <chrono>
#include <thread>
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

/**
 * Waits until the pool has made another thread wait for an item, or all the
 * threads have ended. It gives up after two minutes, which is far longer than
 * any thread needs, so a wait that is never counted fails the test instead of
 * hanging it.
 * @param pool the threads get items from
 * @param before poolWaits before the threads started
 * @param ended number of threads that have ended
 * @param threads number of threads started
 * @return false if it gave up
 */
static inline bool untilPoolWait(
	fiftyoneDegreesPool* pool,
	long before,
	const std::atomic<int>& ended,
	int threads) {
	const auto stop = std::chrono::steady_clock::now() +
		std::chrono::minutes(2);
	while (poolWaits(pool) == before && ended < threads) {
		if (std::chrono::steady_clock::now() > stop) {
			return false;
		}
		std::this_thread::yield();
	}
	return true;
}

#endif
