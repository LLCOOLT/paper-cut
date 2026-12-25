# libjuice, one file changed

Paper Cut builds [libjuice](https://github.com/paullouisageneau/libjuice) 1.7.4 by Paul-Louis Ageneau (Mozilla Public
License 2.0, `LICENSE`) from its release, fetched by hash, except `src/agent.c`: the root `CMakeLists.txt` compiles the
`agent.c` in this folder in its place. It is kept as a whole file, not as a patch CMake applies, because CMake skips a
`PATCH_COMMAND` when the sources come from our dependency cache, and nothing would say so.

| File | |
|---|---|
| `agent.c` | libjuice 1.7.4's `src/agent.c` with a relay-only mode. Each change is marked `Paper Cut` |
| `juice_relay_only.h` | The two functions it adds (ours, MPL 2.0 too) |
| `LICENSE` | libjuice's licence, unchanged |

## Relay-only mode

ICE tries every address the other player names, from the player's real socket. A changed game can name a server of its
own, call it a relay, and read the player's internet address from the packet that arrives. After
`juice_set_relay_only(agent)`:

- every datagram the agent sends goes to one of its configured TURN servers. This is checked at the one place they all
  leave from, whatever the code above decided; there is no pair without our own relayed address, and no TCP;
- datagrams are taken from those TURN servers only, and a player's checks only through the relay;
- no host, server-reflexive or peer-reflexive candidate of ours is made or reported, and no STUN server is asked;
- of the other player's candidates, at most four `relay` ones are taken, over UDP, at public IPv4 addresses. All others
  are ignored, as is every candidate inside a description (an offer or an answer);
- a TURN server's "try another server" answer is a failure;
- gathering fails at once without a TURN server.

An agent that isn't put in the mode behaves as libjuice's own.

`JUICE_RELAY_ONLY_TEST_ADDRESSES=1` (CMake's `TTYD_JUICE_TEST_ADDRESSES`; always in the headless test build) lifts "public" for
tests against a TURN server on this computer or network. It is never a setting, and `tools/port/release.py` refuses a
package that has it.

## Tests

`python tools/port/ice_hostile.py --build <headless build folder>` (also `ctest -R ice_hostile`), on this computer only.
It plays a hostile player against the mode, and against libjuice's own `agent.c`, which must be caught. After a change
here, or with a newer libjuice, run it.

To take a newer libjuice: copy its `src/agent.c` over this one, put the marked changes back, and raise the version in the
root `CMakeLists.txt`, here and in `docs/THIRD_PARTY.md`.
