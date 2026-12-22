"""Finds containers that can change while a loop or a reference still uses their memory.

LOOP: a range-for over a member container whose body calls code that can change that container.
EVENT: a range-for over a member container whose body destroys or damages something or fires an event, which can run any code.
INDEX: a loop from the last item to the first whose body can remove other items, without IsValidIndex.
REFOUT: a reference into a growing list used after damage, destruction or an event.
REF:  a reference or pointer to an item of a member container that is used after code that can change the container.

The search follows function names, not types, so it reports places to read, not proven faults.
Mark a place that is safe with `reentrancy-safe: <reason>` in a comment on the line or up to three lines above it.
Run from Source. Exits 0 when nothing is reported.
"""
import argparse
import collections
import os
import re
import sys

SKIP_DIRS = re.compile(r'UnitTests|[\\/]Tests|Smoke|[\\/]Procedural|CampaignGeneration')
MUTATORS = (r'Add|AddUnique|Emplace|Append|Insert|Push|Remove|RemoveAt|RemoveAtSwap|RemoveSwap|RemoveSingle|RemoveSingleSwap|'
            r'RemoveAll|RemoveAllSwap|RemoveAndCopyValue|Empty|Reset|SetNum|Pop|FindOrAdd|AddDefaulted|AddDefaulted_GetRef|Add_GetRef|'
            r'Emplace_GetRef|Dequeue|Heapify|HeapPush|HeapPop|Shrink|Compact')
# In UE 5.5 a TArray only moves its memory when it grows, or shrinks to nothing or with more than 64 spare items.
GROWERS = re.compile(r'\b(\w+)\s*(?:\.|->)\s*(?:Add\w*|Emplace\w*|Append|Insert\w*|Push|SetNum\w*|FindOrAdd|HeapPush|Reserve)\s*(?:<[^<>]*>)?\s*\(')
KEYWORDS = {'if', 'for', 'while', 'switch', 'return', 'sizeof', 'not', 'and', 'or', 'catch', 'constexpr', 'TEXT', 'IsValid',
            'Cast', 'MoveTemp', 'UE_LOG', 'Num', 'IsEmpty', 'Get', 'Contains', 'Find', 'FindRef', 'static_cast', 'check'}
# Names shared by many unrelated classes: following them would connect everything with everything.
COMMON = {'Init', 'Initialize', 'BeginPlay', 'EndPlay', 'Tick', 'TickComponent', 'Update', 'Reset', 'Stop', 'Start', 'Execute',
          'Destroy', 'GetName', 'GetWorld', 'Add', 'Remove', 'Empty', 'Broadcast', 'Run', 'Super', 'Apply', 'Setup', 'SetText'}


def strip(text):
    """Blanks comments and strings; keeps every line in place."""
    def blank(match):
        return re.sub(r'[^\n]', ' ', match.group(0))
    return re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"', blank, text, flags=re.S)


def match_brace(text, start):
    depth = 0
    for i in range(start, len(text)):
        if text[i] == '{':
            depth += 1
        elif text[i] == '}':
            depth -= 1
            if depth == 0:
                return i
    return len(text)


FUNCTION = re.compile(r'^[ \t]*(?:[\w:<>,\*&\s\[\]]+?[\s\*&])?((?:\w+(?:<[\w, ]*>)?::)*~?\w+)\s*\(([^;{}]*)\)\s*(?:const\s*)?(?:override\s*)?'
                      r'(?:noexcept\s*)?(?::[^;{}]*(?:\{[^{}]*\}[^;{}]*)*)?\s*\{', re.M)


class Function:
    def __init__(self, name, path, start, body, text):
        self.name, self.path, self.start, self.body, self.text = name, path, start, body, text
        self.short = name.split('::')[-1]
        self.calls = {c for c in re.findall(r'\b(~?[A-Za-z_]\w*)\s*(?:<[^<>;()]*>)?\s*\(', body) if c not in KEYWORDS}
        self.grows = set(GROWERS.findall(body))
        self.mutates = set(re.findall(r'\b(\w+)\s*(?:\.|->)\s*(?:' + MUTATORS + r')\s*(?:<[^<>]*>)?\s*\(', body))
        self.mutates |= set(re.findall(r'(?:^|[;{}])\s*(M_\w+)\s*=[^=]', body))
        self.mutates |= set(re.findall(r'MoveTemp\((M_\w+)\)|Swap\((M_\w+)', body) and
                            [a or b for a, b in re.findall(r'MoveTemp\((M_\w+)\)|Swap\((M_\w+)', body)])


def load(root):
    functions, sources = [], {}
    for folder, _, names in os.walk(root):
        if SKIP_DIRS.search(folder):
            continue
        for name in names:
            if not name.endswith(('.cpp', '.h', '.inl')):
                continue
            path = os.path.join(folder, name).replace('\\', '/')
            raw = open(path, encoding='utf-8-sig', errors='replace').read()
            text = strip(raw)
            sources[path] = raw.split('\n')
            position = 0
            while True:
                found = FUNCTION.search(text, position)
                if not found:
                    break
                short = found.group(1).split('::')[-1]
                if short in KEYWORDS or short in ('else', 'do'):
                    position = found.end()
                    continue
                opening = found.end() - 1
                closing = match_brace(text, opening)
                functions.append(Function(found.group(1), path, opening, text[opening:closing + 1], text))
                position = closing
    return functions, sources


def reach_mutation(call, container, by_name, kind, depth, memo, cap=6):
    """The shortest chain of function names from call to code that changes ('mutates') or grows ('grows') container, or None."""
    key = (call, container, kind)
    if key in memo:
        return memo[key]
    queue, seen = collections.deque([(call, (call,))]), {call}
    result = None
    while queue:
        name, chain = queue.popleft()
        if any(container in getattr(f, kind) for f in by_name.get(name, ())):
            result = chain
            break
        if len(chain) >= depth:
            continue
        for function in by_name.get(name, ()):
            for nxt in function.calls:
                if nxt in seen or nxt in COMMON or nxt not in by_name or len(by_name[nxt]) > cap:
                    continue
                seen.add(nxt)
                queue.append((nxt, chain + (nxt,)))
    memo[key] = result
    return result


def is_marked(lines, line):
    return any('reentrancy-safe' in lines[i] for i in range(max(0, line - 4), min(len(lines), line + 1)))


def line_of(function, offset):
    return function.text.count('\n', 0, function.start + offset) + 1


LOOP = re.compile(r'\bfor\s*\(\s*([^;()]*?[\s&\*])(\w+|\[[^\]]*\])\s*:\s*((?:\w+(?:\.|->))*)(\w+)\s*\)')
REF = re.compile(r'(?:&|\*)\s*(?:const\s+)?(\w+)\s*=\s*&?\*?\s*((?:\w+(?:\.|->))*)(\w+)\s*(?:\[[^\]]+\]|\.\s*(?:Find|FindOrAdd|FindChecked|'
                 r'Add_GetRef|AddDefaulted_GetRef|Emplace_GetRef|Last|Top|FindByPredicate|FindByKey)\s*\()')


def body_calls(body):
    return [(m.start(), m.group(1)) for m in re.finditer(r'\b(~?[A-Za-z_]\w*)\s*(?:<[^<>;()]*>)?\s*\(', body)
            if m.group(1) not in KEYWORDS and m.group(1) not in COMMON]


def leaves_after(body, offset, is_loop):
    """True when nothing uses the item after the change: its block ends in return or break, or for a REF also in continue."""
    leaving = r'\b(return\b[^;]*|break)\s*;$' if is_loop else r'\b(return\b[^;]*|break|continue)\s*;$'
    depth = 0
    for i in range(offset, len(body)):
        if body[i] == '{':
            depth += 1
        elif body[i] == '}':
            depth -= 1
            if depth < 0:
                tail = body[offset:i].rstrip()
                return bool(re.search(leaving, tail))
    return False


# Calls that can run any other code of the game: death, damage and events. Names cannot tell where they end.
OUTWARD = re.compile(r'\b(Destroy|TakeDamage|ApplyDamage|ApplyPointDamage|ApplyRadialDamage|Broadcast|ExecuteIfBound|DestroyComponent|EndPlay|'
                     r'\w*(?:Kill|Trigger\w*Destroy|UnitDies|Die)\w*)\s*\(')


def scan_outward(functions, sources):
    """Range-for loops over a member container that call death, damage or events on the way."""
    mutated = {c for f in functions for c in f.mutates}
    hits = []
    for function in functions:
        for m in LOOP.finditer(function.body):
            container = m.group(4)
            if container not in mutated or not container.startswith('M_') and not re.search(r'\bM_|this->', m.group(3)):
                continue
            opening = function.body.find('{', m.end())
            if opening < 0 or function.body[m.end():opening].strip():
                continue
            inner = function.body[opening:match_brace(function.body, opening) + 1]
            found = next((o for o in OUTWARD.finditer(inner) if not leaves_after(inner, o.start(), True)), None)
            if found:
                hits.append(('EVENT', function, line_of(function, m.start()), container, found.group(1)))
    return [h for h in hits if not is_marked(sources[h[1].path], h[2])]


def scan_ref_outward(functions, sources, near=3):
    """A reference into a growing member container that is used again after code that deals damage, destroys or broadcasts."""
    grown = {c for f in functions for c in f.grows}
    by_name = collections.defaultdict(list)
    for function in functions:
        by_name[function.short].append(function)

    def goes_out(call, steps, seen):
        if call in seen or 'Async' in call or not 0 < len(by_name.get(call, ())) <= near:
            return None
        seen.add(call)
        for function in by_name[call]:
            hit = OUTWARD.search(function.body)
            if hit:
                return [call, hit.group(1)]
            for nxt in function.calls if steps else ():
                chain = goes_out(nxt, steps - 1, seen)
                if chain:
                    return [call] + chain
        return None

    memo, hits = {}, []
    for function in functions:
        body = function.body
        for m in REF.finditer(body):
            item, container = m.group(1), m.group(3)
            if container not in grown or not container.startswith('M_'):
                continue
            level, stop = 0, len(body)
            for i in range(m.start(), len(body)):
                level += {'{': 1, '}': -1}.get(body[i], 0)
                if level < 0:
                    stop = i
                    break
            life = body[:stop]
            begin = max(life.find(';', m.end()), m.end())
            for offset, call in body_calls(life):
                if offset < begin:
                    continue
                if call not in memo:
                    memo[call] = [call] if OUTWARD.match(call + '(') else goes_out(call, 2, set())
                close = life.find(';', offset)
                if memo[call] and close > 0 and not leaves_after(body, offset, False) \
                        and re.search(r'\b' + re.escape(item) + r'\b(?!\s*=[^=])', life[close:]):
                    hits.append(('REFOUT', function, line_of(function, m.start()), f'{item} in {container}', ' > '.join(memo[call])))
                    break
    return [h for h in hits if not is_marked(sources[h[1].path], h[2])]


BACKWARD = re.compile(r'\bfor\s*\(\s*(?:int32|auto|int)\s+(\w+)\s*=\s*((?:\w+(?:\.|->))*)(\w+)\.Num\(\)\s*-\s*1\s*;')


def scan_index(functions, sources, depth):
    """Loops from the last item to the first whose body can remove other items: the next index may then be past the end."""
    by_name = collections.defaultdict(list)
    for function in functions:
        by_name[function.short].append(function)
    memo, hits = {}, []
    for function in functions:
        for m in BACKWARD.finditer(function.body):
            index, container = m.group(1), m.group(3)
            opening = function.body.find('{', m.end())
            if opening < 0 or not container.startswith('M_'):
                continue
            inner = function.body[opening:match_brace(function.body, opening) + 1]
            if re.search(re.escape(container) + r'\.IsValidIndex\(\s*' + index, inner):
                continue
            found = None
            for offset, call in body_calls(inner):
                if call in by_name and len(by_name[call]) <= 25 and not leaves_after(inner, offset, True):
                    found = reach_mutation(call, container, by_name, 'mutates', depth, memo, 25)
                    if found:
                        break
            outward = next((o.group(1) for o in OUTWARD.finditer(inner) if not leaves_after(inner, o.start(), True)), None)
            if found or outward:
                hits.append(('INDEX', function, line_of(function, m.start()), container, ' > '.join(found) if found else outward))
    return [h for h in hits if not is_marked(sources[h[1].path], h[2])]


def scan(functions, sources, depth, kind='mutates', cap=6):
    by_name = collections.defaultdict(list)
    for function in functions:
        by_name[function.short].append(function)
    memo, hits = {}, []
    mutated = {c for f in functions for c in getattr(f, kind)}

    def first_change(container, body, begin, is_loop):
        direct = re.compile(r'\b' + re.escape(container) + r'\s*(?:\.|->)\s*(?:' + MUTATORS + r')\s*(?:<[^<>]*>)?\s*\(')
        if kind == 'grows':
            direct = re.compile(GROWERS.pattern.replace(r'(\w+)', re.escape(container), 1))
        for m in direct.finditer(body, begin):
            if not leaves_after(body, m.start(), is_loop):
                yield m.start(), 'direct'
        for offset, call in body_calls(body):
            if offset < begin or call not in by_name or len(by_name[call]) > cap:
                continue
            chain = reach_mutation(call, container, by_name, kind, depth, memo, cap)
            if chain and not leaves_after(body, offset, is_loop):
                yield offset, ' > '.join(chain)

    for function in functions:
        body = function.body
        for m in LOOP.finditer(body):
            container = m.group(4)
            if container not in mutated or not container.startswith(('M_',)) and not re.search(r'\bM_|this->', m.group(3)):
                continue
            opening = body.find('{', m.end())
            if opening < 0 or body[m.end():opening].strip():
                continue
            inner = body[opening:match_brace(body, opening) + 1]
            for offset, chain in first_change(container, inner, 0, True):
                hits.append(('LOOP', function, line_of(function, m.start()), container, chain))
                break
        for m in REF.finditer(body):
            item, container = m.group(1), m.group(3)
            if container not in mutated or not container.startswith('M_'):
                continue
            end = body.find(';', m.end())
            # The item lives until the end of the block it is declared in.
            level, stop = 0, len(body)
            for i in range(m.start(), len(body)):
                if body[i] == '{':
                    level += 1
                elif body[i] == '}':
                    level -= 1
                    if level < 0:
                        stop = i
                        break
            life = body[:stop]
            for offset, chain in first_change(container, life, end if end > 0 else m.end(), False):
                close = life.find(';', offset)
                if close > 0 and re.search(r'\b' + re.escape(item) + r'\b(?!\s*=[^=])', life[close:]):
                    hits.append(('REF', function, line_of(function, m.start()), f'{item} in {container}', chain))
                    break
    return [h for h in hits if not is_marked(sources[h[1].path], h[2])]


def drop_accepted(keys, file_name, accept):
    """Handle the list of places that were read and judged safe. Returns the keys that are not on it; accept adds them all."""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), file_name)
    known = set()
    if os.path.exists(path):
        with open(path, encoding='utf-8') as file:
            known = {line.rstrip('\n') for line in file if line.strip() and not line.startswith('#')}
    if accept:
        with open(path, 'w', encoding='utf-8', newline='\n') as file:
            file.write('# Places that a person or agent read and judged safe. Add with --accept, only after reading them.\n')
            file.writelines(key + '\n' for key in sorted(known | set(keys)))
        return set()
    return set(keys) - known


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--depth', type=int, default=6, help='how many calls deep to follow')
    parser.add_argument('--grow', action='store_true',
                        help='only changes that can move the memory, followed through names shared by up to 25 functions')
    parser.add_argument('--root', default='RTS_Survival')
    parser.add_argument('--accept', action='store_true', help='put every place found on the accepted list; read them first')
    arguments = parser.parse_args()
    functions, sources = load(arguments.root)
    if arguments.grow:
        hits = scan(functions, sources, arguments.depth, 'grows', 25)
    else:
        hits = scan(functions, sources, arguments.depth) + scan_outward(functions, sources)
        hits += scan_index(functions, sources, arguments.depth) + scan_ref_outward(functions, sources)
    def key_of(hit):
        return f"{hit[0]} {hit[1].path.replace(os.sep, '/')} {hit[1].name} | {hit[3]}"

    new = drop_accepted([key_of(h) for h in hits], 'accepted_container_reentrancy.txt', arguments.accept)
    print(f'{len(hits)} places found, {len([h for h in hits if key_of(h) in new])} not read yet', file=sys.stderr)
    hits = [h for h in hits if key_of(h) in new]
    for kind, function, line, what, chain in sorted(hits, key=lambda h: (h[0], h[1].path, h[2])):
        print(f'{kind} {function.path}:{line} {function.name} | {what} | {chain}')
    print(f'{len(hits)} places, {len(functions)} functions read', file=sys.stderr)
    return 1 if hits else 0


if __name__ == '__main__':
    sys.exit(main())
