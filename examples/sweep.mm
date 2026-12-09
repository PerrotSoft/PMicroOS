# Copyright (c) 2026 порошок (microcom).
# Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
# STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
MM1
# Плавный подъём тона: нота растёт с 40 до 100 за 8 секунд, потом звук затухает
track sine 0 8 : 40 + 60 * t / 8 | 1 - t / 8
