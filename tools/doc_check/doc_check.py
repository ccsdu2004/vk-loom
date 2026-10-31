#!/usr/bin/env python3
"""Validate Loom documentation cross-references and contract indexes.

Checks
------
- document / ADR file naming and numbering
- every referenced document, ADR and section exists
- ADR index status values; no pending ADRs with --frozen
- code fences are balanced
- public `loom::Type` symbols in code blocks appear in 06 / 07
- policy contract counts agree between 06 and 07
- test names in ADR acceptance tables are mapped in 07 section 10
- local markdown links resolve

Usage
-----
    python tools/doc_check/doc_check.py [--root PATH] [--frozen] [--verbose]

Exit codes: 0 = ok, 1 = errors, 2 = usage or I/O failure.
"""

import argparse
import re
import sys
from pathlib import Path

DOC_FILE_RE = re.compile(r"^(\d{2})-LOOM-([A-Z0-9-]+)\.md$")
ADR_FILE_RE = re.compile(r"^ADR-(\d{3})-([a-z0-9-]+)\.md$")
HEADING_RE = re.compile(r"^(#{2,4})\s+(\d+(?:\.\d+)*)\.?(?:\s+|$)")
SECTION_REF_RE = re.compile(r"§\s*(\d+(?:\.\d+)*)")
DOC_TOKEN_END_RE = re.compile(
    r"(?<![\w.\-])(\d{2})(?:-LOOM-[A-Z0-9-]+\.md)?\s*$"
)
FILE_REF_RE = re.compile(r"(?<![\w\-])(\d{2}-LOOM-[A-Z0-9-]+\.md)")
ADR_REF_RE = re.compile(r"(?<![\w\-])(ADR-\d{3})(?![\w\-])")
ADR_FILE_REF_RE = re.compile(r"(?<![\w\-])(ADR-\d{3}-[a-z0-9\-]+\.md)")
FENCE_RE = re.compile(r"^\s*```")
MARKDOWN_LINK_RE = re.compile(r"\[[^\]]+\]\(([^)]+)\)")
ADR_INDEX_ROW_RE = re.compile(
    r"^\|\s*(ADR-\d{3})\s*\|\s*([^|]*)\|\s*([A-Za-z]+)\s*\|\s*([^|]*)\|"
)
ADR_STATUS_RE = re.compile(r"^\|\s*状态\s*\|\s*([A-Za-z]+)")
TEST_FILE_RE = re.compile(r"test/contract/[A-Za-z0-9_./\-]+\.h")
TEST_NAME_RE = re.compile(r"^[A-Z][A-Za-z0-9]+$")

VALID_ADR_STATUS = {
    "accepted",
    "proposed",
    "deferred",
    "rejected",
    "superseded",
}


class Checker:
    def __init__(self, root, frozen=False, verbose=False):
        self.root = root
        self.doc_dir = root / "doc"
        self.adr_dir = self.doc_dir / "adr"
        self.frozen = frozen
        self.verbose = verbose
        self.errors = []
        self.warnings = []
        self.texts = {}
        self.sections = {}
        self.docs_by_num = {}
        self.adr_index = {}
        self.adr_files = {}
        self.mapped_tests = {}

    # -- diagnostics -----------------------------------------------------
    def error(self, path, line, message):
        self.errors.append((path, line, message))

    def warning(self, path, line, message):
        self.warnings.append((path, line, message))

    def rel(self, path):
        try:
            return path.relative_to(self.root).as_posix()
        except ValueError:
            return path.as_posix()

    def read(self, path):
        if path in self.texts:
            return self.texts[path]
        try:
            text = path.read_text(encoding="utf-8")
        except OSError as exc:
            self.error(path, 0, "cannot read file: %s" % exc)
            text = ""
        except UnicodeDecodeError as exc:
            self.error(path, 0, "not valid UTF-8: %s" % exc)
            text = ""
        self.texts[path] = text
        return text

    def warn(self, path, line, message):
        self.warning(path, line, message)

    # -- discovery -------------------------------------------------------
    def collect_files(self):
        if not self.doc_dir.is_dir():
            self.error(self.doc_dir, 0, "document directory does not exist")
            return

        for path in sorted(self.doc_dir.glob("*.md")):
            match = DOC_FILE_RE.match(path.name)
            if not match:
                self.warn(path, 0, "document file name does not match NN-LOOM-*.md")
                continue
            num = match.group(1)
            if num in self.docs_by_num:
                self.error(
                    path,
                    0,
                    "duplicate document number %s (also %s)"
                    % (num, self.rel(self.docs_by_num[num])),
                )
            self.docs_by_num[num] = path

        numbers = sorted(int(num) for num in self.docs_by_num)
        for expected, actual in enumerate(numbers, 1):
            if expected != actual:
                self.warning(
                    self.doc_dir,
                    0,
                    "document numbering has a gap before %02d" % actual,
                )
                break

        if not self.adr_dir.is_dir():
            self.warn(self.adr_dir, 0, "ADR directory does not exist")
            return
        for path in sorted(self.adr_dir.glob("ADR-*.md")):
            match = ADR_FILE_RE.match(path.name)
            if not match:
                self.warn(path, 0, "ADR file name does not match ADR-NNN-*.md")
                continue
            num = match.group(1)
            if num in self.adr_files:
                self.error(
                    path,
                    0,
                    "duplicate ADR number %s (also %s)"
                    % (num, self.rel(self.adr_files[num])),
                )
            self.adr_files[num] = path

    # -- parsing ---------------------------------------------------------
    def parse_sections(self):
        for path in list(self.docs_by_num.values()) + list(self.adr_files.values()):
            text = self.read(path)
            sections = {}
            for line_no, line in enumerate(text.splitlines(), 1):
                match = HEADING_RE.match(line)
                if not match:
                    continue
                number = match.group(2)
                if number in sections:
                    self.error(
                        path,
                        line_no,
                        "duplicate section %s (first at line %d)"
                        % (number, sections[number]),
                    )
                else:
                    sections[number] = line_no
            self.sections[path] = sections

    def section_exists(self, path, number):
        sections = self.sections.get(path, {})
        if number in sections:
            return True
        prefix = number + "."
        return any(key.startswith(prefix) for key in sections)

    def section_lines(self, path, number):
        text = self.read(path)
        lines = text.splitlines()
        start = self.sections.get(path, {}).get(number)
        if start is None:
            return []
        end = len(lines)
        for index in range(start, len(lines)):
            if HEADING_RE.match(lines[index]):
                end = index
                break
        return [(line_no + 1, lines[line_no]) for line_no in range(start, end)]

    # -- checks ----------------------------------------------------------
    def check_fences(self):
        for path in list(self.docs_by_num.values()) + list(self.adr_files.values()):
            count = 0
            for line in self.read(path).splitlines():
                if FENCE_RE.match(line):
                    count += 1
            if count % 2:
                self.error(path, 0, "unbalanced code fences (%d)" % count)

    def check_file_refs(self):
        for path in list(self.docs_by_num.values()) + list(self.adr_files.values()):
            for line_no, line in enumerate(self.read(path).splitlines(), 1):
                clean = line.replace("`", "")
                for match in FILE_REF_RE.finditer(clean):
                    name = match.group(1)
                    if not (self.doc_dir / name).is_file():
                        self.error(
                            path, line_no, "references missing document: %s" % name
                        )
                for match in ADR_FILE_REF_RE.finditer(clean):
                    name = match.group(1)
                    if not (self.adr_dir / name).is_file():
                        self.error(
                            path, line_no, "references missing ADR file: %s" % name
                        )

    def check_section_refs(self):
        paths = list(self.docs_by_num.values()) + list(self.adr_files.values())
        for path in paths:
            for line_no, line in enumerate(self.read(path).splitlines(), 1):
                clean = line.replace("`", "")
                line_target = None
                for match in SECTION_REF_RE.finditer(clean):
                    section = match.group(1)
                    prefix = clean[: match.start()]
                    token = DOC_TOKEN_END_RE.search(prefix)
                    if token:
                        number = token.group(1)
                        target = self.docs_by_num.get(number)
                        if target is None:
                            self.error(
                                path,
                                line_no,
                                "section %s uses unknown document %s"
                                % (section, number),
                            )
                            continue
                        line_target = target
                        explicit = True
                    elif line_target is not None:
                        target = line_target
                        explicit = False
                        if not self.section_exists(target, section) and self.section_exists(
                            path, section
                        ):
                            target = path
                    else:
                        continue
                    if not self.section_exists(target, section):
                        message = "section %s not found in %s" % (
                            section,
                            self.rel(target),
                        )
                        if explicit:
                            self.error(path, line_no, message)
                        else:
                            self.warn(path, line_no, message)

    def check_public_types(self):
        contract_paths = [self.docs_by_num.get("06"), self.docs_by_num.get("07")]
        contract = ""
        for path in contract_paths:
            if path is not None:
                contract += self.read(path)
        if not contract:
            return
        paths = list(self.docs_by_num.values()) + list(self.adr_files.values())
        for path in paths:
            seen = set()
            in_fence = False
            for line_no, line in enumerate(self.read(path).splitlines(), 1):
                if FENCE_RE.match(line):
                    in_fence = not in_fence
                    continue
                if not in_fence:
                    continue
                for match in re.finditer(r"loom::([A-Z][A-Za-z0-9_]*)", line):
                    name = match.group(1)
                    if name in seen:
                        continue
                    seen.add(name)
                    if not re.search(
                        r"(?<![A-Za-z0-9_])%s(?![A-Za-z0-9_])"
                        % re.escape(name),
                        contract,
                    ):
                        self.error(
                            path,
                            line_no,
                            "public type loom::%s is not defined in 06 / 07" % name,
                        )

    def load_adr_index(self):
        path = self.adr_dir / "README.md"
        if not path.is_file():
            self.error(path, 0, "ADR index README.md does not exist")
            return
        text = self.read(path)
        seen = {}
        for line_no, line in enumerate(text.splitlines(), 1):
            match = ADR_INDEX_ROW_RE.match(line)
            if not match:
                continue
            adr, _decision, status, summary = match.groups()
            status = status.lower()
            if adr in seen:
                self.error(path, line_no, "duplicate ADR index row %s" % adr)
            seen[adr] = status
            if status not in VALID_ADR_STATUS:
                self.error(path, line_no, "unknown ADR status %r for %s" % (status, adr))
            if status == "proposed":
                if self.frozen:
                    self.error(path, line_no, "%s is still Proposed" % adr)
                else:
                    self.warn(path, line_no, "%s is Proposed" % adr)
            for file_ref in ADR_FILE_REF_RE.findall(summary):
                if not (self.adr_dir / file_ref).is_file():
                    self.error(
                        path, line_no, "index references missing ADR file: %s" % file_ref
                    )
        self.adr_index = seen

        numbers = sorted(int(adr[4:]) for adr in seen)
        for expected, actual in enumerate(numbers, 1):
            if expected != actual:
                self.warn(path, 0, "ADR numbering has a gap before %03d" % actual)
                break

    def check_adr_files(self):
        for num, path in self.adr_files.items():
            adr = "ADR-%s" % num
            if adr not in self.adr_index:
                self.error(path, 0, "%s is not listed in doc/adr/README.md" % adr)
                continue
            text = self.read(path)
            file_status = None
            for line in text.splitlines():
                match = ADR_STATUS_RE.match(line)
                if match:
                    file_status = match.group(1).lower()
                    break
            if file_status is None:
                self.warn(path, 0, "missing '| 状态 | ... |' row")
            elif file_status != self.adr_index[adr]:
                self.error(
                    path,
                    0,
                    "status %s does not match index status %s"
                    % (file_status, self.adr_index[adr]),
                )

    def check_adr_mentions(self):
        paths = list(self.docs_by_num.values()) + list(self.adr_files.values())
        for path in paths:
            for line_no, line in enumerate(self.read(path).splitlines(), 1):
                clean = line.replace("`", "")
                for match in ADR_REF_RE.finditer(clean):
                    adr = match.group(1)
                    if adr not in self.adr_index:
                        self.error(
                            path, line_no, "references unknown ADR: %s" % adr
                        )

    def load_policy_counts(self):
        counts_06 = self._policy_table(self.docs_by_num.get("06"), "2.11", False)
        counts_07 = self._policy_table(self.docs_by_num.get("07"), "9", True)
        if counts_06 is None or counts_07 is None:
            return
        for policy in sorted(set(counts_06) | set(counts_07)):
            if policy not in counts_06:
                self.error(
                    self.docs_by_num["06"], 0, "policy %s missing from 06 section 2.11" % policy
                )
                continue
            if policy not in counts_07:
                self.error(
                    self.docs_by_num["07"], 0, "policy %s missing from 07 section 9" % policy
                )
                continue
            file_06, count_06 = counts_06[policy]
            file_07, count_07 = counts_07[policy]
            if file_06 != file_07:
                self.error(
                    self.docs_by_num["06"],
                    0,
                    "policy %s test file %s != %s in 07 section 9"
                    % (policy, file_06, file_07),
                )
            if count_06 != count_07:
                self.error(
                    self.docs_by_num["06"],
                    0,
                    "policy %s count %d != %d in 07 section 9"
                    % (policy, count_06, count_07),
                )

    def _policy_table(self, path, section, wide):
        if path is None:
            return None
        if wide:
            pattern = re.compile(
                r"^\|\s*`?(\w+Policy)`?\s*\|[^|]*\|[^|]*\|\s*"
                r"`?(test/contract/[^`|]+)`?\s*\|\s*(\d+)\s*\|"
            )
        else:
            pattern = re.compile(
                r"^\|\s*`?(\w+Policy)`?\s*\|\s*"
                r"`?(test/contract/[^`|]+)`?\s*\|\s*(\d+)\s*\|"
            )
        result = {}
        for line_no, line in self.section_lines(path, section):
            match = pattern.match(line)
            if not match:
                continue
            policy, test_file, count = match.groups()
            result[policy] = (test_file.strip(), int(count))
        if not result:
            self.error(path, 0, "no policy contract rows found in section %s" % section)
        return result

    def load_test_mapping(self):
        path = self.docs_by_num.get("07")
        if path is None:
            return
        last_file = None
        for line_no, line in self.section_lines(path, "10"):
            if not line.strip().startswith("|"):
                continue
            cells = [cell.strip() for cell in line.strip().strip("|").split("|")]
            if len(cells) < 4:
                continue
            file_cell, test_cell = cells[-2], cells[-1]
            match = TEST_FILE_RE.search(file_cell)
            if match:
                last_file = match.group(0)
            elif "同上" in file_cell and last_file:
                pass
            else:
                continue
            assert last_file is not None
            for name in re.split(r"\s*/\s*", test_cell.replace("`", "")):
                name = name.strip()
                if TEST_NAME_RE.match(name):
                    self.mapped_tests.setdefault(last_file, set()).add(name)

        if not self.mapped_tests:
            self.error(path, 0, "no contract test mapping rows found in section 10")

    def check_adr_acceptance_tests(self):
        all_names = set()
        for names in self.mapped_tests.values():
            all_names.update(names)
        for num, path in self.adr_files.items():
            if "8" not in self.sections.get(path, {}):
                continue
            for line_no, line in self.section_lines(path, "8"):
                match = re.match(r"^\|\s*`([A-Z][A-Za-z0-9]+)`\s*\|", line)
                if not match:
                    continue
                name = match.group(1)
                if name not in all_names:
                    self.error(
                        path,
                        line_no,
                        "acceptance test %s is not mapped in 07 section 10" % name,
                    )

    def check_markdown_links(self):
        for path in list(self.docs_by_num.values()) + list(self.adr_files.values()):
            in_fence = False
            for line_no, line in enumerate(self.read(path).splitlines(), 1):
                if FENCE_RE.match(line):
                    in_fence = not in_fence
                    continue
                if in_fence:
                    continue
                text = re.sub(r"`[^`]*`", "", line)
                for target in MARKDOWN_LINK_RE.findall(text):
                    target = target.strip()
                    if (
                        target.startswith(("http://", "https://", "mailto:", "#"))
                        or not target
                    ):
                        continue
                    target = target.split("#", 1)[0]
                    if not target:
                        continue
                    if not (path.parent / target).exists():
                        self.error(
                            path, line_no, "markdown link target does not exist: %s" % target
                        )

    def check_adr_flow_tool_ref(self):
        path = self.adr_dir / "README.md"
        if not path.is_file():
            return
        text = self.read(path)
        if "tools/doc_check" not in text:
            return
        tool = self.root / "tools" / "doc_check" / "doc_check.py"
        if not tool.is_file():
            self.error(path, 0, "ADR flow references tools/doc_check, but it is missing")

    # -- driver ----------------------------------------------------------
    def run(self):
        self.collect_files()
        if not self.docs_by_num:
            self.error(self.doc_dir, 0, "no NN-LOOM-*.md documents found")
            return 1
        self.parse_sections()
        self.check_fences()
        self.check_public_types()
        self.check_file_refs()
        self.load_adr_index()
        self.check_adr_files()
        self.check_adr_mentions()
        self.check_section_refs()
        self.load_policy_counts()
        self.load_test_mapping()
        self.check_adr_acceptance_tests()
        self.check_markdown_links()
        self.check_adr_flow_tool_ref()
        self.report()
        return 1 if self.errors else 0

    def report(self):
        if self.verbose:
            print("doc_check: %d documents, %d ADR files, %d mapped test files"
                  % (len(self.docs_by_num), len(self.adr_files), len(self.mapped_tests)))
            for num in sorted(self.docs_by_num):
                print("  doc %s: %s" % (num, self.rel(self.docs_by_num[num])))
        for path, line, message in self.errors:
            location = self.rel(path)
            if line:
                location += ":%d" % line
            print("[ERROR] %s: %s" % (location, message))
        for path, line, message in self.warnings:
            location = self.rel(path)
            if line:
                location += ":%d" % line
            print("[WARN]  %s: %s" % (location, message))
        print(
            "doc_check: %d error(s), %d warning(s)"
            % (len(self.errors), len(self.warnings))
        )


def parse_args(argv):
    parser = argparse.ArgumentParser(
        description="Validate Loom documentation cross-references."
    )
    parser.add_argument(
        "--root",
        type=Path,
        default=Path(__file__).resolve().parents[2],
        help="repository root (default: two levels above this script)",
    )
    parser.add_argument(
        "--frozen",
        action="store_true",
        help="treat Proposed ADRs as errors (freeze gate)",
    )
    parser.add_argument(
        "--verbose",
        action="store_true",
        help="print checked documents",
    )
    return parser.parse_args(argv)


def main(argv=None):
    args = parse_args(argv if argv is not None else sys.argv[1:])
    root = args.root.resolve()
    if not (root / "doc").is_dir():
        print("doc_check: not a Loom repository root: %s" % root)
        return 2
    checker = Checker(root, frozen=args.frozen, verbose=args.verbose)
    try:
        return checker.run()
    except KeyboardInterrupt:
        print("doc_check: interrupted")
        return 2


if __name__ == "__main__":
    sys.exit(main())
