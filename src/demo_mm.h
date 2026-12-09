// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// Демо-музыка MM, записывается в память один раз при первом запуске
#pragma once
static const char MOF_DEMO_MM[] =
    "MM1\n"
    "rate 8000\n"
    "track piano 0 12 : 60 + 4 * mod(floor(t*4), 4) | 0.8 * (1 - mod(t*4, 1) * 0.6)\n"
    "track bass 0 12 : 48 + 5 * mod(floor(t/2), 2) | 0.7\n"
    "track flute 4 12 : 72 + 0.3 * sin(t * 30) + 7 * mod(floor(t), 2) | min(1, t / 2) * 0.5\n";
