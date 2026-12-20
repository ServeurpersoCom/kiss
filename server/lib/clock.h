#pragma once
// clock.h: the one clock of the server, the time every call of a turn and
// every moment a page reads is given on: the time of the machine, so it
// drifts from it by nothing however long the server runs, held where it
// stands while the machine sets its own back, so it never goes back

// now, in milliseconds since the epoch
double clock_now();
