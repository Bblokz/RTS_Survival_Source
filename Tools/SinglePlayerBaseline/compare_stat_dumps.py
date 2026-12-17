"""Compares two stat table dumps written with -StatTablesDump=<file> (UStatTablesDumpSubsystem).

Prints "identical" and exits 0 when the files hold the same bytes; otherwise prints the first differing lines with
their section|kind|owner|key prefix and exits 1 (2 when a file cannot be read).
Usage: python compare_stat_dumps.py before.txt after.txt [--max 40]
"""
import argparse
import re
import sys

PREFIX_FIELD_COUNT = 4
VALUE_PREVIEW_LENGTH = 220
TOKEN_SPLIT = re.compile(r"[(),]")


def read_lines(path):
    with open(path, "rb") as dump_file:
        return dump_file.read().decode("utf-8", errors="replace").split("\n")


def split_line(line):
    """Returns (prefix, rest): the section|kind|owner|key fields and what follows them."""
    if line.startswith("#"):
        return line.split("=", 1)[0].split(":", 1)[0], line
    fields = line.split("|", PREFIX_FIELD_COUNT)
    if len(fields) <= PREFIX_FIELD_COUNT:
        return line, ""
    return "|".join(fields[:PREFIX_FIELD_COUNT]), fields[PREFIX_FIELD_COUNT]


def index_lines(lines):
    indexed = {}
    order = []
    for line in lines:
        if line == "":
            continue
        prefix, rest = split_line(line)
        # A repeated prefix (should not happen) is kept apart instead of overwritten.
        unique_prefix = prefix
        repeat = 1
        while unique_prefix in indexed:
            repeat += 1
            unique_prefix = "%s#%d" % (prefix, repeat)
        indexed[unique_prefix] = rest
        order.append(unique_prefix)
    return indexed, order


def first_difference(old_text, new_text):
    limit = min(len(old_text), len(new_text))
    for position in range(limit):
        if old_text[position] != new_text[position]:
            return position
    return limit


def preview(text, position):
    start = max(0, position - 60)
    end = min(len(text), start + VALUE_PREVIEW_LENGTH)
    return ("..." if start > 0 else "") + text[start:end] + ("..." if end < len(text) else "")


def describe_change(prefix, old_rest, new_rest):
    position = first_difference(old_rest, new_rest)
    same_tokens = sorted(TOKEN_SPLIT.split(old_rest)) == sorted(TOKEN_SPLIT.split(new_rest))
    note = "  [same fields in another order: a map or array was built in a different order]" if same_tokens else ""
    return ["CHANGED %s (first difference at column %d)%s" % (prefix, position, note),
            "    old: " + preview(old_rest, position),
            "    new: " + preview(new_rest, position)]


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("old_dump")
    parser.add_argument("new_dump")
    parser.add_argument("--max", type=int, default=40, help="differing lines to print (default 40)")
    arguments = parser.parse_args()

    try:
        old_lines = read_lines(arguments.old_dump)
        new_lines = read_lines(arguments.new_dump)
    except OSError as error:
        print("ERROR could not read a dump: %s" % error)
        return 2

    for name, lines in (("old", old_lines), ("new", new_lines)):
        last_line = next((line for line in reversed(lines) if line), "")
        if not last_line.startswith("# END "):
            print("WARNING the %s dump has no '# END' line: it is cut off or not a stat table dump" % name)

    if old_lines == new_lines:
        print("identical (%d lines)" % len([line for line in old_lines if line]))
        return 0

    old_index, old_order = index_lines(old_lines)
    new_index, new_order = index_lines(new_lines)
    differences = []
    for prefix in old_order:
        if prefix not in new_index:
            differences.append(["ONLY IN OLD %s" % prefix])
        elif old_index[prefix] != new_index[prefix]:
            differences.append(describe_change(prefix, old_index[prefix], new_index[prefix]))
    for prefix in new_order:
        if prefix not in old_index:
            differences.append(["ONLY IN NEW %s" % prefix])
    if not differences:
        differences.append(["Same entries in a different line order, or different line endings."])

    for difference in differences[:arguments.max]:
        for text in difference:
            print(text)
    print("DIFFERENT: %d differing lines (%d shown); old has %d lines, new has %d lines"
          % (len(differences), min(len(differences), arguments.max), len(old_order), len(new_order)))
    return 1


if __name__ == "__main__":
    sys.exit(main())
