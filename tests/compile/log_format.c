/* Built twice: as-is it must compile; with AXON_BAD_FORMAT it must not, because
 * host->log carries a printf format attribute and -Werror=format is on. */
#include "axon/axon.h"

void log_format_probe(const struct axon_host *h);

void log_format_probe(const struct axon_host *h) {
#ifdef AXON_BAD_FORMAT
    h->log(h, AXON_LOG_INFO, "%d", "not an int");
#else
    h->log(h, AXON_LOG_INFO, "%d %s", 42, "ok");
#endif
}
