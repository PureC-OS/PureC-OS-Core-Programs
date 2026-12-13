#!/usr/bin/env python3
# Генератор таблицы для exp/exp2: 2^(j/N) = hi * (1 + tail), j = 0..N-1.
# hi — ближайший double, tail — относительная поправка, тоже double.
# Запуск: python3 gen/gen_exp.py > exp_data.c
import mpmath as mp

mp.mp.prec = 300
N = 128


def to_double(v):
    return float(mp.mpf(v))


def hexd(v):
    return float(v).hex()


print("// СГЕНЕРИРОВАНО gen/gen_exp.py, руками не править.")
print('#include "exp_data.h"')
print()
print("const struct pcm_exp_data pcm_exp_data = {")
ln2 = mp.log(2)
# ln2/N делим на hi с 35 значащими битами: k*hi точно для |k| < 2^18.
hi = mp.mpf(mp.nint(ln2 / N * 2**42)) / 2**42
lo = ln2 / N - hi
print(f"    .invln2n = {hexd(to_double(N / ln2))},")
print(f"    .ln2hi_n = {hexd(to_double(hi))},")
print(f"    .ln2lo_n = {hexd(to_double(lo))},")
print("    .tab = {")
for j in range(N):
    v = mp.power(2, mp.mpf(j) / N)
    h = to_double(v)
    tail = to_double((v - mp.mpf(h)) / mp.mpf(h))
    print(f"        {{ {hexd(tail)}, {hexd(h)} }},")
print("    },")
print("};")
