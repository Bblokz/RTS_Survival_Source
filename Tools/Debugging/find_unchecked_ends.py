"""Find first/last item reads (X[0], X.Last(), X.Pop(), X.Top(), X[X.Num() - 1]) and random or
wrapped picks (% X.Num(), RandRange(0, X.Num() - 1)) of lists that nothing in the same function shows to be filled.

Run from the Source folder:  python Tools/Debugging/find_unchecked_ends.py [--all]

A read counts as checked when, earlier in the same function (or in the same condition), the list is tested with Num(),
IsEmpty(), IsValidIndex(), or was just filled (Add, Emplace, Init, SetNum, an initialiser list). Shipping builds have no
bounds checks, so an unchecked read of an empty list returns whatever the memory holds.
Mark a place that is right with  // ends-safe: <reason>  on the line or up to 3 lines above it.
Fixed-size arrays, strings and tests are left out. Exit code 0 means clean. Text based: it reads one function at a time.
"""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import find_container_reentrancy as base

PATH = r'((?:\w+(?:\[\w+\])?(?:\.|->))*\w+)'
READS = [
    re.compile(PATH + r'\[0\]'),
    re.compile(PATH + r'(?:\.|->)(?:Last|Pop|Top)\('),
    re.compile(PATH + r'\[\s*\1(?:\.|->)Num\(\)\s*-\s*1\s*\]'),
    re.compile(r'%\s*' + PATH + r'(?:\.|->)Num\(\)'),
    re.compile(r'Rand(?:om)?(?:Range|Helper|IntegerInRange)\w*\(\s*(?:0\s*,\s*)?' + PATH + r'(?:\.|->)Num\(\)'),
]
MARK = re.compile(r'ends-safe:')


def is_checked(before, name):
    leaf = re.escape(re.split(r'\.|->', name)[-1])
    checks = (r'\b' + leaf + r'(?:\.|->)(?:IsEmpty|IsValidIndex|Add\w*|Emplace\w*|Init|SetNum\w*|Push|Append|Insert)\b'
              r'|\b' + leaf + r'\s*=\s*\{|\b' + leaf + r'\s*\{\s*[^}\s]|\bfor\s*\([^)]*:\s*[^)]*\b' + leaf + r'\b')
    if re.search(checks, before):
        return True
    # Num() is a check only when it is compared, or when the number it was stored in is compared.
    size = r'\b' + leaf + r'(?:\.|->)Num\(\)'
    if re.search(size + r'\s*(?:[<>]=?|[!=]=|\?|\))|[<>=]=?\s*(?:\w+(?:\.|->))*' + size, re.sub(r'\w+\s*=\s*[\w.>-]*' + size + r'\s*;', ';', before)):
        return True
    return any(re.search(r'\b' + stored + r'\b\s*(?:[<>]=?|[!=]=)|[<>]=?\s*' + stored + r'\b', before)
               for stored in re.findall(r'(\w+)\s*=\s*[\w.>-]*' + size, before))


FIXED = re.compile(r'\b(?:[\w:]+(?:<[^;()]*>)?[&*\s]+)(\w+)\s*\[[^\]\n;]+\]\s*(?:=|;|\{)|\bT(?:Static|Fixed)Array<[^;()]*>[&\s]+(\w+)')
TESTS = re.compile(r'[/\\](?:Tests|UnitTests)[/\\]|Test\w*\.(?:cpp|h|inl)$')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', default='RTS_Survival')
    parser.add_argument('--all', action='store_true', help='also read test files')
    parser.add_argument('--accept', action='store_true', help='put every place found on the accepted list; read them first')
    arguments = parser.parse_args()
    functions, sources = base.load(arguments.root)
    fixed = set()
    for lines in sources.values():
        for m in FIXED.finditer(base.strip('\n'.join(lines))):
            fixed.add(m.group(1) or m.group(2))
    hits = set()
    for function in functions:
        if not arguments.all and TESTS.search(function.path):
            continue
        for pattern in READS:
            for m in pattern.finditer(function.body):
                name = m.group(1)
                leaf = re.split(r'\.|->', name)[-1]
                if leaf in fixed or is_checked(function.body[:m.start()], name):
                    continue
                line = base.line_of(function, m.start())
                lines = sources[function.path]
                if any(MARK.search(lines[i]) for i in range(max(0, line - 4), min(len(lines), line))):
                    continue
                hits.add((function.path, line, function.name, m.group(0), lines[line - 1].strip()[:110]))
    def key_of(hit):
        return f"{hit[0].replace(os.sep, '/')} {hit[2]} | {hit[3]}"

    new = base.drop_accepted([key_of(h) for h in hits], 'accepted_unchecked_ends.txt', arguments.accept)
    print(f'{len(hits)} places found, {len([h for h in hits if key_of(h) in new])} not read yet', file=sys.stderr)
    hits = {h for h in hits if key_of(h) in new}
    for path, line, name, read, text in sorted(hits):
        print(f'{path}:{line} {name} | {read} | {text}')
    print(f'{len(hits)} places, {len(functions)} functions read', file=sys.stderr)
    return 1 if hits else 0


if __name__ == '__main__':
    sys.exit(main())
