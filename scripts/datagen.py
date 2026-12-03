import random

def save(name, data):
    with open(name, "w") as f:
        f.write(" ".join(map(str, data)))
    print(f"{name}: записано {len(data)} обращений")


# ---------------------------------------------------------------
# Файл 1: циклические данные (cycles_data.txt)
# Три фазы с рабочим набором 8, 20 и 45 ключей.
# Наборы вложены друг в друга (small ⊂ medium ⊂ huge).
# Если нужна полная изоляция фаз, используйте непересекающиеся диапазоны.
# ---------------------------------------------------------------
def gen_cycles():
    data = []
    for size in (8, 16, 24, 45, 90, 100):
        loop = list(range(1000, 1000 + size))
        for _ in range(100):
            data += loop
    return data


# ---------------------------------------------------------------
# Файл 2: "рандомные" данные (random_data.txt)
# Сегменты идут друг за другом, у каждого свой диапазон ключей.
# ---------------------------------------------------------------

# Равномерный random: baseline без локальности (hit rate ~ cache_size / n_keys)
def uniform(rng, base=2000, n_keys=301, n_req=5000):
    return [base + rng.randrange(n_keys) for _ in range(n_req)]


# 60% обращений на 20 горячих ключей, остальные на 580 холодных
def hot_cold(rng, base=3000, n_hot=20, n_cold=580, n_req=5000, p_hot=0.6):
    hot = list(range(base, base + n_hot))
    cold = list(range(base + n_hot, base + n_hot + n_cold))
    return [rng.choice(hot) if rng.random() < p_hot else rng.choice(cold)
            for _ in range(n_req)]


# Zipf: вероятность ключа ~ 1 / rank^alpha
def zipf(rng, base=10_000, n_keys=500, n_req=10_000, alpha=1.0):
    keys = list(range(base, base + n_keys))
    weights = [1 / (r ** alpha) for r in range(1, n_keys + 1)]
    return rng.choices(keys, weights=weights, k=n_req)


# Горячий набор + периодические длинные последовательные сканы
# (каждый скан использует новые ключи, которые больше не повторяются)
def scan_mix(rng, hot_base=20_000, scan_base=30_000,
             hot=50, scan_len=500, rounds=8, hot_reqs=1000):
    data = []
    for _ in range(rounds):
        data += [hot_base + rng.randrange(hot) for _ in range(hot_reqs)]
        data += list(range(scan_base, scan_base + scan_len))
        scan_base += scan_len
    return data


# Дрейф рабочего набора: окно из 100 ключей постепенно сдвигается
def drift(rng, base=50_000, window=100, n_req=10_000, step_every=200, step=10):
    data, start = [], base
    for i in range(n_req):
        if i and i % step_every == 0:
            start += step
        data.append(start + rng.randrange(window))
    return data


def gen_random(seed=52):
    rng = random.Random(seed)
    data = []
    data += uniform(rng)
    data += hot_cold(rng)
    data += zipf(rng)
    data += scan_mix(rng)
    data += drift(rng)
    return data


if __name__ == "__main__":
    save("cycles_data.txt", gen_cycles())
    save("random_data.txt", gen_random())
