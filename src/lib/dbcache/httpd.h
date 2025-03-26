#pragma once

#include <dbcache/config.h>
#include <dbcache/redis.h>

void httpd_serve(const config_s *s, redis_instance_s *inst);
