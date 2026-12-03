"""PreToolUse hook for mcp__cheatengine__evaluate_lua.

Auto-approves Lua that only reads memory / does pure computation.
Anything else (writes, breakpoints, code execution, file/OS access,
dynamic code loading, unknown functions) falls through to the normal
permission prompt, with the reason shown.

Allowlist-based: an identifier that is not a Lua keyword, not declared
locally in the snippet, not a field access, and not in SAFE_GLOBALS
makes the call "ask".
"""
import json
import re
import sys

SAFE_GLOBALS = {
    # Lua stdlib (pure)
    "string", "math", "table", "ipairs", "pairs", "next", "select", "type",
    "tonumber", "tostring", "unpack", "pcall", "error", "assert", "print",
    # CE: reading memory
    "readBytes", "readByte", "readSmallInteger", "readShortInteger", "readInteger",
    "readQword", "readPointer", "readFloat", "readDouble", "readString",
    "readWideString", "readBytesLocal",
    # CE: addresses, symbols, modules, process info
    "getAddress", "getAddressSafe", "getNameFromAddress", "getModuleSize",
    "inModule", "inSystemModule", "enumModules", "targetIs64Bit",
    "getOpenedProcessID", "getRTTIClassName", "getTickCount",
    # CE: scanning (read-only)
    "createMemScan", "createFoundList", "AOBScan",
    "soExactValue", "soValueBetween", "soBiggerThan", "soSmallerThan", "soUnknownValue",
    "vtByte", "vtWord", "vtDword", "vtQword", "vtSingle", "vtDouble", "vtString",
    "vtByteArray", "rtRounded", "rtExtremerounded", "rtTruncated",
    "fsmNotAligned", "fsmAligned", "fsmLastDigits",
    # CE: disassembly and byte conversion helpers
    "disassemble", "getInstructionSize", "splitDisassembledString", "getPreviousOpcode",
    "byteTableToString", "byteTableToDword", "byteTableToQword", "byteTableToFloat",
    "byteTableToDouble", "dwordToByteTable", "qwordToByteTable", "floatToByteTable",
    "doubleToByteTable", "stringToByteTable", "wordToByteTable", "byteTableToWord",
    # CE: listing breakpoints is read-only (setting/removing is not)
    "debug_getBreakpointList", "debug_isDebugging",
}

KEYWORDS = {
    "and", "break", "do", "else", "elseif", "end", "false", "for", "function",
    "goto", "if", "in", "local", "nil", "not", "or", "repeat", "return", "then",
    "true", "until", "while",
}


def strip_comments_and_strings(code: str) -> str:
    out, i, n = [], 0, len(code)
    while i < n:
        c = code[i]
        # long comment / long string: --[==[ ... ]==]  or  [==[ ... ]==]
        m = re.match(r"(--)?\[(=*)\[", code[i:])
        if m:
            close = "]" + m.group(2) + "]"
            j = code.find(close, i + m.end())
            j = n if j == -1 else j + len(close)
            out.append(" " if m.group(1) else ' "" ')
            i = j
            continue
        if code.startswith("--", i):
            j = code.find("\n", i)
            i = n if j == -1 else j
            continue
        if c in "\"'":
            j = i + 1
            while j < n and code[j] != c:
                j += 2 if code[j] == "\\" else 1
            out.append(' "" ')
            i = j + 1
            continue
        out.append(c)
        i += 1
    return "".join(out)


NUMBER_RE = re.compile(
    r"\b0[xX][0-9a-fA-F]*(?:\.[0-9a-fA-F]*)?(?:[pP][+-]?\d+)?|\b\d+(?:\.\d*)?(?:[eE][+-]?\d+)?"
)
# Snippets may keep state in globals, but only under this prefix, so a
# snippet can never read a global it did not create (e.g. `load = load`).
USER_GLOBAL_PREFIX = "mcp"
TOKEN_RE = re.compile(
    r'(?P<name>[A-Za-z_]\w*)|(?P<str>"")|(?P<num>\d+)|(?P<vararg>\.\.\.)'
    r"|(?P<op>==|~=|<=|>=|//|\.\.|<<|>>|::|[-+*/%^#&|~<>=(){}\[\];:,.])"
)
BINOPS = {"+", "-", "*", "/", "//", "%", "^", "..", "==", "~=", "<", "<=", ">", ">=",
          "and", "or", "&", "|", "~", "<<", ">>"}
UNOPS = {"not", "-", "#", "~"}
CLOSE = {"(": ")", "[": "]", "{": "}"}


def tokenize(src):
    return [(m.lastgroup, m.group(0), m.start(), m.end()) for m in TOKEN_RE.finditer(src)]


def skip_brackets(toks, i):
    """toks[i] is an opening bracket; return index after its partner."""
    depth = 0
    while i < len(toks):
        v = toks[i][1]
        if v in CLOSE:
            depth += 1
        elif v in (")", "]", "}"):
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    return i


def skip_function_body(toks, i):
    """toks[i] is 'function'; return index after its matching 'end'."""
    depth = 0
    while i < len(toks):
        v = toks[i][1]
        if v in ("function", "if", "do"):
            depth += 1
        elif v == "repeat":
            depth += 1
        elif v in ("end", "until"):
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    return i


def skip_exp(toks, i):
    """Return index just after the expression starting at toks[i]."""
    n = len(toks)
    while i < n:
        while i < n and toks[i][1] in UNOPS:
            i += 1
        if i >= n:
            return i
        kind, v = toks[i][0], toks[i][1]
        if v == "function":
            i = skip_function_body(toks, i)
        elif v in ("(", "{"):
            i = skip_brackets(toks, i)
        elif kind in ("name", "str", "num", "vararg"):
            i += 1
        else:
            return i
        # suffixes: .name  :name(args)  [exp]  (args)  "str"  {table}
        while i < n:
            v = toks[i][1]
            if v in (".", ":") and i + 1 < n and toks[i + 1][0] == "name":
                i += 2
            elif v in ("[", "(", "{"):
                i = skip_brackets(toks, i)
            elif toks[i][0] == "str":
                i += 1
            else:
                break
        if i < n and toks[i][1] in BINOPS:
            i += 1
            continue
        return i
    return i


def skip_explist(toks, i):
    i = skip_exp(toks, i)
    while i < len(toks) and toks[i][1] == ",":
        i = skip_exp(toks, i + 1)
    return i


def check(code: str):
    src = NUMBER_RE.sub("0", strip_comments_and_strings(code))
    toks = tokenize(src)
    n = len(toks)

    scope = {}       # name -> [(from, to)) token-index ranges where a local of that name is visible
    decl_tokens = set()  # token indices that are declarations themselves

    def block_end(i):
        """Index of the 'end'/'until' closing the block that contains toks[i]."""
        depth = 0
        for j in range(i, n):
            v = toks[j][1]
            if v in ("function", "if", "do", "repeat"):
                depth += 1
            elif v in ("end", "until"):
                if depth == 0:
                    return j
                depth -= 1
        return n

    def declare(idx, effective_from, until=None):
        to = block_end(effective_from) if until is None else until
        scope.setdefault(toks[idx][1], []).append((effective_from, to))
        decl_tokens.add(idx)

    def name_list(i):
        """Indices of a comma-separated name list starting at i, and the index after it."""
        names = []
        while i < n and toks[i][0] == "name" and toks[i][1] not in KEYWORDS:
            names.append(i)
            if i + 1 < n and toks[i + 1][1] == ",":
                i += 2
            else:
                return names, i + 1
        return names, i

    for i, (kind, v, _, _) in enumerate(toks):
        if v == "local" and i + 1 < n:
            if toks[i + 1][1] == "function" and i + 2 < n:
                declare(i + 2, i + 2, block_end(i))    # in scope at once (recursion)
                continue
            names, j = name_list(i + 1)
            eff = skip_explist(toks, j + 1) if j < n and toks[j][1] == "=" else j
            for k in names:
                declare(k, eff, block_end(i))          # after the initializer, to block end
        elif v == "function":
            j = i + 1
            while j < n and toks[j][1] != "(":
                j += 1
            close = skip_brackets(toks, j)
            body_end = skip_function_body(toks, i) - 1
            for k in range(j + 1, close - 1):
                if toks[k][0] == "name":
                    declare(k, close, body_end)        # only inside the function body
        elif v == "for":
            names, j = name_list(i + 1)
            k = j
            while k < n and toks[k][1] != "do":
                k += 1
            for idx in names:
                declare(idx, k + 1)                    # only inside the loop body

    def is_local(name, idx):
        return any(lo <= idx < hi for lo, hi in scope.get(name, ()))

    bad = []
    for idx, (kind, name, start, end) in enumerate(toks):
        if kind != "name" or name in KEYWORDS or name in SAFE_GLOBALS:
            continue
        if idx in decl_tokens or is_local(name, idx):
            continue
        prev = toks[idx - 1][1] if idx else ""
        nxt = toks[idx + 1][1] if idx + 1 < n else ""
        if prev in (".", ":") or prev == "::" or nxt == "::":
            continue  # field / method access on an already-checked base, or a label
        if prev == "goto":
            continue
        if nxt == "=" and prev in ("{", ",", ";"):
            # table-constructor key ({ n = 0 }); a bare `a, b = ...` global
            # assignment is also covered, which only writes Lua state
            continue
        if name.startswith(USER_GLOBAL_PREFIX):
            continue  # the snippet's own globals
        bad.append(name)
    return sorted(set(bad))


def main():
    try:
        data = json.load(sys.stdin)
    except Exception:
        return 0
    if data.get("tool_name") != "mcp__cheatengine__evaluate_lua":
        return 0
    code = (data.get("tool_input") or {}).get("code") or ""
    bad = check(code)
    if bad:
        decision, reason = "ask", "Lua uses functions outside the read-only allowlist: " + ", ".join(bad[:12])
    else:
        decision, reason = "allow", "Read-only Lua (lua_guard allowlist)"
    print(json.dumps({"hookSpecificOutput": {
        "hookEventName": "PreToolUse",
        "permissionDecision": decision,
        "permissionDecisionReason": reason,
    }}))
    return 0


if __name__ == "__main__":
    sys.exit(main())
