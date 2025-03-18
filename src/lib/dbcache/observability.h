#pragma once

#include <dbcache/config.h>
#include <dbcache/redis.h>
#include <dbcache/redis_keys.h>

/*
 * NOTE: First version won't have historic data. Use prometheus for that. We
 * then will have 24 hours live content aggregated by second
 *
 * timeseries monitoring:
 * - per fingerprint
 *   - metrics
 *     - hit
 *     - miss
 *     - query time
 *       - avg
 *       - total
 *   - retention & aggregation
 *     - live (1sec * 12hours = 43.200 samples)
 *       - aggregation: 1 sec
 *       - retention: 12 hours
 *     - historic (5 min * 6 months = 51.840 samples)
 *       - aggregation: 5 mins
 *       - retention: 6 months
 *   - labels:
 *     - type: hit, miss, query tyme
 *     - retention: live, historic
 *     - fingerprint: id
 *     - statment: select, insert, update, ...
 * - cache:
 *   - metrics:
 *     - cache cleaned
 *     - Added to cache
 *   - retention & aggregations:
 *     - Same "per fingerprint"
 *   - labels:
 *     - retention: live, historic
 *     - type: cleaned, # queries, Added to cache
 *
 * Streams actions/log:
 *  - Added one fingerprint
 *  - Added new query to cache
 *  - delete cache
 */

typedef struct observability observability_s;

observability_s *observability_new(config_s *cfg, redis_instance_s *inst);
void             observability_free(observability_s *obs);

// monitoring
void observability_trace(observability_s    *obs,
                         const query_info_s *qi,
                         bool                is_hit,
                         double              duration);

void observability_cached_query(observability_s *obs, const query_info_s *qi);

void observability_cleaned_by(observability_s *obs,
                              const char      *by, // table or fingerprint
                              const char      *name,
                              const size_t     n);
