# Copyright (c) 2026 порошок (microcom).
# Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
# STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
MM1
# Демо MM: скопируй файл на устройство и открой в Media
rate 8000
precision 0.01

# арпеджио: нота меняется 4 раза в секунду, шаг 4 полутона
track piano 0 12 : 60 + 4 * mod(floor(t*4), 4) | 0.8 * (1 - mod(t*4, 1) * 0.6)

# бас: меняется раз в 2 секунды
track bass 0 12 : 48 + 5 * mod(floor(t/2), 2) | 0.7

# вибрато-флейта вступает с 4-й секунды
track flute 4 12 : 72 + 0.3 * sin(t * 30) + 7 * mod(floor(t), 2) | min(1, (t) / 2) * 0.5
