"""Function-to-requirement traceability, including the unannotated denominator."""
import csv
import hashlib
import json
from pathlib import Path
import re
import subprocess

from tree_sitter import Language, Parser
import tree_sitter_cpp

ROOT = Path(__file__).resolve().parents[3]
MARKER = re.compile(r"@need-ids:\s*([^\n]+)")
# Requirements derived from the repository's own objectives, not from a standard.
OBJECTIVE_PREFIX = "NUVUS_MODEL_"


def walk(node):
    yield node
    for child in node.children:
        yield from walk(child)


def text(data, node):
    return data[node.start_byte:node.end_byte].decode("utf-8") if node else ""


def name_of(data, node):
    declarator = node.child_by_field_name("declarator")
    while declarator:
        child = declarator.child_by_field_name("declarator")
        if child is None:
            break
        declarator = child
    name = text(data, declarator) or "<anonymous definition>"
    scopes = []
    parent = node.parent
    while parent:
        if parent.type in {"namespace_definition", "class_specifier", "struct_specifier"}:
            scopes.append(text(data, parent.child_by_field_name("name")) or "<anonymous>")
        parent = parent.parent
    return "::".join([*reversed(scopes), name])


def analyse(root, requirement_ids, revision):
    """Inventory all src C++ definitions; associate only nearby/contained markers."""
    parser = Parser(Language(tree_sitter_cpp.language()))
    functions, files, diagnostics, unassigned = [], [], [], []
    marker_count = 0
    for path in sorted((root / "src").rglob("*")):
        if path.suffix not in {".cpp", ".hpp"}:
            continue
        relative = path.relative_to(root).as_posix()
        data = path.read_bytes()
        tree = parser.parse(data)
        nodes = list(walk(tree.root_node))
        definitions = [node for node in nodes if node.type == "function_definition"]
        comments = [node for node in nodes if node.type == "comment"]
        # Mask comment bytes, preserving length so adjacency remains byte-exact.
        masked = bytearray(data)
        for comment in comments:
            masked[comment.start_byte:comment.end_byte] = b" " * (comment.end_byte - comment.start_byte)
        records = []
        for node in definitions:
            anchor = node
            while anchor.parent and anchor.parent.type == "template_declaration":
                anchor = anchor.parent
            name = name_of(data, node)
            body = node.child_by_field_name("body")
            signature = bytes(masked[anchor.start_byte:body.start_byte if body else node.end_byte]).decode()
            signature = " ".join(signature.split())
            uid = "IMPL_" + hashlib.sha256(f"{relative}:{name}:{signature}".encode()).hexdigest()[:16].upper()
            record = dict(id=uid, name=name, signature=signature, source_file=relative,
                          line_start=node.start_point.row + 1, line_end=node.end_point.row + 1,
                          requirements=[], marker_lines=[], parse_uncertain=node.has_error,
                          url=f"https://github.com/NUVUS-GmbH/axi-fate-over-ucie/blob/{revision}/{relative}#L{node.start_point.row + 1}")
            records.append((node, anchor, record))
        for comment in comments:
            for match in MARKER.finditer(text(data, comment)):
                ids = [value.strip().rstrip("*/ ") for value in match.group(1).split(",")]
                unknown = set(ids) - requirement_ids
                if unknown:
                    raise ValueError(f"Unknown requirement IDs in {relative}: {sorted(unknown)}")
                marker_count += 1
                line = comment.start_point.row + text(data, comment)[:match.start()].count("\n") + 1
                containers = [entry for entry in records
                              if entry[0].start_byte <= comment.start_byte < entry[0].end_byte]
                target = min(containers, key=lambda entry: entry[0].end_byte - entry[0].start_byte) if containers else None
                if target is None:
                    following = [entry for entry in records if entry[1].start_byte >= comment.end_byte]
                    candidate = min(following, key=lambda entry: entry[1].start_byte) if following else None
                    if candidate and not bytes(masked[comment.end_byte:candidate[1].start_byte]).strip():
                        target = candidate
                if target:
                    target[2]["requirements"] = sorted(set(target[2]["requirements"]) | set(ids))
                    target[2]["marker_lines"].append(line)
                else:
                    unassigned.append(dict(source_file=relative, line=line, requirements=ids))
        for node in nodes:
            if node.type == "ERROR" or node.is_missing:
                diagnostics.append(dict(source_file=relative, line=node.start_point.row + 1,
                                        kind="missing " + node.type if node.is_missing else node.type))
        entries = [entry[2] for entry in records]
        for entry in entries:
            entry["status"] = ("parse_uncertain" if entry["parse_uncertain"] else
                               "traced" if entry["requirements"] else "untraced")
        functions.extend(entries)
        traced = sum(entry["status"] == "traced" for entry in entries)
        files.append(dict(path=relative, functions=len(entries), traced=traced,
                          untraced=sum(entry["status"] == "untraced" for entry in entries),
                          parse_uncertain=sum(entry["parse_uncertain"] for entry in entries),
                          sha256=hashlib.sha256(data).hexdigest()))
    ids = [entry["id"] for entry in functions]
    if len(ids) != len(set(ids)):
        raise ValueError("Duplicate implementation identity; disambiguate conditional definitions before reporting coverage")
    traced = sum(entry["status"] == "traced" for entry in functions)
    standards = sum(entry["status"] == "traced" and
                    any(not uid.startswith(OBJECTIVE_PREFIX) for uid in entry["requirements"])
                    for entry in functions)
    return dict(schema_version=1, revision=revision, scope="src/**/*.cpp and src/**/*.hpp",
                measure="parsed function definitions associated with at least one requirement",
                total_functions=len(functions), traced_functions=traced,
                untraced_functions=sum(entry["status"] == "untraced" for entry in functions),
                uncertain_functions=sum(entry["parse_uncertain"] for entry in functions),
                percent=round(100 * traced / len(functions), 2) if functions else None,
                standards_traced_functions=standards,
                objective_only_functions=traced - standards,
                percent_standards=round(100 * standards / len(functions), 2) if functions else None,
                total_files=len(files), files_with_traced_functions=sum(f["traced"] > 0 for f in files),
                marker_count=marker_count, unassigned_markers=unassigned,
                requirements_with_functions=len({uid for entry in functions if entry["status"] == "traced"
                                                 for uid in entry["requirements"]}),
                parse_diagnostics=diagnostics, files=files, functions=functions)


def write_changed(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_text() != value:
        path.write_text(value)


def generate():
    imports = ROOT / "docs/imports/spec2needs"
    manifest = json.loads((imports / "manifest.json").read_text())
    known = {spec["slug"].upper() + "_" + uid for spec in manifest["specs"]
             for uid in re.findall(r"^   :id: (\S+)", (imports / spec["file"]).read_text(), re.M)}
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    result = analyse(ROOT, known, revision)
    output = ROOT / "docs/source/_generated"
    downloads = ROOT / "docs/source/_static/coverage"
    write_changed(downloads / "implementation.json", json.dumps(result, indent=2) + "\n")
    import io
    stream = io.StringIO()
    columns = ["id", "name", "source_file", "line_start", "line_end", "status", "requirements", "url"]
    writer = csv.DictWriter(stream, fieldnames=columns, lineterminator="\n")
    writer.writeheader()
    for function in result["functions"]:
        row = {key: function[key] for key in columns}
        row["requirements"] = ";".join(row["requirements"])
        writer.writerow(row)
    write_changed(downloads / "implementation.csv", stream.getvalue())
    summary = ["Implementation-to-requirement coverage", "======================================", "",
               f"**{result['standards_traced_functions']} / {result['total_functions']} parsed function "
               f"definitions ({result['percent_standards']}%) are associated with requirements from "
               "standards and project specifications.**", "",
               f"A further {result['objective_only_functions']} definitions are associated only with the "
               "derived model objectives (``NUVUS_MODEL_*``), which state what this simulation is for and "
               "carry no compliance meaning. Together, "
               f"{result['traced_functions']} / {result['total_functions']} ({result['percent']}%) have "
               "associated requirement IDs.", "",
               f"{result['untraced_functions']} definitions have no associated requirements; "
               f"{result['uncertain_functions']} definitions have parser uncertainty. "
               f"{result['files_with_traced_functions']} / {result['total_files']} source files "
               "contain at least one traced function.", "",
               f"{result['requirements_with_functions']} / {len(known)} requirements are associated "
               "with these traced functions. This differs from having a source pointer to a configuration field or declaration.", "",
               "This measures **function-level traceability**, not statement coverage, behavioral "
               "completeness, test coverage, or protocol compliance. One marker can associate "
               "a requirement with a large function; that does not specify every line in it.", "",
               f"Snapshot: ``{revision}``. Recomputed from source on every Sphinx build.", "",
               ".. toctree::", "   :maxdepth: 1", "", "   implementation_inventory", "",
               "Counting rules", "--------------", "",
               "* Scope: all C++ function definitions under ``src/`` in ``.cpp`` and ``.hpp`` files, "
               "including inline methods, constructors, overloads, and experiment helpers.",
               "* Each parsed definition counts once. Declarations, data fields, constants, enums, "
               "macros, and lambdas are not separate function units. Tests, Python models, and external RTL are outside this metric.",
               "* A marker inside a function associates with the innermost containing definition. "
               "A preceding marker associates only when no non-comment code separates it from the definition (including a template wrapper).",
               "* File, namespace, class, or data-field markers do not blanket-cover functions. "
               "Multiple IDs in one function still count as one traced definition.",
               "* Inactive preprocessor branches are parsed as written; this is not build-variant coverage. "
               "Definitions with parser errors stay in the denominator but are excluded from the traced numerator.",
               "* Requirements and test outcomes are not changed by this calculation.", "",
               "Per-file coverage", "-----------------", "", ".. list-table::", "   :header-rows: 1", "",
               "   * - Source file", "     - Traced / total", "     - Percent", "     - Untraced", "     - Uncertain"]
    for file in result["files"]:
        percent = f"{100 * file['traced'] / file['functions']:.1f}%" if file["functions"] else "N/A (no definitions)"
        url = f"https://github.com/NUVUS-GmbH/axi-fate-over-ucie/blob/{revision}/{file['path']}"
        summary.extend([f"   * - `{file['path']} <{url}>`_", f"     - {file['traced']} / {file['functions']}",
                        f"     - {percent}", f"     - {file['untraced']}", f"     - {file['parse_uncertain']}"])
    summary.extend(["", "Untraced implementation backlog", "-------------------------------", "",
                    ".. needtable::", "   :filter: type == 'impl' and status == 'untraced'",
                    "   :columns: id; title; source_file", "   :style: datatables", "",
                    "Traced implementation", "---------------------", "", ".. needtable::",
                    "   :filter: type == 'impl' and status == 'traced'",
                    "   :columns: id; title; requirements; source_file", "   :style: datatables", "",
                    "Requirement-to-implementation view", "----------------------------------", "",
                    ".. needtable::", "   :filter: type == 'req'",
                    "   :columns: id; title; requirements_back", "   :style: datatables", "",
                    "Parser diagnostics and non-function markers", "------------------------------------------", "",
                    f"{len(result['parse_diagnostics'])} parser diagnostics; "
                    f"{len(result['unassigned_markers'])} markers outside function associations. "
                    "These markers still supply Sphinx-CodeLinks source references, but do not increase function coverage.", ""])
    for item in result["parse_diagnostics"]:
        summary.append(f"* ``{item['source_file']}:{item['line']}``: {item['kind']}.")
    summary.extend(["", "Full marker accounting and parser diagnostics are included in the JSON export. "
                    "Files with parser recovery may contain constructs the function inventory misses; "
                    "the denominator is the set of parsed definitions, not a compiler-verified total.", "",
                    "Downloads", "---------", "",
                    ":download:`JSON report <../_static/coverage/implementation.json>` · "
                    ":download:`CSV inventory <../_static/coverage/implementation.csv>`", ""])
    for index in range(1, len(summary)):
        if summary[index] and set(summary[index]) <= {"=", "-"}:
            summary[index] = summary[index][0] * len(summary[index - 1])
    write_changed(output / "implementation_coverage.rst", "\n".join(summary))
    inventory = ["Implementation inventory", "========================", "",
                 "Each item is a parsed function definition. Its requirements links express association, not satisfaction.", ""]
    for function in result["functions"]:
        title = " ".join(function["name"].split())
        inventory.extend([f".. impl:: {title}", f"   :id: {function['id']}",
                          f"   :status: {function['status']}", f"   :source_file: {function['source_file']}",
                          "   :scope: cpp_function"])
        if function["requirements"]:
            inventory.append("   :requirements: " + "; ".join(function["requirements"]))
        inventory.extend(["", f"   `Source definition (line {function['line_start']}) <{function['url']}>`__", "",
                          f"   Definition spans lines {function['line_start']}–{function['line_end']}. "
                          "Associated requirement IDs do not imply full behavioral coverage.", "",
                          "   .. code-block:: cpp", "", "      " + function["signature"], ""])
    write_changed(output / "implementation_inventory.rst", "\n".join(inventory))
    return result
