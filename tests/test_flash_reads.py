#!/usr/bin/env python3
"""Check that the ESP8266 firmware never reads flash memory the unsafe way.

Why this matters
----------------
Tables marked PROGMEM stay in flash memory. The ESP8266 can read flash
memory only in whole, aligned 32-bit words: a 1-byte or 2-byte read stops
the panel with exception 3 (LoadStoreError). That happened on main after
PR 85: every ESP8266 build restarted into safe mode about 20 seconds after
start, as soon as the clock screen drew its weather picture.

Safe ways to read such a table are the core's flash functions: memcpy_P(),
memcmp_P(), strcmp_P(), strncpy_P() and the like, pgm_read_byte() and
pgm_read_dword(). They read whole words and pick the bytes out.

What this test checks in every source file of src/
--------------------------------------------------
1. pgm_read_word() is not used: Arduino_GFX.h (the screen library) turns
   it on ESP8266 into a plain 16-bit read (the PR 85 crash).
2. No value is read from a flash table directly, for example
   ``table[i]``, ``row.field``, ``entry->field`` or ``memcmp(a, table, n)``
   (memcmp() and the other plain memory functions read byte by byte).
   The test follows a table through the names it gets in the code:
   - a loop variable: ``for (const auto& n : table)``;
   - a function that returns the table: ``cities()``;
   - a pointer into it: ``const City* entry = cities() + i``;
   - a parameter of a firmware function it is handed to:
     ``qrRow(kSetupQrRows, y)`` makes ``rows`` in qrRow() a flash table;
   - a structure field that points to it: ``{kSmoothBigGlyphs, 14, ...}``
     makes ``font.glyphs`` a flash table. A field name that two
     structures share (like ``data``) is not followed: the test cannot
     tell which structure a use belongs to.
   Allowed: taking the address (``&table[i].id``), sizeof, and handing the
   table to one of the safe flash functions above (but not as the length).
3. The safe flash functions are not replaced by plain ones (for example
   ``#define memcpy_P memcpy``) in code built for the ESP8266. On the
   ESP8266 memcpy_P is a function, not a macro, so ``#ifndef memcpy_P`` is
   true there too and does not protect such a replacement.

Code that the ESP8266 build never compiles (the host branch of
``#ifdef ARDUINO ... #else``, ESP32-only parts) is not checked: there,
flash memory is ordinary memory. The test reads only the source text; it
cannot see what the compiler makes of it. Before checking the firmware it
checks itself on small examples (see EXAMPLES at the end).

Run: python3 tests/test_flash_reads.py (no device, no network).
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SUFFIXES = (".cpp", ".h", ".c", ".ino")

# Rule 1: the macro that Arduino_GFX.h turns into a plain 16-bit read.
BANNED_MACRO = re.compile(r"\bpgm_read_word(_near|_far)?\b")

# Rule 2: the safe flash functions. The number is the position (from 0)
# of the length argument, which is read as a plain value; None: no length.
SAFE_CALLS = {
    "memcpy_P": 2, "memcmp_P": 2, "strncpy_P": 2, "strncmp_P": 2,
    "strnlen_P": 1, "strcpy_P": None, "strcmp_P": None, "strlen_P": None,
    "pgm_read_byte": None, "pgm_read_dword": None, "sizeof": None,
}

# Plain memory functions: they read every byte themselves, so a flash
# table handed to one of them is read the unsafe way.
PLAIN_CALLS = {
    "memcpy", "memcmp", "memmove", "memchr", "strcmp", "strncmp", "strcpy",
    "strncpy", "strlen", "strnlen", "strcat", "strncat", "strchr", "strrchr",
    "strstr", "strcasecmp", "strncasecmp", "strdup", "atoi", "atol", "atof",
    "strtol", "strtoul", "strtod", "strtof", "sscanf",
}

# Rule 3: names that must stay the core's own flash functions.
REPLACED = re.compile(
    r"#\s*define\s+(memcpy_P|memcmp_P|strcpy_P|strncpy_P|strcmp_P|"
    r"strncmp_P|strlen_P|strnlen_P|pgm_read_\w+)\b")

# A table kept in flash: its name, one or more [...] and PROGMEM
# (MINI_QR_FLASH in src/MiniSetup.h is another name for PROGMEM).
TABLE = re.compile(
    r"\b(\w+)\s*(?:\[[^\]]*\]\s*)+(?:PROGMEM|MINI_QR_FLASH)\b")

# Macros that the ESP8266 build has (ESP8266_MACROS), and macros that only
# the other builds have (OTHER_MACROS). Used to skip code the ESP8266
# build does not compile.
ESP8266_MACROS = {"ARDUINO", "ARDUINO_ARCH_ESP8266", "ESP8266", "PSTR"}
OTHER_MACROS = {"ARDUINO_ARCH_ESP32"}


# ---- step 1: the code without comments and text -------------------------

def blank(text):
    """Return `text` with every character except line breaks made a space.

    Positions and line numbers stay the same, so a problem found later is
    reported at the right line.
    """
    return re.sub(r"[^\n]", " ", text)


def strip_comments(text):
    """Blank out comments and the inside of quoted text and characters.

    What is left is only code, so a table name inside a comment or a
    string is not taken for a use of the table.
    """
    pattern = re.compile(
        r'//[^\n]*'                              # a line comment
        r'|/\*.*?\*/'                            # a block comment
        r'|\bR"(?P<tag>[^(\s]*)\(.*?\)(?P=tag)"'  # raw text R"x(...)x"
        r'|"(?:\\.|[^"\\\n])*"'                  # ordinary text
        r"|(?<![\w'])'(?:\\.|[^'\\\n])+'",       # one character
        re.S)

    def replace(match):
        """Keep the quotes of text, blank out everything else."""
        found = match.group(0)
        if found.startswith('"'):
            return '"' + blank(found[1:-1]) + '"'
        return blank(found)

    return pattern.sub(replace, text)


# ---- step 2: only the code the ESP8266 build compiles --------------------

def branch_kind(directive):
    """Say whether an #if line opens code for the ESP8266 build.

    Returns "esp8266" (only the ESP8266 build compiles it), "other" (the
    ESP8266 build skips it) or "unknown" (anything more complex: then the
    code is checked, to be on the safe side).
    """
    match = re.match(r"#\s*(ifdef|ifndef|if)\s+(!?)\s*(?:defined\s*\(?\s*)?"
                     r"(\w+)\s*\)?\s*$", directive)
    if not match:
        return "unknown"
    word, negated, macro = match.groups()
    if word == "if" and "defined" not in directive:
        return "unknown"
    is_set = (word != "ifndef") and not negated
    if macro in ESP8266_MACROS:
        return "esp8266" if is_set else "other"
    if macro in OTHER_MACROS and is_set:
        return "other"
    return "unknown"


def flip(kind):
    """Return the kind of the #else part of a branch of `kind`."""
    return {"esp8266": "other", "other": "esp8266"}.get(kind, "unknown")


def directive_lines(lines, start):
    """Return how many lines the directive at `start` takes (with \\)."""
    count = 1
    while lines[start + count - 1].rstrip().endswith("\\"):
        count += 1
    return count


def follow_branch(stack, directive):
    """Update the stack of open #if branches for one directive line."""
    if re.match(r"#\s*if", directive):
        stack.append(branch_kind(directive))
    elif re.match(r"#\s*elif", directive) and stack:
        stack[-1] = "unknown"
    elif re.match(r"#\s*else", directive) and stack:
        stack[-1] = flip(stack[-1])
    elif re.match(r"#\s*endif", directive) and stack:
        stack.pop()


def esp8266_code(text):
    """Return the ESP8266 part of `text` and its #define lines.

    Blanks out code that the ESP8266 build does not compile and every
    preprocessor line. The #define lines that the ESP8266 build does see
    are returned as (line number, text) for rule 3.
    """
    lines = text.split("\n")
    stack, defines, index = [], [], 0
    while index < len(lines):
        skipped = "other" in stack
        if lines[index].lstrip().startswith("#"):
            count = directive_lines(lines, index)
            directive = " ".join(lines[index:index + count]).strip()
            if not skipped and re.match(r"#\s*define", directive):
                defines.append((index + 1, directive))
            follow_branch(stack, directive)
        else:
            count = 1
        if skipped or lines[index].lstrip().startswith("#"):
            for number in range(index, index + count):
                lines[number] = blank(lines[number])
        index += count
    return "\n".join(lines), defines


# ---- step 3: brackets and the code around a place ------------------------

PAIRS = {"(": ")", "[": "]", "{": "}"}


def closing(text, start):
    """Return the position after the bracket that closes text[start]."""
    opener, closer, depth = text[start], PAIRS[text[start]], 0
    for index in range(start, len(text)):
        if text[index] == opener:
            depth += 1
        elif text[index] == closer:
            depth -= 1
            if depth == 0:
                return index + 1
    return len(text)


def opening(text, pos, wanted):
    """Find the unclosed bracket `wanted` ("(" or "{") before `pos`.

    Returns its position, or -1 when there is none. Searching for "(" stops
    at the end of the statement (";" or a block), so only a call that
    really contains `pos` is found.
    """
    depth = 0
    for index in range(pos - 1, -1, -1):
        char = text[index]
        if char in ")]}":
            depth += 1
        elif char in "([{":
            if depth == 0:
                return index if char == wanted else -1
            depth -= 1
        elif char == ";" and depth == 0 and wanted == "(":
            return -1
    return -1


def word_before(text, pos):
    """Return the name that ends just before `pos` (spaces allowed)."""
    match = re.search(r"(\w+)\s*$", text[:pos])
    return match.group(1) if match else ""


def function_around(text, pos):
    """Return (name, body start, body end, header start) of the function
    that holds `pos`.

    Blocks that are not function bodies (namespace, struct, if, loops) are
    passed over. Returns None outside any function.
    """
    header = re.compile(r"(\w+)\s*\([^(){};]*\)\s*\)?\s*(?:\[\w*\]\s*)?"
                        r"(?:const\s*)?(?:noexcept\s*)?$")
    while True:
        pos = opening(text, pos, "{")
        if pos < 0:
            return None
        match = header.search(text[:pos])
        if match and match.group(1) not in ("if", "for", "while", "switch"):
            return match.group(1), pos, closing(text, pos), match.start()


def block_end(text, pos):
    """Return the end of the innermost block { } that holds `pos`."""
    start = opening(text, pos, "{")
    return closing(text, start) if start >= 0 else len(text)


def statement_end(text, pos):
    """Return the end of the statement that starts at `pos`.

    That is the end of its block when a "{" comes before the next ";".
    """
    semicolon = text.find(";", pos)
    brace = text.find("{", pos)
    if brace >= 0 and (semicolon < 0 or brace < semicolon):
        return closing(text, brace)
    return semicolon + 1 if semicolon >= 0 else len(text)


# ---- step 4: the tables and the other names they get --------------------

class Name:
    """A name that stands for a flash table in part of the code.

    `kind` says how the name is used:
    "table" - the table itself, a loop row or a pointer into it;
    "call" - a function that returns the table, used as ``name()``;
    "field" - a field of a structure that points into a table, used as
    ``x.name`` or ``x->name`` (the structure itself may be in memory).
    `scope` is (file, start, end), or None for all files. `skip` is the
    position of the declaration itself, which is no read.
    """

    def __init__(self, name, kind="table", scope=None, skip=-1):
        self.name, self.kind, self.scope, self.skip = name, kind, scope, skip

    def key(self):
        """Return what makes two names the same, to find each one once."""
        return self.name, self.kind, self.scope

    def pattern(self):
        """Return the pattern of a use of this name in the code."""
        name = re.escape(self.name) + r"\b"
        if self.kind == "call":
            return re.compile(r"(?<![\w.])(?<!->)" + name + r"\s*\(\s*\)")
        if self.kind == "field":
            return re.compile(r"(?:\.|->)\s*" + name)
        return re.compile(r"(?<![\w.])(?<!->)" + name)

    def places(self, code):
        """Yield (file, match) for every use of this name in its scope."""
        for path, text in code.items():
            if self.scope and self.scope[0] != path:
                continue
            start, end = self.scope[1:] if self.scope else (0, len(text))
            for match in self.pattern().finditer(text, start, end):
                if match.start() == self.skip:
                    continue
                if self.kind == "table" and (
                        declaration(text, match.start(), match.end()) or
                        not self.scope and declared_locally(text, match)):
                    continue
                yield path, match


# Words that may stand before a name without declaring it.
KEYWORDS = {"return", "case", "else", "sizeof", "delete", "throw", "new",
            "goto", "if", "for", "while", "switch", "do"}


def declaration(text, start, end):
    """True when text[start:end] is a name being declared, such as a
    variable or a parameter: ``uint16_t fallback)``."""
    before = re.search(r"((?:\w+::)*\w+|>)[\s*&]+$", text[:start])
    return bool(before and before.group(1) not in KEYWORDS and
                re.match(r"\s*[=;,)\[{]", text[end:]))


def declared_locally(text, match):
    """True when the function around `match` has its own variable or
    parameter of the same name, which hides a table known in all files
    (for example a parameter called "fallback")."""
    around = function_around(text, match.start())
    if not around:
        return False
    for own in re.finditer(r"\b" + re.escape(match.group(0)) + r"\b",
                           text[:around[2]]):
        if own.start() >= around[3] and \
                declaration(text, own.start(), own.end()):
            return True
    return False


def find_tables(code):
    """Return a Name for every table that a source file keeps in flash.

    A table declared inside a function is known only in that function;
    one declared outside any function is known in all files.
    """
    names = []
    for path, text in code.items():
        for match in TABLE.finditer(text):
            around = function_around(text, match.start())
            scope = (path, around[1], around[2]) if around else None
            names.append(Name(match.group(1), scope=scope,
                              skip=match.start()))
    return names


def struct_fields(code):
    """Return {structure name: its field names in order} for all files."""
    found = {}
    head = re.compile(r"\bstruct\s+(?:alignas\s*\([^)]*\)\s*)?(\w+)"
                      r"\s*(?::[^{;]*)?\{")
    for text in code.values():
        for match in head.finditer(text):
            body = text[match.end():closing(text, match.end() - 1) - 1]
            found[match.group(1)] = fields_of(body)
    return found


def fields_of(body):
    """Return the field names of a structure body, in order.

    Understands ``uint8_t w, h;``, ``char path[20];``, default values and
    pointers to functions (``void (*handler)();``); functions are left out.
    """
    while re.search(r"\{[^{}]*\}", body):        # bodies of functions
        body = re.sub(r"\{[^{}]*\}", ";", body)
    body = re.sub(r"\b(?:public|private|protected)\s*:", ";", body)
    names = []
    for part in body.split(";"):
        pointer = re.search(r"\(\s*\*\s*(\w+)\s*\)", part)
        if pointer:
            names.append(pointer.group(1))
            continue
        part = re.sub(r"=[^,]*|\[[^\]]*\]", "", part)
        if "(" in part:
            continue
        words = [re.findall(r"\w+", piece) for piece in part.split(",")]
        if words and words[0]:
            names.append(words[0][-1])
            names += [piece[0] for piece in words[1:] if piece]
    return names


def initialised_field(text, pos, fields):
    """Return the field whose initial value is the table name at `pos`.

    For ``static const Font kBig = {kBigGlyphs, 12};`` and the use
    kBigGlyphs that is the first field of Font. None when `pos` is not an
    initial value of a known structure, and None when another structure
    has a field of the same name: the test cannot tell which structure a
    use like ``x.data`` belongs to, so such a field is not followed.
    """
    start = opening(text, pos, "{")
    if start < 0 or re.match(r"\s*\w+\s*[\[.(]", text[pos:]):
        return None
    index = argument_index(text, start, pos)
    outer = start
    while outer >= 0:
        typed = re.search(r"\b(\w+)\s+\w+\s*(?:\[[^\]]*\]\s*)*"
                          r"(?:PROGMEM\s*)?=\s*$", text[:outer])
        if typed:
            names = fields.get(typed.group(1), [])
            field = names[index] if index < len(names) else None
            owners = sum(field in others for others in fields.values())
            return field if owners == 1 else None
        outer = opening(text, outer, "{")
    return None


def loop_and_pointer_names(path, text, match):
    """Return the names a table gets at `match` in the code around it.

    ``for (... & n : table)``: n stands for one row in the loop;
    ``T* entry = table + i;``: entry points into the table in its block.
    """
    before = text[:match.start()]
    found = []
    loop = re.search(r"\bfor\s*\([^;()]*&\s*(\w+)\s*:\s*(?:\w+::)*$",
                     before)
    if loop:
        header = closing(text, text.index("(", loop.start()))
        end = statement_end(text, header)
        found.append(Name(loop.group(1), scope=(path, loop.start(), end)))
    pointer = re.search(r"\w\s*\*\s*(\w+)\s*=\s*&?\s*(?:\w+::)*$", before)
    if pointer:
        end = block_end(text, match.start())
        found.append(Name(pointer.group(1), skip=pointer.start(1),
                          scope=(path, pointer.start(), end)))
    return found


def parameter_names(code, text, match):
    """Return the parameters that get the table when it is handed to a
    function of the firmware, for example ``qrRow(kSetupQrRows, y)``.

    Each parameter stands for the table inside its own function.
    """
    if not re.match(r"\s*[,)]", text[match.end():]):
        return []
    start = opening(text, match.start(), "(")
    called = word_before(text, start) if start >= 0 else ""
    member = re.search(r"(?:\.|->)\s*\w+\s*$", text[:start])
    if member or not called or called in KEYWORDS or \
            called in SAFE_CALLS or called in PLAIN_CALLS:
        return []
    index = argument_index(text, start, match.start())
    found = []
    head = re.compile(r"\b" + re.escape(called) + r"\s*\(")
    for path, other in code.items():
        for definition in head.finditer(other):
            params = definition.end() - 1
            body = re.match(r"\s*(?:const\s*)?\{", other[closing(
                other, params):])
            if not body:
                continue
            name = parameter_at(other, params, index)
            body_start = closing(other, params) + body.end() - 1
            if name:
                found.append(Name(name, scope=(
                    path, body_start, closing(other, body_start))))
    return found


def parameter_at(text, start, index):
    """Return the name of parameter `index` of the list opened at `start`."""
    inside = text[start + 1:closing(text, start) - 1]
    params, depth, current = [], 0, ""
    for char in inside:
        depth += (char in "(<[") - (char in ")>]")
        if char == "," and depth == 0:
            params, current = params + [current], ""
        else:
            current += char
    params.append(current)
    if index >= len(params):
        return None
    words = re.findall(r"\w+", params[index].split("=")[0])
    return words[-1] if len(words) > 1 else None


def other_names(code, path, match, fields):
    """Return the new names a table gets at one of its uses `match`.

    Besides the cases of loop_and_pointer_names() and parameter_names():
    ``return table;`` (the function now stands for the table) and
    ``{..., table, ...}`` as the initial value of a structure field (the
    field points into the table).
    """
    text = code[path]
    found = loop_and_pointer_names(path, text, match)
    found += parameter_names(code, text, match)
    if re.search(r"\breturn\s*$", text[:match.start()]) and \
            re.match(r"\s*;", text[match.end():]):
        around = function_around(text, match.start())
        if around:
            found.append(Name(around[0], kind="call"))
    field = initialised_field(text, match.start(), fields)
    if field:
        found.append(Name(field, kind="field"))
    return found


def all_names(code):
    """Return every table and every other name it gets, found repeatedly
    until nothing new turns up."""
    names = find_tables(code)
    fields = struct_fields(code)
    seen = {name.key() for name in names}
    index = 0
    while index < len(names):
        if names[index].kind == "field":    # a field is not followed on
            index += 1
            continue
        for path, match in names[index].places(code):
            for new in other_names(code, path, match, fields):
                if new.key() not in seen:
                    seen.add(new.key())
                    names.append(new)
        index += 1
    return names


# ---- step 5: is a use of a table a read? --------------------------------

def accessor_end(text, pos):
    """Return where ``[...]``, ``.x``, ``->x`` and calls after `pos` end,
    and whether there was at least one [ ], . or -> (a read of a value)."""
    reads = False
    while True:
        rest = text[pos:]
        spaces = len(rest) - len(rest.lstrip())
        rest = rest.lstrip()
        if rest[:1] == "[":
            pos, reads = closing(text, pos + spaces), True
        elif re.match(r"(\.(?!\.)|->)\s*\w+", rest):
            pos += spaces + re.match(r"(\.|->)\s*\w+", rest).end()
            reads = True
        elif rest[:1] == "(" and reads:
            pos = closing(text, pos + spaces)
        else:
            return pos, reads


def address_taken(text, pos):
    """True when the use at `pos` starts with & (its address is taken)."""
    before = re.sub(r"(?:\w+::)+$", "", text[:pos]).rstrip()
    return before.endswith("&") and not before.endswith("&&")


def dereferenced(text, pos):
    """True when the use at `pos` starts with a unary * (``*table``)."""
    before = re.sub(r"(?:\w+::)+$", "", text[:pos]).rstrip()
    if not before.endswith("*"):
        return False
    left = before[:-1].rstrip()
    return not left or left[-1] in "(=,;{}?:!&|<>+-*/%^~[" or \
        bool(re.search(r"\breturn$", left))


def argument_index(text, start, pos):
    """Return which item (from 0) of the list opened at `start` holds `pos`.

    The list is the arguments of a call ``f(a, b)`` or the values of an
    initial value ``{a, b}``; commas inside brackets do not count.
    """
    index = depth = 0
    for at in range(start + 1, pos):
        char = text[at]
        if char in "([{":
            depth += 1
        elif char in ")]}":
            depth -= 1
        elif char == "," and depth == 0:
            index += 1
    return index


def safe_context(text, pos):
    """True when the value at `pos` goes to a safe flash function (and is
    not its length) or to sizeof."""
    if re.search(r"\bsizeof\s*$", text[:pos]):
        return True
    start = opening(text, pos, "(")
    if start < 0:
        return False
    name = word_before(text, start)
    if name not in SAFE_CALLS:
        return False
    index = argument_index(text, start, pos)
    return name == "sizeof" or index != SAFE_CALLS[name]


def expression_start(text, match, name):
    """Return where the expression of a use starts.

    For a field (``font.glyphs``) that is the start of the structure
    (``font``); for any other name it is the name itself.
    """
    if name.kind != "field":
        return match.start()
    owner = re.search(r"(?:\w+\s*(?:\.|->)\s*)*\w+\s*$",
                      text[:match.start()])
    return owner.start() if owner else match.start()


def plain_argument(text, start, end):
    """True when the whole expression start..end is an argument of a plain
    memory function (PLAIN_CALLS), which reads it byte by byte."""
    if not re.match(r"\s*[,)]", text[end:]):
        return False
    call = opening(text, start, "(")
    return call >= 0 and word_before(text, call) in PLAIN_CALLS


def is_read(text, match, name):
    """True when the use `match` of `name` reads a value from flash."""
    start = expression_start(text, match, name)
    end, reads = accessor_end(text, match.end())
    if address_taken(text, start):
        return False
    if not (reads or dereferenced(text, start)):
        return plain_argument(text, start, end)
    return not safe_context(text, start)


def direct_reads(code, names):
    """Return "file:line: ..." for every direct read of a flash table."""
    found = []
    for name in names:
        for path, match in name.places(code):
            text = code[path]
            if not is_read(text, match, name):
                continue
            line = text.count("\n", 0, match.start()) + 1
            found.append(f"{path}:{line}: {name.name} is read straight "
                         "from flash memory; copy it out with memcpy_P()")
    return found


# ---- the whole check -----------------------------------------------------

def banned_macros(path, text):
    """Rule 1: return a problem for every pgm_read_word in `text`."""
    return [f"{path}:{number}: pgm_read_word reads 16 bits straight from "
            "flash memory on ESP8266; use memcpy_P"
            for number, line in enumerate(text.split("\n"), 1)
            if BANNED_MACRO.search(line)]


def replaced_functions(path, defines):
    """Rule 3: return a problem for every safe flash function that is
    replaced by a plain one in code built for the ESP8266."""
    return [f"{path}:{number}: {REPLACED.match(line).group(1)} is replaced "
            "in code built for ESP8266; keep the core's own function"
            for number, line in defines if REPLACED.match(line)]


def check(sources):
    """Check source files given as {name: text}; return the problems."""
    problems, code = [], {}
    for path, text in sorted(sources.items()):
        code[path], defines = esp8266_code(strip_comments(text))
        problems += banned_macros(path, code[path])
        problems += replaced_functions(path, defines)
    return problems + direct_reads(code, all_names(code))


# ---- the test checks itself first ---------------------------------------

# Each example: (what it shows, source text, how many problems it has).
EXAMPLES = [
    ("the PR 85 crash", "static const uint16_t kIcons[2][4] PROGMEM={};\n"
     "uint16_t f(int i){return pgm_read_word(&kIcons[i][0]);}", 1),
    ("a plain 16-bit read", "static const uint16_t kIcons[2][4] PROGMEM={};"
     "\nuint16_t f(int i){return kIcons[i][0];}", 1),
    ("a field of a loop row", "struct R{char n[8];uint16_t id;};\n"
     "static const R kRows[] PROGMEM={};\nint f(){for(const auto& r:kRows)"
     "\n  if(r.id==3) return 1;\nreturn 0;}", 1),
    ("a table from a function and a pointer into it",
     "struct C{float lat;};\ninline const C* cities(){\n"
     "  static const C table[] PROGMEM={};\n  return table;\n}\n"
     "float a(){return cities()[0].lat;}\n"
     "float b(){const C* e=cities()+1;\n  return e->lat;}", 2),
    ("a length read from the table", "struct R{uint8_t len;};\n"
     "static const R kRows[] PROGMEM={};\nvoid f(char* o){\n"
     "  memcpy_P(o,&kRows[1],kRows[0].len);}", 1),
    ("a field that points into a table", "struct G{uint16_t cp;};\n"
     "struct F{const G* glyphs;int count;};\n"
     "static const G kGlyphs[] PROGMEM={};\n"
     "static const F kFont={kGlyphs,1};\n"
     "uint16_t f(const F& font){return font.glyphs[0].cp;}", 1),
    ("a parameter that gets a table", "static const uint8_t kRows[4] "
     "PROGMEM={};\nuint8_t row(const uint8_t* rows,int y){return rows[y];}"
     "\nuint8_t f(){return row(kRows,1);}", 1),
    ("a plain memory function", "static const uint8_t kHash[32] PROGMEM={};"
     "\nbool f(const uint8_t* s){return memcmp(s,kHash,32)==0;}", 1),
    ("memcpy_P replaced", "#ifndef memcpy_P\n#define memcpy_P memcpy\n"
     "#endif", 1),
    ("the safe ways", "struct R{char n[8];uint16_t id;};\n"
     "static const R kRows[] PROGMEM={};\n"
     "static const char kDays[2][4] PROGMEM={};\n"
     "uint16_t f(const char* s,char* o,int i){\n"
     "  for(const auto& r:kRows){\n    uint16_t id;\n"
     "    memcpy_P(&id,&r.id,sizeof(id));\n"
     "    if(!strcmp_P(s,r.n)) return id;\n  }\n"
     "  strncpy_P(o,kDays[i],sizeof(kDays[0]));\n"
     "  return sizeof kRows; // kRows[0].id in a comment\n}", 0),
    ("the host branch", "#ifdef ARDUINO\n#include <Arduino.h>\n#else\n"
     "#define PROGMEM\n#define memcpy_P memcpy\n#endif\n"
     "static const uint16_t kIcons[2] PROGMEM={};\n"
     "uint16_t f(){\n#ifdef ARDUINO\n  uint16_t v;"
     "memcpy_P(&v,&kIcons[0],2);return v;\n#else\n  return kIcons[0];\n"
     "#endif\n}", 0),
]


def self_check():
    """Run the check on EXAMPLES; return the examples it gets wrong."""
    wrong = []
    for what, text, expected in EXAMPLES:
        found = check({"example.h": text})
        if len(found) != expected:
            wrong.append(f"self-check '{what}': expected {expected} "
                         f"problem(s), found {len(found)}: {found}")
    return wrong


def source_files():
    """Return {path relative to the project: text} for every file in src/."""
    return {str(path.relative_to(ROOT)): path.read_text(errors="replace")
            for path in sorted((ROOT / "src").rglob("*"))
            if path.suffix in SUFFIXES}


def main():
    """Check the test itself, then every source file; exit 1 on a problem."""
    wrong = self_check()
    for problem in wrong:
        print(f"FAILED: {problem}")
    sources = source_files()
    found = check(sources)
    for problem in found:
        print(f"FAILED: {problem}")
    print(f"{len(EXAMPLES)} examples and {len(sources)} files checked")
    print("FAILED" if wrong or found else "all passed")
    return 1 if wrong or found or not sources else 0


if __name__ == "__main__":
    sys.exit(main())
