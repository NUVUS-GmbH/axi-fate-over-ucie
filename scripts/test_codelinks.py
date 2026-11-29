#!/usr/bin/env python3
"""Integration regression: source markers follow code and reject unknown IDs."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile


def run():
    with tempfile.TemporaryDirectory(prefix="ucie-codelinks-test-") as tmp:
        root = Path(tmp)
        docs = root / "docs"
        src = root / "src"
        docs.mkdir()
        src.mkdir()
        (docs / "conf.py").write_text(
            "extensions = ['sphinx_needs', 'sphinx_codelinks']\n"
            "project = 'Source-link regression'\n"
            "version = '1'\nneeds_build_json = True\n"
        )
        (docs / "index.rst").write_text(
            "Source links\n============\n\n"
            ".. req:: Example requirement\n   :id: REQ_EXAMPLE\n\n"
            ".. src-trace::\n   :project: sample\n"
        )
        (docs / "ubproject.toml").write_text(
            '[codelinks]\nset_remote_url = true\nset_local_url = false\n'
            '[codelinks.projects.sample]\nref_url_field = "code_url"\n'
            'remote_url_pattern = "https://example.org/blob/{commit}/{path}#L{line}"\n'
            '[codelinks.projects.sample.source_discover]\nsrc_dir = "../src"\n'
            'include = ["**/*.cpp"]\ncomment_type = "cpp"\n'
            '[codelinks.projects.sample.analyse]\ncomment_type = "cpp"\n'
            'get_need_id_refs = true\nget_oneline_needs = false\n'
            '[codelinks.projects.sample.analyse.need_id_refs]\nmarkers = ["@need-ids:"]\n'
        )
        code = "// @need-ids: REQ_EXAMPLE\nint answer() { return 42; }\n"
        file = src / "sample.cpp"
        file.write_text(code)

        def git(*args):
            return subprocess.check_output(
                ["git", "-c", "user.name=Traceability Test", "-c", "user.email=test@example.invalid",
                 "-c", "commit.gpgsign=false", *args], cwd=root, stderr=subprocess.STDOUT, text=True)

        git("init", "-q")
        git("remote", "add", "origin", "https://github.com/example/traceability-fixture.git")
        git("add", ".")
        git("commit", "-qm", "Initial fixture")

        def build():
            return subprocess.run(
                [sys.executable, "-m", "sphinx", "-W", "--keep-going", "-b", "html",
                 "-d", str(root / "doctrees"), str(docs), str(root / "html")],
                capture_output=True, text=True)

        def assert_link(line):
            result = build()
            assert result.returncode == 0, result.stdout + result.stderr
            data = json.loads((root / "html/needs.json").read_text())
            need = data["versions"][data["current_version"]]["needs"]["REQ_EXAMPLE"]
            revision = git("rev-parse", "HEAD").strip()
            assert need["code_url"] == [f"https://example.org/blob/{revision}/src/sample.cpp#L{line}"]

        assert_link(1)
        # Incremental build: moving the marker and committing must update both
        # its line number and revision, without touching the RST requirement.
        file.write_text("// Added context\n\n" + code)
        git("add", "src/sample.cpp")
        git("commit", "-qm", "Move marker")
        assert_link(3)
        file.write_text("// @need-ids: REQ_MISSING\nint answer() { return 42; }\n")
        result = build()
        assert result.returncode != 0, "An unknown requirement must fail the strict build"
        assert "REQ_MISSING" in result.stdout + result.stderr
        print("PASS: marker extraction, incremental line/revision updates, and unknown-ID rejection.")


if __name__ == "__main__":
    run()
