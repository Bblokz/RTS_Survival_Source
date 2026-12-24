"""Find UObject pointers that the garbage collector cannot see (they dangle once the object is freed).

Usage: python find_untracked_uobject_pointers.py [source root] [--all]
Kinds: RAW      raw pointer, TObjectPtr, TSubclassOf or TScriptInterface member without UPROPERTY
       STRUCT   struct member without UPROPERTY whose own (nested) members hold object pointers
       IFACE    raw interface pointer member (cannot be a UPROPERTY)
       PLAIN    object pointer in a struct or class that is not reflected at all; only shown with --all, because most
                live on the stack. One that is kept in a member or behind a shared pointer is listed as STRUCT or SHARED
       SHARED   struct with object pointers made with MakeShared, MakeUnique or new: its UPROPERTYs are never visited
       STATIC   static or global object pointer in a .cpp
       LAMBDA   deferred lambda that captures this without CreateWeakLambda, a raw object pointer, or everything;
                also one that is stored in a variable first and handed to the timer or delegate later
       DELEGATE BindRaw, CreateRaw or AddRaw: nothing stops the call once the bound object is gone
Hidden unless --all: a member with the text "gc-safe: <reason>" in the comment above it, the entries of ACCEPTED below
(checked by hand on 2026-12-22) and everything in a Tests folder.
Not covered: raw pointers in local variables (memory is only freed between frames, so they cannot dangle), and raw pointers
passed as extra arguments to CreateUObject, BindUObject or CreateStatic (all 60 were checked by hand on 2026-12-22).
"""
import os, re, sys

# Path suffix and text of the hit -> why the pointer cannot dangle. Check the reason again when that code changes.
ACCEPTED = {
    ('RTSAudioMixSubsystem.h', 'M_Mix'): 'every asset is also in the UPROPERTY M_KeepAlive',
    ('EnemyTrainingSquadDisplayComponent.h', 'M_LookCache'): 'every asset is also in the UPROPERTY M_KeptAssets',
    ('SurvivalSovietBaseComponent.h', 'M_FootprintAssets'): 'every asset is also in the UPROPERTY M_FootprintAssetRefs',
    ('Interfaces/Commands.h', 'M_Owner'): 'the owner is the Outer of its command data, so it lives as long',
    ('EnemyUnitAbilityAIComponent.h', 'Commands'): 'context lives on the stack of one evaluation',
    ('CoverFinderWorldSubsystem.h', 'M_ExplainConsoleCommand'): 'console object, not a UObject; unregistered in Deinitialize',
    ('FormationMovement.h', 'M_FormationEffectsStructReference'): 'copy of the controller UPROPERTY PlayerFormationEffects',
    ('RTSLocalController.inl', 'FPlayerFormationPositionEffects'): 'copy of the controller UPROPERTY PlayerFormationEffects',
    ('SurvivalPointsOfInterestSubsystem.h', 'M_Planner'): 'settings are a UPROPERTY of the subsystem, the world is weak',
    ('SurvivalPointsOfInterestSubsystem.cpp', 'FSurvivalPOIPlanner'): 'see M_Planner',
    ('FRTS_Collapse.h', 'CollapseFX'): 'assets belong to the owning actor, which is checked through a weak pointer first',
    ('FRTS_Collapse.cpp', 'Context'): 'assets belong to the owning actor, which is checked through a weak pointer first',
    ('FRTS_VerticalCollapse.cpp', 'Context'): 'assets belong to the owning actor, which is checked through a weak pointer first',
    ('TrainingMenuManager.h', 'M_EmptyTrainingOptionState'): 'never filled',
    ('CrashSuiteRunner.cpp', 'AddRaw'): 'test runner; both hooks are removed in its destructor',
    ('RTSNetStateChannel.h', 'M_EventSmoke'): 'pointer is only set inside a TGuardValue scope',
    ('SmallArmsProjectileManager.h', 'M_NetFlights'): 'the world of a stored hit is set to null, actors are weak',
    ('WeaponFlights.cpp', 'FRTSWeaponFlights'): 'the world of a stored hit is set to null, actors are weak',
    ('SurvivalSovietBasePreview.cpp', 'FSovietBasePreviewRunner'): 'preview tool; render targets are rooted by the capture rig',
    ('FlashbangComponent.cpp', 'Light'): 'weak lambda on the captured light itself',
    ('SovietShrapnelTurret.cpp', 'Audio'): 'weak lambda on the captured component itself',
    ('RTSFireMeasureWeapons.cpp', 'this'): 'handles are removed in the destructor',
    ('TrainingPreviewHelper.cpp', 'this'): 'member of the nomadic vehicle, which is checked through a weak pointer first',
    ('MutatorSettings.cpp', 'EmptyMutators'): 'never filled',
    ('RTSFieldTrenchSpline.cpp', 'RebuildingTrenches'): 'removed again at the end of the same call',
    ('ERTSCard.h', 'EnumPtr'): 'native enum, never collected',
    ('Enum_UnitType.h', 'EnumPtr'): 'native enum, never collected',
    ('RTSHostVisibilitySubsystem.cpp', 'SubsystemsReadByGameplay'): 'removed in Deinitialize',
    ('TargetUnion.h', 'FTargetUnion'): 'only used as a local variable',
    ('RTSNetClientWorld.cpp', 'OnLevelAddedToWorld'): 'removed in the destructor',
    ('RTSMatchRegistration.cpp', 'FNewMeshes::Drain'): 'static object, removed in Stop',
    ('MissionTimelineExportCommandlet.cpp', 'ExportObjectReference'): 'delegate is a member of the bound object itself',
    ('FViewportScreenshotTask.cpp', 'OnScreenshotCaptured'): 'removed in the destructor',
    ('UnitRosterShippingTestRunner.cpp', 'HandleActorSpawned'): 'removed in the destructor',
    ('MissionBase.cpp', 'MissionCallBack for AddLambda captures'): 'bound to an event of the captured object itself',
    ('LandscapeSplineToPointsNode.cpp', 'SamplingLambda'): 'the caller waits for the task before it goes on',
    ('AircraftSoundController.cpp', 'UpdateLambda'): 'member of the anim instance, which is checked through a weak pointer first',
    ('W_ArchiveNotificationHolder.cpp', 'OnRemove'): 'the pointer is only compared with the children, never used',
    ('WeaponNameMigrationCommandlet.cpp', 'WeaponEnumNameInPackage'): 'text, not an object',
}

args = [a for a in sys.argv[1:] if not a.startswith('--')]
ROOT = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'RTS_Survival')
SHOW_ALL = '--all' in sys.argv

HEAD = re.compile(r'\b(class|struct)\s+(?:alignas\s*\([^)]*\)\s*)?(?:[A-Z_]+_API\s+)?(\w+)\s*(?:final\s*)?(:[^;{]*)?$')
OBJ = r'(?:const\s+)?(?:class\s+|struct\s+)?([UA][A-Z]\w+)'
RAW = re.compile(r'\b' + OBJ + r'(?:\s+const)?\s*\*')
WRAP = re.compile(r'\b(TObjectPtr|TSubclassOf|TScriptInterface)\s*<')
IFACE = re.compile(r'(?<![\w:])(?:const\s+)?(I[A-Z][a-z]\w+)\s*\*')
NOTOBJ = {'UE', 'ANSICHAR', 'UTF8CHAR', 'UPTRINT', 'UClassFlags'}


def strip(text):
    """Blank comments and strings, keeping offsets and newlines."""
    def blank(m):
        return re.sub(r'[^\n]', ' ', m.group(0))
    return re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])\'', blank, text, flags=re.S)


def drop_macro(stmt):
    """Remove a leading reflection macro with balanced brackets; returns (rest, macro names)."""
    names = []
    while True:
        m = re.match(r'\s*(U[A-Z]+|GENERATED_\w+)\s*\(', stmt)
        if not m:
            m2 = re.match(r'\s*(public|private|protected)\s*:', stmt)
            if m2:
                stmt = stmt[m2.end():]
                continue
            return stmt.strip(), names
        depth, i = 1, m.end()
        while i < len(stmt) and depth:
            depth += {'(': 1, ')': -1}.get(stmt[i], 0)
            i += 1
        names.append(m.group(1))
        stmt = stmt[i:]


types, statics, deferred, shared, raw_delegates = {}, [], [], [], []


def parse(path):
    raw = open(path, encoding='utf-8-sig', errors='replace').read()
    text = strip(raw)
    text = re.sub(r'^[ \t]*#(?:[^\n\\]|\\.|\\\n)*', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), text, flags=re.M)
    lines = raw.split('\n')
    lambdas(path, text)
    named_lambdas(path, text)
    for m in re.finditer(r'\b(?:BindRaw|CreateRaw|AddRaw)\s*\(([^;]*)', text):
        raw_delegates.append((path, text.count('\n', 0, m.start()) + 1, ' '.join(m.group(0).split())[:120]))
    for m in re.finditer(r'\b(?:MakeShared|MakeUnique|new)\s*<?\s*(F[A-Z]\w+)\b', text):
        shared.append((path, text.count('\n', 0, m.start()) + 1, m.group(1)))
    stack, start, i, n, paren = [], 0, 0, len(text), 0
    while i < n:
        c = text[i]
        if c == '(':
            paren += 1
        elif c == ')':
            paren -= 1
        elif c == '{' and paren == 0:
            head = text[start:i]
            rest, macros = drop_macro(head)
            m = HEAD.search(rest)
            if re.match(r'\s*(inline\s+)?namespace\b', rest) or rest.startswith('extern'):
                stack.append(('ns', None))
            elif m and 'enum' not in rest.split(m.group(1))[0] and '(' not in rest.split(m.group(1), 1)[1]:
                info = dict(name=m.group(2), reflected='UCLASS' in macros or 'USTRUCT' in macros or 'UINTERFACE' in macros,
                            path=path, members=[], bases=re.findall(r'\b([A-Z]\w+)\b', m.group(3) or ''), lines=lines)
                types.setdefault(info['name'], []).append(info)
                stack.append(('type', info))
            else:
                # function body, initializer or enum: skip to the matching brace
                depth, j = 1, i + 1
                while j < n and depth:
                    depth += {'{': 1, '}': -1}.get(text[j], 0)
                    j += 1
                body = text[i:j]
                if ')' in rest:
                    for s in re.finditer(r'\bstatic\s+(?!const(?:expr)?\s+(?:F|float|int|bool|double|TCHAR))([^;=({]*)[;=({]', body):
                        if RAW.search(s.group(1)) or WRAP.search(s.group(1)):
                            statics.append((path, text.count('\n', 0, i + s.start()) + 1, ' '.join(s.group(1).split())))
                    if stack and stack[-1][0] == 'type' or not stack or stack[-1][0] == 'ns':
                        i = j
                        start = j
                        continue
                i = j
                continue        # an initializer such as "= {}" stays part of the statement
            start = i + 1
        elif c == '}' and paren == 0:
            if stack:
                stack.pop()
            start = i + 1
        elif c == ';' and paren == 0:
            stmt, macros = drop_macro(text[start:i])
            line = text.count('\n', 0, i) + 1
            if stmt and stack and stack[-1][0] == 'type':
                member(stack[-1][1], stmt, 'UPROPERTY' in macros, line)
            elif stmt and '(' not in stmt.split('=')[0] and not re.match(r'(class|struct|enum|using|typedef|template|friend|extern)\b', stmt):
                left = stmt.split('=')[0]
                if RAW.search(left) or WRAP.search(left):
                    statics.append((path, line, ' '.join(left.split())))
            start = i + 1
        i += 1


DEFER = re.compile(r'\b(BindLambda|CreateLambda|AddLambda|AsyncTask|Async|AsyncThread|SetTimer|SetTimerForNextTick|RequestAsyncLoad|'
                   r'AsyncLoad|LaunchTask|Launch|AddTicker|ExecuteOnGameThread|FFunctionGraphTask::CreateAndDispatchWhenReady|ENQUEUE_RENDER_COMMAND)\s*(?:\([^()]*\)\s*)?\(')


NAMED = re.compile(r'\b(?:auto|TFunction\s*<[^;=]*>)\s*(?:const\s*)?&?\s*(\w+)\s*=\s*\[([^\[\]]*)\]')


def captured_raw(capture, before, weak):
    """Captured names that can dangle: this (unless the lambda is weak), raw object pointers, or a default capture."""
    bad = []
    for item in (x.strip() for x in capture.split(',')):
        name = item.split('=')[0].strip()
        if name == 'this' and not weak or item in ('=', '&'):
            bad.append(item)
        elif re.fullmatch(r'\w+', name) and re.search(
                r'\b(?:[UA][A-Z]\w+|auto)(?:\s+const)?\s*\*\s*(?:const\s+)?' + name + r'\b|\bTObjectPtr<[^;=()]*>&?\s*' + name + r'\b', before):
            bad.append(name)
    return bad


def named_lambdas(path, text):
    """Lambdas that are stored in a variable and handed to a deferred call further down in the same function."""
    for m in NAMED.finditer(text):
        end = text.find('\n}', m.end())
        rest = text[m.end():end if end > 0 else len(text)]
        for call in DEFER.finditer(rest):
            arguments = rest[call.end():rest.find(';', call.end())]
            if not re.search(r'\b' + m.group(1) + r'\b', arguments):
                continue
            before = text[max(0, text.rfind('\n}\n', 0, m.start())):m.start()]
            weak = 'WeakLambda' in arguments
            bad = captured_raw(m.group(2), before, weak)
            if bad:
                deferred.append((path, text.count('\n', 0, m.start()) + 1,
                                 m.group(1) + ' for ' + call.group(1) + ' captures ' + ', '.join(bad)))
            break


def lambdas(path, text):
    """Deferred lambdas that capture this, a raw object pointer, or everything."""
    for m in DEFER.finditer(text):
        depth, i = 1, m.end()
        while i < len(text) and depth:
            c = text[i]
            if c == '[' and depth <= 3 and text[i - 1] in ' \t\n(,' and re.match(r'\[[^\[\]]*\]\s*(\(|\{|mutable)', text[i:i + 600]):
                capture = text[i + 1:text.index(']', i)]
                before = text[max(0, text.rfind('\n}\n', 0, i)):i]
                weak = 'CreateWeakLambda' in text[m.start():i] or 'BindWeakLambda' in text[m.start():i]
                bad = captured_raw(capture, before, weak)
                if bad:
                    deferred.append((path, text.count('\n', 0, i) + 1, m.group(1) + ' captures ' + ', '.join(bad)))
                break
            depth += {'(': 1, ')': -1}.get(c, 0)
            i += 1


def member(info, stmt, tracked, line):
    if re.match(r'(class|struct|enum|using|typedef|template|friend|static\s+constexpr|return)\b', stmt) and not re.match(r'(class|struct)\s+\w+\s*\*', stmt):
        return
    left = re.split(r'=|\{', stmt, 1)[0]
    # A function declaration has brackets outside template arguments; TFunction<...()> members do not.
    flat, depth = '', 0
    for ch in left:
        if ch == '<':
            depth += 1
        elif ch == '>':
            depth = max(0, depth - 1)
        elif depth == 0:
            flat += ch
    if '(' in flat or 'operator' in flat:
        return
    info['members'].append((' '.join(left.split()), tracked, line))


for folder, _, files in os.walk(ROOT):
    for f in files:
        if f.endswith(('.h', '.cpp', '.inl')):
            parse(os.path.join(folder, f))

BYVALUE = re.compile(r'\bF[A-Z]\w+')


def direct(decl):
    if 'TWeakObjectPtr' in decl or 'TSoft' in decl or 'TWeakInterfacePtr' in decl or 'TStrongObjectPtr' in decl or 'TFunction' in decl or 'TDelegate' in decl:
        decl = re.sub(r'(TWeakObjectPtr|TSoftObjectPtr|TSoftClassPtr|TWeakInterfacePtr|TStrongObjectPtr|TFunctionRef|TFunction|TDelegate)\s*<[^<>]*(?:<[^<>]*>[^<>]*)*>', '', decl)
    m = RAW.search(decl)
    if m and m.group(1) not in NOTOBJ:
        return True
    return bool(WRAP.search(decl))


memo = {}


def holds(name, path):
    """Whether a struct holds strong object pointers by value, itself or nested."""
    # Several files define a private struct with the same name (FPending): the one in the asking file wins.
    same_file = [info for info in types.get(name, []) if info['path'] == path]
    key = (name, path if same_file else '')
    if key in memo:
        return memo[key]
    memo[key] = False
    memo[key] = any(
        any(direct(decl) or any(holds(t, info['path']) for t in values(decl)) for decl, _, _ in info['members'])
        or any(holds(b, info['path']) for b in info['bases'] if b.startswith('F'))
        for info in same_file or types.get(name, []))
    return memo[key]


def values(decl):
    """Struct types held by value; pointers to structs and weak wrappers are skipped."""
    decl = re.sub(r'TWeakPtr\s*<[^<>]*>', '', decl)
    return [m.group(0) for m in BYVALUE.finditer(decl) if not re.match(r'\s*(const\s*)?[*&]', decl[m.end():])]


out = []
for info in (i for same_name in types.values() for i in same_name):
    for decl, tracked, line in info['members']:
        kind = None
        if tracked and info['reflected']:
            continue
        if direct(decl):
            kind = 'RAW' if info['reflected'] else 'PLAIN'
        elif IFACE.search(decl) and 'TWeak' not in decl:
            kind = 'IFACE'
        elif any(holds(t, info['path']) for t in values(decl)):
            kind = 'STRUCT' if info['reflected'] else 'PLAIN'
        if kind:
            out.append((kind, info['path'], line, info['name'] + ' :: ' + decl, info['lines']))
for path, line, name in shared:
    if holds(name, path):
        out.append(('SHARED', path, line, name, open(path, encoding='utf-8-sig', errors='replace').read().split('\n')))
for kind, path, line, decl in [('STATIC', *s) for s in statics] + [('LAMBDA', *d) for d in deferred] \
        + [('DELEGATE', *d) for d in raw_delegates]:
    out.append((kind, path, line, decl, open(path, encoding='utf-8-sig', errors='replace').read().split('\n')))

shown = 0
for kind, path, line, what, lines in sorted(out, key=lambda o: (o[0], o[1], o[2])):
    accepted = 'gc-safe:' in ' '.join(lines[max(0, line - 5):line])\
        or kind == 'PLAIN' or '/Tests/' in path.replace(os.sep, '/') \
        or any(path.replace(os.sep, '/').endswith(end) and text in what for end, text in ACCEPTED)
    if accepted and not SHOW_ALL:
        continue
    shown += 1
    print(f"{kind}\t{os.path.relpath(path, ROOT).replace(os.sep, '/')}:{line}\t{what}")
print(f'{shown} untracked, {len(types)} types scanned', file=sys.stderr)
sys.exit(1 if shown else 0)
