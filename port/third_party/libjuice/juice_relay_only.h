/**
 * Paper Cut's addition to libjuice (see README.md)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef JUICE_RELAY_ONLY_H
#define JUICE_RELAY_ONLY_H

#include "juice/juice.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Puts an agent in relay-only mode: its real socket sends to and takes from its TURN servers and nobody else, it
   reports relayed candidates only, and of the peer's it takes a few relayed ones at public IPv4 addresses, given
   one by one (juice_add_remote_candidate; JUICE_ERR_IGNORED for the rest). Candidates inside a remote description
   are ignored. For good, and to be called right after juice_create: JUICE_ERR_FAILED once the agent has gathered or
   has a remote description, or in mux mode; an agent whose call failed must not be used.
   Only our agent.c has it, so a build with libjuice's own doesn't link. */
int juice_set_relay_only(juice_agent_t *agent);

/* "papercut-relay-only:public-ipv4", or "papercut-relay-only:test-addresses" in a test build, which takes peers at
   any IPv4 address (tools/port/release.py refuses a package holding the second) */
const char *juice_relay_only_rules(void);

#ifdef __cplusplus
}
#endif

#endif
