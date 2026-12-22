"""Find reads and writes of a list position, X[Index], where nothing earlier in the same function checks that position,
and reads of a map entry, Map[Key] or FindChecked(Key), where nothing shows that the key is there.

Run from the Source folder:  python Tools/Debugging/find_unchecked_indices.py [--all] [--accept]

Only names declared as a TArray (or TArrayView, TBitArray) somewhere in the code count. A position counts as checked when,
earlier in the same function, the list's IsValidIndex or Num() is used in a test, the index is compared or passed to a
function that is tested (GetIsValid...(Index)), the list was filled by hand, or the index is wrapped or clamped.
First and last items are in find_unchecked_ends.py. Shipping builds have no bounds checks: a bad position reads or
overwrites other memory. Mark a place that is right with  // index-safe: <reason>  on the line or up to 3 lines above it.
Text based: it cannot see that a caller already checked the index. Exit code 0 means clean.
"""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import find_container_reentrancy as base
from find_unchecked_ends import FIXED, TESTS

DECLARED = re.compile(r'\b(?:TArray|TArrayView|TConstArrayView|TBitArray)\s*(?:<[^;(){}=]*>)?\s*[&*]?\s*(?:const\s+)?(\w+)\s*(?=[;,)=({])')
MAP = re.compile(r'\bTMap\s*<[^;(){}=]*>\s*[&*]?\s*(?:const\s+)?(\w+)\s*(?=[;,)=({])')
MAP_READ = re.compile(r'\b(\w+)(?:\[((?:[^\[\]\n]|\[[^\[\]\n]*\])+)\]|(?:\.|->)FindChecked\(([^;\n]*?)\))')
READ = re.compile(r'((?:\w+(?:\[\w+\])?(?:\.|->))*)(\w+)\[((?:[^\[\]\n]|\[[^\[\]\n]*\])+)\]')
MARK = re.compile(r'index-safe:')
WORD = re.compile(r'(?<![\w.>])([A-Za-z_]\w*)\b(?!\s*(?:\(|::|<))')
NOT_INDEX = {'static_cast', 'int32', 'uint8', 'uint32', 'int', 'INDEX_NONE', 'true', 'false', 'this', 'const'}


def index_is_checked(before, index):
    word = r'\b' + re.escape(index) + r'\b'
    tested = (word + r'\s*(?:[<>]=?|[!=]=)|(?:[<>]=?|[!=]=)\s*(?:\w+(?:\.|->))*' + word +
              r'|\b(?:IsValidIndex|\w*(?:Valid|Has|Is|Can|Ensure|Check)\w*)\s*\([^;{}]*' + word +
              r'|' + word + r'\s*=[^=;]*(?:Clamp|Min\(|%|Rand|Add\w*|Emplace\w*)|\bfor\s*\([^;)]*' + word + r'\s*:')
    return re.search(tested, before) is not None


def is_checked(before, leaf, index):
    name = r'\b' + re.escape(leaf)
    if re.search(name + r'(?:\.|->)(?:IsValidIndex|SetNum\w*|Init|AddDefaulted|AddZeroed|AddUninitialized)\b|' + name + r'\s*=\s*\{|' + name +
                 r'\s*\{\s*[^}\s]', before):
        return True
    if re.search(r'%|Clamp|Num\(\)|Rand', index):
        return True
    words = [w for w in WORD.findall(index) if w not in NOT_INDEX]
    if not words:
        # A fixed position or an enum value: the size itself has to be tested, or the list filled right here.
        return re.search(name + r'(?:\.|->)(?:Num|IsEmpty|Add\w*|Emplace\w*|Append)\b', before) is not None
    return all(index_is_checked(before, w) for w in words)


def key_is_checked(before, leaf, key):
    """A map read needs the same map to have been asked for the key, or given it, earlier in the function."""
    return re.search(r'\b' + re.escape(leaf) + r'(?:\.|->)(?:Contains|Find\w*|Add|Emplace|FindOrAdd|GetKeys|GenerateKeyArray)\b|\bfor\s*\([^;)]*:\s*[^)]*\b' +
                     re.escape(leaf) + r'\b|\b' + re.escape(leaf) + r'\s*(?:=\s*)?\{\s*[^}\s]', before) is not None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', default='RTS_Survival')
    parser.add_argument('--all', action='store_true', help='also read test files')
    parser.add_argument('--accept', action='store_true', help='put every place found on the accepted list; read them first')
    arguments = parser.parse_args()
    functions, sources = base.load(arguments.root)
    arrays, maps, fixed = set(), set(), set()
    for lines in sources.values():
        text = base.strip('\n'.join(lines))
        arrays.update(DECLARED.findall(text))
        maps.update(MAP.findall(text))
        fixed.update(a or b for a, b in FIXED.findall(text))
    hits, seen = [], set()
    for function in functions:
        if not arguments.all and TESTS.search(function.path):
            continue
        reads = [(m, m.group(2), m.group(3).strip(), False) for m in READ.finditer(function.body)]
        reads += [(m, m.group(1), (m.group(2) or m.group(3) or '').strip(), True) for m in MAP_READ.finditer(function.body)]
        for m, leaf, index, is_map in reads:
            if is_map and (leaf not in maps or leaf in arrays or leaf in fixed or key_is_checked(function.body[:m.start()], leaf, index)):
                continue
            if not is_map and (leaf not in arrays or leaf in fixed or index == '0' or not index or re.match(r'[&=]', index)
                               or is_checked(function.body[:m.start()], leaf, index)):
                continue
            line = base.line_of(function, m.start())
            lines = sources[function.path]
            if (function.path, function.name, leaf, index) in seen or \
                    any(MARK.search(lines[i]) for i in range(max(0, line - 4), min(len(lines), line))):
                continue
            seen.add((function.path, function.name, leaf, index))
            hits.append((function.path, line, function.name, f'{leaf}[{index}]', lines[line - 1].strip()[:110]))

    def key_of(hit):
        return f"{hit[0]} {hit[2]} | {hit[3]}"

    new = base.drop_accepted([key_of(h) for h in hits], 'accepted_unchecked_indices.txt', arguments.accept)
    left = [h for h in sorted(hits) if key_of(h) in new]
    for path, line, name, read, text in left:
        print(f'{path}:{line} {name} | {read} | {text}')
    print(f'{len(hits)} places found, {len(left)} not read yet; {len(functions)} functions read', file=sys.stderr)
    return 1 if left else 0


if __name__ == '__main__':
    sys.exit(main())
