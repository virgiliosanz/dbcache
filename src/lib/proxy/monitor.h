#pragma once

#include <stdbool.h>

#include <async.h>
#include <hiredis.h>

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

typedef struct query   query_s;
typedef struct monitor monitor_s;

monitor_s *monitor_alloc(const char *prefix, redisAsyncContext *redis);
void       monitor_free(monitor_s *mon);

// monitoring
void monitor_trace(monitor_s *mon, const query_s *qi, bool is_hit,
                   double duration);

void monitor_cached(monitor_s *mon, const query_s *qi);

void monitor_cleaned_by(monitor_s  *mon,
                        const char *by, // table or fingerprint
                        const char *name);

void monitor_connection_opened(monitor_s *mon);
void monitor_connection_closed(monitor_s *mon);
