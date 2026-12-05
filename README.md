# Smart Parking – Gestion intelligente d'un parking (ENSI – C avancée 2026-2027)

Host application (GTK4) + customer web app (served by the host on `http://localhost:8880`).

## Build & run
```bash
cmake -S . -B build && cmake --build build
./build/Projet_C                      # host app (GUI) + web server on port 8880
cd build && ctest                     # parking rules, no GTK needed
```
Needs GTK4, pkg-config and `glib-compile-resources` (Linux: `libgtk-4-dev`; Windows: MSYS2 UCRT64 `gtk4`).
Config (`parking.cfg`) and history (`history.dat`) live in the user data dir (`smart-parking/`).
First launch opens **Settings**: blocks `A:4x6,B:3x5`, VIP / accessibility counts, optional exact ids (`A03`), parking prices, VIP monthly subscription fee, security fee, timers.
Fewer than 2 accessibility spaces → an alert asks to call 199.

## Release packages
On Linux, build a Debian package with `cpack --config build/CPackConfig.cmake -G DEB -B dist` after configuring and building. A `v*` tag builds the Windows ZIP and Linux `.deb` and attaches both to the GitHub release.

## Daily statistics
The Statistics tab lists dates found in `history.dat`, newest first. Selecting a date shows its completed stays, revenue attributed to that day's completed stays, average stay and vehicle-type counts. The current storage does not retain historical VIP subscription accruals, so those are shown only for today.

## Customer journey (the notes)
1. **Sign in** (phone web app or the host form for phoneless visitors): instantaneous; the customer is queued or discarded
   (queue full, duplicate, or no place could ever serve him). A VIP without phone is a visitor.
2. **Queues**: VIP first, visitors only when the VIP queue is empty. Middle lane: if the head is blocked the first serviceable vehicle passes.
   Admission is manual (button / click a free space) or automatic (switch).
3. **Taking a place** (`take_a_place.md`): phoneless customers are placed by the algorithm; phone users choose on the grid of the web app.
   Wrong place → warning with the reason, the car is shown on the wrong place with a timer. 3 wrong places in a row or the tolerance (5 min)
   → **security** + fee (10 TND). Then: park with guidance (fee paid at the end) or pay the fee and leave.
   Counters follow the notes: a VIP on a VIP place converts a random free visitor place to VIP (`fes--, fvs++`); a VIP on a visitor place turns it VIP.
   Converted places go back to visitors when the VIP leaves.
4. **Staying** (`staying.md`): fee = offset (2 TND) + `max(h, h·d)` (h = hour price 0.5 TND, d in hours: proportional, minimum one hour). No overstay.
   Prices can change from day to day: stays are cut in day segments. At each midnight the credit-card customers are charged for the closed day;
   cash customers pay everything at the exit.
5. **VIP subscription and reservation**: subscribers pay the configurable monthly fee (default 30 TND), can cancel from the customer web app, and may reserve a place; subscription revenue is accrued daily as monthly fee / 30.

## Where the course is used
| File | Role | Chapter |
|---|---|---|
| `park.c/h` | rules, billing, security, stats | 3 (struct/enum), 4 (dynamic 2D matrix, pointers), 5 (functions) |
| `queue.c`, `list.c`, `stack.c` | queues, history + reservations, journal | 6 |
| `tree.c` | BST of vehicles inside, key = plate | 8 |
| `vtype.c` + `bst.c` | 20 selectable leaves in the vehicle hierarchy; legacy names are retained for old history | 8 |
| `storage.c` | `parking.cfg` (text), `history.dat` (binary records), and persistent VIP subscriptions | 7 |
| `web.c`, `web/*` | HTTP server (GIO) + customer HTML/CSS/JS embedded as GResources; loopback or LAN access | – |
| `ui.c`, `parking_ui.ui` | GTK4 host app | – |
| `tests/test_park.c` | unit tests (run with ASan/UBSan) | |

## Complementary modules
1. **Place taking, warnings and security** (wrong-place timer, 3-strikes, fee, guidance or exit).
2. **VIP reservations** with expiry.
3. **Daily rollover billing** (day segments, card charged per day, price changes mid-stay) + activity journal (stack).

A "+1 h (demo clock)" button advances the simulated clock to test billing, rollover, reservations and security timers.
The web API is a class simulation (no authentication, localhost only).
