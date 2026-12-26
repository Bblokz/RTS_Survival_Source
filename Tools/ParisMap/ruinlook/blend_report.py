import json, collections, sys
d = json.load(open(sys.argv[1]))
print('%-34s %7s %6s %6s %5s %7s' % ('mesh', 'm2', '>1.5%', '>3%', 'med', 'worst'))
for n, v in sorted(d.items(), key=lambda x: -x[1]['all'][1]):
    print('%-34s %7.1f %6.1f %6.1f %5.2f %7.1f' % (n, *v['all']))
K = collections.defaultdict(lambda: [0, 0, 0, 0])
for n, v in d.items():
    for g, A, p, q, m, w in v['kinds']:
        k = K[('F:' if 'Foot' in n else '') + g]; k[0] += A; k[1] += A * p / 100; k[2] += A * q / 100; k[3] = max(k[3], w)
for g, k in sorted(K.items(), key=lambda x: -x[1][1]):
    print('%-12s %8.1f m2  >1.5 %5.1f%%  >3 %5.1f%%  worst %.1f' % (g, k[0], 100 * k[1] / k[0], 100 * k[2] / k[0], k[3]))
