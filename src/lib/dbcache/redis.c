#include <string.h>

#include <dbcache/redis.h>

redisContext *redis_new(const conf_redis_s *cfg) {
  redisContext *c = 0;
  int ret = 0;
  error_if(cfg == NULL, error, "redis conf is empty");

  struct timeval timeout = {cfg->connect_timeout, 0};
  c = redisConnectWithTimeout(cfg->host, cfg->port, timeout);
  error_if(c == NULL, error, "Error connecting to redis");

  ret = redisSetTcpUserTimeout(c, cfg->net_readwrite_timeout);
  warn_if(ret == REDIS_ERR, "Cannot set readwrite timeout %s", c->errstr);

  ret = redisEnableKeepAlive(c);
  warn_if(ret == REDIS_ERR, "Cannot set redis socket keetAlive: %s", c->errstr);

  if (cfg->password != NULL && strlen(cfg->password) > 0) {
    char *username = cfg->username == NULL ? "default" : cfg->username;
    redisReply *r = redisCommand(c, "auth %s %s", username, cfg->password);
    if (r == NULL && r->type == REDIS_REPLY_ERROR) {
      error("Error connecting to redis: %s", r->str);
      redisFree(c);
      c = 0;
    }
    freeReplyObject(r);
  }

error:
  return c;
}
