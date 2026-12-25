#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compares the FT8 decoder of FT-8 Next with WSJT-X's jt9 on the same files.

Needs jt9 (package "wsjtx") and a built ft8next-cli. The real recordings are
ft8_lib's test set, downloaded once into ~/.cache/ft8next-bench.

  tools/benchmark.py [--cli build/ft8next-cli] [--trials 100]
"""
import argparse, array, io, math, os, random, re, subprocess, sys, tarfile, tempfile, time, urllib.request, wave

COMMIT = '9fec6ca39886edbf96f4f5e71edc76da5074e871'   # kgoba/ft8_lib
URL = 'https://codeload.github.com/kgoba/ft8_lib/tar.gz/' + COMMIT
LINE_JT9 = re.compile(r'^\d{6}\s+(-?\d+)\s+(-?[\d.]+)\s+(\d+)\s+~\s+(.*)$')
LINE_OURS = re.compile(r'^\s*(-?\d+)\s+(-?[\d.]+)\s+([\d.]+)\s{2}(.*)$')


def recordings(cache):
    d = os.path.join(cache, COMMIT[:12])
    if not os.path.isdir(d):
        print('downloading', URL, file=sys.stderr)
        data = urllib.request.urlopen(URL, timeout=300).read()
        tmp = d + '.part'
        os.makedirs(tmp, exist_ok=True)
        with tarfile.open(fileobj=io.BytesIO(data)) as tar:
            for m in tar.getmembers():
                p = m.name.split('/', 1)[-1]
                if m.isfile() and p.startswith('test/wav/') and p.endswith('.wav'):
                    name = p[len('test/wav/'):].replace('/', '_')
                    with open(os.path.join(tmp, name), 'wb') as f:
                        f.write(tar.extractfile(m).read())
        os.rename(tmp, d)
    return sorted(os.path.join(d, n) for n in os.listdir(d) if n.endswith('.wav'))


def message(text):
    # jt9 appends AP / low-confidence marks; hashed calls print differently.
    text = re.sub(r'\s+(a\d|\?)(\s.*)?$', '', text.rstrip())
    return re.sub(r'<[^>]*>', '<>', ' '.join(text.split()))


def run(cmd, pattern, cwd):
    t0 = time.perf_counter()
    p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, errors='replace', timeout=300, check=True)
    seconds = time.perf_counter() - t0
    found = {}
    for line in p.stdout.splitlines():
        m = pattern.match(line)
        if m:
            found[message(m.group(4))] = (int(m.group(1)), float(m.group(3)), float(m.group(2)))   # snr, Hz, dt
    done = re.search(r'<DecodeFinished>\s+\d+\s+(\d+)', p.stdout)
    if done and int(done.group(1)) < len(found):
        sys.exit('cannot parse jt9 output:\n' + p.stdout)
    if pattern is LINE_JT9 and (not done or int(done.group(1)) > len(found) + 2):
        sys.exit('unexpected jt9 output:\n' + p.stdout)
    return found, seconds


def decode_both(cli, path, work):
    theirs = run(['jt9', '-8', '-d', '3', '-a', work, '-t', work, path], LINE_JT9, work)
    ours = run([cli, 'decode', path], LINE_OURS, work)
    return theirs, ours


def real(cli, files, work):
    common = only_jt9 = only_ours = 0
    t_jt9 = t_ours = 0.0
    bins = {}   # (axis, label) -> [missed, total] of jt9's decodes
    for path in files:
        (a, ta), (b, tb) = decode_both(cli, path, work)
        t_jt9 += ta
        t_ours += tb
        common += len(a.keys() & b.keys())
        only_jt9 += len(a.keys() - b.keys())
        only_ours += len(b.keys() - a.keys())
        everything = {**b, **a}
        for msg, (snr, hz, dt) in a.items():
            level = ('below -18' if snr < -18 else '-18 to -13' if snr < -12
                     else '-12 to -7' if snr < -6 else '-6 and above')
            near = any(abs(hz - f) < 50 for other, (_, f, _) in everything.items() if other != msg)
            start = 'earlier than -0.5' if dt < -0.5 else 'later than 2.0' if dt > 2 else '-0.5 to 2.0'
            for key in (('snr', level), ('near', 'neighbour within 50 Hz' if near else 'clear of others'), ('dt', start)):
                n = bins.setdefault(key, [0, 0])
                n[0] += msg not in b
                n[1] += 1
    jt9_total = common + only_jt9
    print(f'\n## Real recordings ({len(files)} files)\n')
    print('| | decodes |\n|---|---|')
    print(f'| jt9 | {jt9_total} |\n| FT-8 Next | {common + only_ours} |')
    print(f'| both | {common} |\n| only jt9 | {only_jt9} |\n| only FT-8 Next (unverified) | {only_ours} |')
    print(f'\nFT-8 Next finds {100 * common / jt9_total:.1f} % of what jt9 finds.')
    print(f'Mean run time per file: jt9 {t_jt9 / len(files):.2f} s, FT-8 Next {t_ours / len(files):.2f} s.')
    order = {'snr': ['below -18', '-18 to -13', '-12 to -7', '-6 and above'],
             'near': ['clear of others', 'neighbour within 50 Hz'],
             'dt': ['earlier than -0.5', '-0.5 to 2.0', 'later than 2.0']}
    for axis, title in (('snr', 'SNR reported by jt9 (dB)'), ('near', 'Other signals'), ('dt', 'DT reported by jt9 (s)')):
        print(f'\n| {title} | jt9 decodes | missed by FT-8 Next |\n|---|---|---|')
        for label in order[axis]:
            missed, total = bins.get((axis, label), (0, 0))
            if total:
                print(f'| {label} | {total} | {missed} ({100 * missed / total:.0f} %) |')


def synthetic(cli, work, trials):
    """One signal of known SNR in white noise; both decoders get the same file."""
    rng = random.Random(777)
    clean = os.path.join(work, 'clean.wav')
    noisy = os.path.join(work, '000000_000000.wav')
    print(f'\n## Single signal in white noise ({trials} files per step)\n')
    print('| SNR in 2500 Hz (dB) | jt9 | FT-8 Next |\n|---|---|---|')
    curve = {'jt9': [], 'ours': []}
    for snr in range(-17, -25, -1):
        hits = [0, 0]
        for t in range(trials):
            msg = f'CQ HA{t % 10}ABC JN97'
            subprocess.run([cli, 'encode', clean, str(rng.randint(300, 2700)), '100', msg], check=True)
            with wave.open(clean) as w:
                params, x = w.getparams(), array.array('h', w.readframes(w.getnframes()))
            peak = max(map(abs, x))
            gain = 3000 / peak   # signal amplitude; leaves headroom for the noise
            sigma = 3000 / math.sqrt(2) * math.sqrt(10 ** (-snr / 10) * 6000 / 2500)
            y = array.array('h', (max(-32768, min(32767, round(v * gain + rng.gauss(0, sigma)))) for v in x))
            with wave.open(noisy, 'wb') as w:
                w.setparams(params)
                w.writeframes(y.tobytes())
            (a, _), (b, _) = decode_both(cli, noisy, work)
            hits[0] += msg in a
            hits[1] += msg in b
        print(f'| {snr} | {100 * hits[0] / trials:.0f} % | {100 * hits[1] / trials:.0f} % |', flush=True)
        for name, h in zip(curve, hits):
            curve[name].append((snr, h / trials))
    half = {}
    for name, points in curve.items():
        for (s1, p1), (s2, p2) in zip(points, points[1:]):
            if p1 >= 0.5 > p2:
                half[name] = s1 + (s2 - s1) * (p1 - 0.5) / (p1 - p2)
                break
    if len(half) == 2:
        print(f"\n50 % point: jt9 {half['jt9']:.1f} dB, FT-8 Next {half['ours']:.1f} dB.")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--cli', default='build/ft8next-cli')
    ap.add_argument('--cache', default=os.path.expanduser('~/.cache/ft8next-bench'))
    ap.add_argument('--trials', type=int, default=100)
    args = ap.parse_args()
    cli = os.path.abspath(args.cli)
    files = recordings(args.cache)
    with tempfile.TemporaryDirectory() as work:
        real(cli, files, work)
        synthetic(cli, work, args.trials)


if __name__ == '__main__':
    main()
