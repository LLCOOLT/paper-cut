# The Multiplayer page's pages

No page of it scrolls: six rows or fewer at 16:9 and 4:3 and on an upright phone. A page that can hold more
(friends, rooms, people played with) and every page with Large text turns by its last row, **More**, or by left and
right. **B** goes back to the row that opened the page. The code is `port/src/aurora/pause_online_pages.inc`; the
switch `PORT_ONL_PAGES` (`$TTYD_ONL_PAGES=0`) gives 0.7.0's one long list back.

What waits for an answer comes before the rows below: Try again, Join the invite's room, Rejoin the room, Swap
seats, a friend's room.

## The front

| Out of a room | In a room |
|---|---|
| Play with <friend> | Players... |
| Friends... | Online... |
| Online... | Seats... |
| Seats... | Party and more... |
| Party and more... | Options... |
| Options... | Leave the room |

Without a friend yet, Online... is first and Friends... second.

A host whose old room isn't theirs again yet reads *Getting your room back...*, and no code is shown or copied: nobody
hosts it. The page says the old code can stay locked for up to 12 minutes, and the game asks for it meanwhile. **Start a
new room** comes first from the start, which opens one with another code, then **Back**; *Leave the room* goes (*Back* does
the same). Online... has the same rows then. With the menu closed,
the window that says so has *Start a new room* and *Back* too.

## Where each row of the old front is

| Row | Now under | Presses more |
|---|---|---|
| Play with <friend> | the front | 0 |
| Friends... | the front; in a room Online... | 0; 1 |
| Online... | the front | 0 |
| Brothers mode | Seats... | 1 |
| Who's who... | Seats... | 1 |
| Team bonus | Seats... | 1 |
| Party... | Party and more... | 1 |
| Hub lobbies... | Party and more... | 1 |
| Paper notes... | Party and more... | 1 |
| Multiplayer settings... | Options... | 1 |
| ? How multiplayer works | Options... | 1 |
| Paper echoes, Co-op pings | Options... | 1 |

In a room: Pass the room..., Copy room code, Copy invite link and Show QR code are under Online...; Rules... (a
guest) under Options...; Each in their own game and Mod party modes... under Party and more....

## The other pages

| Page | Rows |
|---|---|
| Online... (out of a room) | Host a room, Join by code..., Last room, Room list..., Other ways..., Online options... |
| Online... (in a room) | Copy room code, Copy invite link, Show QR code, Friends..., Pass the room..., Online options... |
| Other ways... | the rooms on this network, Watch..., Join by address..., Host by address, Port |
| Online options... | Your name, List my room, Show my room on this network, Streamer mode, See-through players, More options... |
| Seats... | Who's who..., Brothers mode, Team bonus |
| Party and more... | Party..., Hub lobbies..., Paper notes... |
| Options... | Rules... (a guest), Multiplayer settings..., ? How multiplayer works, Paper echoes, Co-op pings, Copy diagnostics |
