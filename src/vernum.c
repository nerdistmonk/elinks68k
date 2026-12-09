/* Version numbers etc; always rebuilt to reflect the latest info */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "elinks.h"

#include "vernum.h"

#ifndef CONFIG_REPRODUCIBLE
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdate-time"
const char *build_date = __DATE__;
const char *build_time = __TIME__;
#pragma GCC diagnostic pop
#endif
const char *build_id = BUILD_ID;
