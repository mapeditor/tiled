#!/usr/bin/env python3
"""Generate docs/manual/python-api.rst from src/plugins/python/pythonbind.cpp.

The Python bindings are PyBindGen-generated C code with structured
PyMethodDef tables (method name, flags, docstring) and PyTypeObject
definitions (tp_name, documentation string, tp_methods). This script
extracts that information and emits an RST reference page, so the API
documentation can be regenerated whenever the bindings change:

    python3 docs/generate-python-api.py

Run it from the repository root. The output file is committed; regenerate
and commit it together with binding changes.
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BINDINGS = ROOT / "src" / "plugins" / "python" / "pythonbind.cpp"
OUTPUT = ROOT / "docs" / "manual" / "python-api.rst"

STRING_RE = r'"((?:[^"\\]|\\.)*)"'


def decode_c_string(raw: str) -> str:
    out = []
    i = 0
    while i < len(raw):
        ch = raw[i]
        if ch == "\\" and i + 1 < len(raw):
            nxt = raw[i + 1]
            out.append({"n": "\n", "t": "\t", '"': '"', "\\": "\\"}.get(nxt, nxt))
            i += 2
        else:
            out.append(ch)
            i += 1
    return "".join(out)


def find_block(text: str, start: int) -> tuple[str, int]:
    """Return the brace-block starting at the first '{' at/after start."""
    open_idx = text.index("{", start)
    depth = 0
    in_str = False
    esc = False
    for i in range(open_idx, len(text)):
        ch = text[i]
        if in_str:
            if esc:
                esc = False
            elif ch == "\\":
                esc = True
            elif ch == '"':
                in_str = False
            continue
        if ch == '"':
            in_str = True
        elif ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return text[open_idx : i + 1], i + 1
    raise ValueError("unterminated block")


def parse_method_table(block: str):
    entries = []
    pattern = re.compile(
        r'\(\s*char\s*\*\)\s*"([^"]+)"\s*,\s*\(PyCFunction\)\s*(\w+),\s*([^,]+),\s*('
        + STRING_RE
        + r"|NULL)\s*\}",
        re.S,
    )
    for m in pattern.finditer(block):
        name = m.group(1)
        doc = None if m.group(4) == "NULL" else decode_c_string(m.group(4)[1:-1])
        entries.append((name, doc, m.group(2), m.group(3)))
    return entries


def parse_tables(text: str):
    tables = {}
    for m in re.finditer(r"static PyMethodDef (\w+)\[\] = ", text):
        block, _ = find_block(text, m.start())
        tables[m.group(1)] = parse_method_table(block)
    return tables


def parse_types(text: str):
    types = []
    for m in re.finditer(r"PyTypeObject (Py\w+_Type) = ", text):
        block, _ = find_block(text, m.start())
        name_m = re.search(r'\(\s*char\s*\*\)\s*"([^"]+)"\s*,\s*/\* tp_name \*/', block)
        if not name_m:
            continue
        doc_m = re.search(STRING_RE + r"\s*,\s*/\* Documentation string \*/", block)
        doc = decode_c_string(doc_m.group(1)) if doc_m else ""
        meth_m = re.search(r"(Py\w+_methods)\s*,\s*/\* tp_methods \*/", block)
        if not meth_m:
            meth_m = re.search(r"\(\s*struct PyMethodDef\s*\*\s*\)\s*(Py\w+_methods)", block)
        types.append(
            {
                "tp_name": name_m.group(1),
                "doc": doc.strip(),
                "table": meth_m.group(1) if meth_m else None,
            }
        )
    return types


def rst_lines_for_doc(doc: str, indent: str = "   "):
    lines = []
    for line in doc.splitlines():
        line = line.rstrip()
        lines.append((indent + line) if line else "")
    while lines and not lines[0].strip():
        lines.pop(0)
    while lines and not lines[-1].strip():
        lines.pop()
    return lines


def recover_signature(text: str, wrapper: str, flags: str, name: str) -> str:
    """Recover an argument list for a method whose binding has no docstring.

    Overloaded wrappers dispatch to variant functions (``_wrap_...__0`` etc.)
    whose bodies declare a ``keywords[]`` array with the argument names.
    """
    if "METH_NOARGS" in flags:
        return f"{name}()"
    for cand in (wrapper + "__0", wrapper):
        for m in re.finditer(re.escape(cand) + r"\(", text):
            seg = text[m.start() : m.start() + 2500]
            km = re.search(r"keywords\[\] = \{([^}]*)\}", seg)
            if km and "PyArg_ParseTupleAndKeywords" in seg[: km.end() + 400]:
                args = [a for a in re.findall(r'"([^"]+)"', km.group(1)) if a != "NULL"]
                return f"{name}({', '.join(args)})"
    return f"{name}(...)"


def parse_module_names(text: str):
    """Map each *_functions table to the Python module it is registered on."""
    modules = {}
    pattern = re.compile(
        r'struct PyModuleDef \w+ = \{\s*PyModuleDef_HEAD_INIT,\s*"([^"]+)",.*?\b(\w+_functions)\s*,',
        re.S,
    )
    for m in pattern.finditer(text):
        modules[m.group(2)] = m.group(1)
    return modules


def method_signature(name: str, doc, fallback: str = ""):
    if doc:
        first = doc.strip().splitlines()[0].strip()
        if first.startswith(name + "("):
            return first
    return fallback or name


def emit_method(out: list[str], name: str, doc, fallback: str = ""):
    sig = method_signature(name, doc, fallback)
    out.append(f".. method:: {sig}")
    out.append("   :no-index:")
    out.append("")
    body = []
    if doc:
        rest = doc.strip().splitlines()[1:]
        body = rst_lines_for_doc("\n".join(rest))
    if body:
        out.extend(body)
        out.append("")
    else:
        out.append("")


def main() -> int:
    text = BINDINGS.read_text(encoding="utf-8", errors="replace")
    tables = parse_tables(text)
    types = parse_types(text)

    out: list[str] = []
    out.append("Python API Reference")
    out.append("====================")
    out.append("")
    out.append(".. note::")
    out.append("")
    out.append("   Generated from ``src/plugins/python/pythonbind.cpp`` by")
    out.append("   ``docs/generate-python-api.py``. Do not edit this file by hand;")
    out.append("   regenerate it after changing the Python bindings.")
    out.append("")

    modules = parse_module_names(text)
    for funcs_name in sorted(k for k in tables if k.endswith("_functions")):
        entries = tables[funcs_name]
        if not entries:
            continue
        title = f"Module ``{modules.get(funcs_name, funcs_name)}`` functions"
        out.append(title)
        out.append("-" * len(title))
        out.append("")
        for name, doc, wrapper, flags in entries:
            fallback = "" if doc else recover_signature(text, wrapper, flags, name)
            sig = method_signature(name, doc, fallback)
            out.append(f".. function:: {sig}")
            out.append("   :no-index:")
            out.append("")
            body = rst_lines_for_doc("\n".join(doc.strip().splitlines()[1:])) if doc else []
            out.extend(body)
            out.append("")
        out.append("")

    for t in types:
        methods = tables.get(t["table"] or "", [])
        if not methods and not t["doc"]:
            continue
        out.append(t["tp_name"])
        out.append("-" * len(t["tp_name"]))
        out.append("")
        if t["doc"]:
            out.extend(rst_lines_for_doc(t["doc"], indent=""))
            out.append("")
        for name, doc, wrapper, flags in methods:
            fallback = "" if doc else recover_signature(text, wrapper, flags, name)
            emit_method(out, name, doc, fallback)

    OUTPUT.write_text("\n".join(out).rstrip() + "\n", encoding="utf-8")
    print(f"wrote {OUTPUT} ({len(types)} types, {len(tables)} tables)")
    return 0


if __name__ == "__main__":
    sys.exit(main())