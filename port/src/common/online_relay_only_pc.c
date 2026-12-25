/* A game built without our change to libjuice (port/third_party/libjuice: the relay-only mode, which keeps a player's
 * internet address from the others) must not link, as nothing in play would show the difference. Only our agent.c has
 * these two functions, and a constructor is kept by every linker, whether or not anything calls it. */
#ifdef PORT_DIRECT

#include "juice_relay_only.h"

int (*volatile portIceRelayOnlyLinked)(juice_agent_t*);
const char* volatile portIceRelayOnlyRules;

__attribute__((constructor)) static void relayOnlyLinked(void) {
    portIceRelayOnlyLinked = juice_set_relay_only;
    portIceRelayOnlyRules = juice_relay_only_rules();
}

#endif
