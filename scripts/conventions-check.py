#!/usr/bin/env python3
import fnmatch
import json
import os
import re
import subprocess
import sys

SIBLINGS = ["foo_ui_panels", "foo_navidrome", "foo_js_panel"]
SHARED_FILES = [
    "scripts/conventions-check.py",
    "scripts/release-notes.sh",
    "scripts/dev-setup.sh",
    ".githooks/pre-commit",
    ".githooks/commit-msg",
    ".githooks/pre-push",
    ".github/workflows/conventions.yml",
    "docs/agents/claude-settings.json",
]
PAIRED_FILES = [
    ("foo_ui_panels", "foo_js_panel", "src/core/js_panel_api.h"),
    ("foo_ui_panels", "foo_js_panel", "scripts/ucrt-arm64ec-lib.sh"),
]
VENDORED = ("foo_ui_panels", "foo_navidrome", "third_party/panels_ui/", [
    "src/update/update_core.h",
    "src/update/update_core.cpp",
    "src/update/updater.h",
    "src/update/updater.cpp",
    "src/mcp/json.h",
    "src/mcp/json.cpp",
    "third_party/miniz/miniz.h",
    "third_party/miniz/miniz.c",
    "third_party/miniz/LICENSE",
    "third_party/miniz/VERSION.txt",
])
VERSION_NAME = re.compile(rb"\b(PUI|JSP|NAVIDROME|COMPONENT)_VERSION\b")
PATHS_IGNORE_WORKFLOW = {
    "foo_ui_panels": ".github/workflows/build.yml",
    "foo_navidrome": ".github/workflows/release.yml",
    "foo_js_panel": ".github/workflows/build.yml",
}
SKIP_DIRS = ("third_party/",)
BINARY_EXT = {".png", ".jpg", ".jpeg", ".gif", ".ico", ".icns", ".bmp", ".webp", ".ttf", ".otf", ".zip", ".pdf"}
CODE_DIRS = ("src/", "tests/", "scripts/", "tools/", "cmake/", ".githooks/", ".github/workflows/")
CODE_FILES = ("Makefile", "CMakeLists.txt", "build.sh")
DATA_DIRS = ("tests/scripts/", "tests/skins/", "tests/webui", "tests/fixtures/", "tests/data/")
C_EXT = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".m", ".mm"}
HASH_EXT = {".sh", ".py", ".cmake", ".yml", ".yaml"}
INVISIBLE = re.compile("[\u00a0\u00ad\u034f\u061c\u115f\u1160\u17b4\u17b5\u180e\u2000-\u200f\u2028-\u202f\u205f-\u2064\u2066-\u206f\u3000\u3164\ufeff\ufff9-\ufffb]")
RELEASING = {"feat", "fix", "perf", "refactor"}
SUBJECT = re.compile(r"^(feat|fix|perf|refactor|chore|docs|ci|style|test|build|revert)(\([^)\s]+\))?!?: \S")
AI_NAMES = r"(claude|anthropic|openai|chatgpt|gpt-?\d|codex|copilot|gemini|cursor|aider|devin|windsurf|\bai\b|llm)"
ATTRIBUTION = [
    re.compile(r"co-authored-by:.*" + AI_NAMES, re.I),
    re.compile(r"(generated|written|created|authored|assisted) (with|by|using) \[?(the )?" + AI_NAMES, re.I),
    re.compile(r"\U0001F916"),
    re.compile(r"noreply@anthropic\.com", re.I),
]


def git(*args, cwd=None, check=True):
    r = subprocess.run(["git"] + list(args), cwd=cwd, capture_output=True)
    if check and r.returncode != 0:
        raise SystemExit("git %s: %s" % (" ".join(args), r.stderr.decode(errors="replace").strip()))
    return r.stdout.decode(errors="replace")


ROOT = git("rev-parse", "--show-toplevel").strip()


def repo_name(root=ROOT):
    url = git("config", "--get", "remote.origin.url", cwd=root, check=False).strip()
    name = os.path.basename(url[:-4] if url.endswith(".git") else url)
    return name if name in SIBLINGS else os.path.basename(root)


def sibling_root(name):
    path = os.path.join(os.path.dirname(ROOT), name)
    if os.path.isdir(os.path.join(path, ".git")) or os.path.isfile(os.path.join(path, ".git")):
        return path
    return None


def tracked(untracked=False):
    extra = ["--others", "--exclude-standard"] if untracked else []
    return [p for p in git("ls-files", "--cached", "-z", *extra).split("\0") if p]


def eligible(path):
    if path.startswith(SKIP_DIRS) or os.path.splitext(path)[1].lower() in BINARY_EXT:
        return False
    return True


def is_code(path):
    if path.startswith(DATA_DIRS):
        return False
    return path.startswith(CODE_DIRS) or path in CODE_FILES


def lang(path, text):
    base = os.path.basename(path)
    ext = os.path.splitext(path)[1].lower()
    if ext in C_EXT:
        return "c"
    if ext == ".js":
        return "js"
    if ext in HASH_EXT or base in ("Makefile", "CMakeLists.txt") or path.startswith(".githooks/"):
        return "hash"
    if not ext and text.startswith("#!"):
        return "hash"
    return None


def c_scan(lines):
    out = []
    raw_lines = set()
    state = None
    raw_end = None
    for n, line in enumerate(lines, 1):
        i = 0
        flagged = state == "block"
        while i < len(line):
            ch = line[i]
            if state == "block":
                j = line.find("*/", i)
                if j < 0:
                    break
                state = None
                i = j + 2
                continue
            if state == "raw":
                j = line.find(raw_end, i)
                if j < 0:
                    break
                state = None
                i = j + len(raw_end)
                continue
            m = re.match(r'(?:u8|u|U|L)?R"([^()\\\s]{0,16})\(', line[i:])
            if m and (i == 0 or not (line[i - 1].isalnum() or line[i - 1] == "_")):
                raw_end = ")" + m.group(1) + '"'
                state = "raw"
                i += m.end()
                continue
            if ch in "\"'":
                if ch == "'" and i > 0 and line[i - 1].isalnum() and i + 1 < len(line) and line[i + 1].isalnum():
                    i += 1
                    continue
                j = i + 1
                while j < len(line) and line[j] != ch:
                    j += 2 if line[j] == "\\" else 1
                i = j + 1
                continue
            if line.startswith("//", i):
                flagged = True
                break
            if line.startswith("/*", i):
                flagged = True
                state = "block"
                i += 2
                continue
            i += 1
        if flagged:
            out.append(n)
        if state == "raw":
            raw_lines.add(n)
    return out, raw_lines


def js_comments(lines):
    out = []
    block = False
    for n, line in enumerate(lines, 1):
        s = line.strip()
        if block:
            out.append(n)
            if "*/" in s:
                block = False
            continue
        if s.startswith("//"):
            out.append(n)
        elif s.startswith("/*"):
            out.append(n)
            block = "*/" not in s
    return out


def hash_comments(path, lines):
    out = []
    heredoc = None
    triple = None
    is_py = path.endswith(".py")
    is_sh = not is_py and not path.endswith((".yml", ".yaml", ".cmake")) and os.path.basename(path) not in ("CMakeLists.txt",)
    for n, line in enumerate(lines, 1):
        s = line.strip()
        if heredoc:
            if (s if heredoc[1] else line.rstrip("\n")) == heredoc[0]:
                heredoc = None
            continue
        if triple:
            if triple in line:
                triple = None
            continue
        if n == 1 and s.startswith("#!"):
            continue
        if s.startswith("#") and not (is_py and n <= 2 and re.match(r"#.*coding[:=]", s)):
            out.append(n)
            continue
        if is_sh:
            m = re.search(r"<<(-?)\s*['\"]?([A-Za-z_][A-Za-z0-9_]*)['\"]?", line)
            if m:
                heredoc = (m.group(2), m.group(1) == "-")
        if is_py:
            for q in ('"""', "'''"):
                if line.count(q) % 2 == 1:
                    triple = q
                    break
    return out


def check_text(path, data, errors):
    if b"\0" in data:
        return
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError:
        errors.append("%s: not UTF-8" % path)
        return
    if not text:
        return
    if text.startswith("\ufeff"):
        errors.append("%s: starts with a BOM" % path)
    crlf = "\r\n" in text and text.count("\r\n") == text.count("\n")
    body = text.replace("\r\n", "\n") if crlf else text
    if not body.endswith("\n"):
        errors.append("%s: no newline at end of file" % path)
    elif body.endswith("\n\n"):
        errors.append("%s: blank lines at end of file" % path)
    lines = body.split("\n")
    if lines and lines[-1] == "":
        lines = lines[:-1]
    kind = lang(path, body)
    c_found, raw_lines = c_scan(lines) if kind == "c" else ([], set())
    for n, line in enumerate(lines, 1):
        if line != line.rstrip(" \t\r") and n not in raw_lines:
            errors.append("%s:%d: trailing whitespace" % (path, n))
        m = INVISIBLE.search(line)
        if m:
            errors.append("%s:%d: invisible or non-standard space U+%04X" % (path, n, ord(m.group(0))))
    if is_code(path):
        found = []
        if kind == "c":
            found = c_found
        elif kind == "js":
            found = js_comments(lines)
        elif kind == "hash":
            found = hash_comments(path, lines)
        for n in found:
            errors.append("%s:%d: code comment (AGENTS.md: no code comments)" % (path, n))


def check_files(paths, staged=False):
    errors = []
    for p in paths:
        if not eligible(p):
            continue
        if staged:
            r = subprocess.run(["git", "show", ":" + p], cwd=ROOT, capture_output=True)
            if r.returncode != 0:
                continue
            data = r.stdout
        else:
            full = os.path.join(ROOT, p)
            if not os.path.isfile(full) or os.path.islink(full):
                continue
            with open(full, "rb") as f:
                data = f.read()
        check_text(p, data, errors)
    return errors


def check_message(text, where="commit message"):
    errors = []
    lines = [l for l in text.split("\n") if not l.startswith("#")]
    subject = next((l for l in lines if l.strip()), "")
    if not subject:
        return errors
    if not (SUBJECT.match(subject) or subject.startswith(("Merge ", "Revert \"", "fixup! ", "squash! ", "amend! "))):
        errors.append("%s: subject is not a Conventional Commit (type(scope): text): %s" % (where, subject))
    for l in lines:
        for rx in ATTRIBUTION:
            if rx.search(l):
                errors.append("%s: AI attribution is not allowed: %s" % (where, l.strip()))
                break
        m = INVISIBLE.search(l)
        if m:
            errors.append("%s: invisible character U+%04X" % (where, ord(m.group(0))))
    return errors


def commit_range(base, head):
    zero = re.fullmatch(r"0*", base or "")
    if zero:
        args = [head, "--not", "--remotes"]
    else:
        args = ["%s..%s" % (base, head)]
    out = git("rev-list", "--no-merges", *args, check=False).split()
    return out


def check_commits(shas):
    errors = []
    for sha in shas:
        msg = git("log", "-1", "--format=%B", sha)
        errors += check_message(msg, "commit %s" % sha[:9])
    return errors


def changed_files(shas):
    files = set()
    for sha in shas:
        files.update(p for p in git("diff-tree", "--no-commit-id", "--name-only", "-r", "--root", sha).split("\n") if p)
    return sorted(p for p in files if os.path.exists(os.path.join(ROOT, p)))


def last_tag():
    return git("describe", "--tags", "--abbrev=0", "--match", "v[0-9]*", check=False).strip()


def check_changelog():
    tag = last_tag()
    if not tag or not os.path.isfile(os.path.join(ROOT, "CHANGELOG.md")):
        return []
    bump = 0
    for block in git("log", "--no-merges", "--format=%B%x00", "%s..HEAD" % tag).split("\0"):
        block = block.strip()
        if not block:
            continue
        m = SUBJECT.match(block.split("\n", 1)[0])
        if not m:
            continue
        kind = m.group(1)
        if "!" in block.split(":", 1)[0] or re.search(r"^BREAKING[ -]CHANGE:", block, re.M):
            bump = max(bump, 3)
        elif kind == "feat":
            bump = max(bump, 2)
        elif kind in RELEASING:
            bump = max(bump, 1)
    if not bump:
        return []
    major, minor, patch = (int(x) for x in tag.lstrip("v").split("-")[0].split(".")[:3])
    nxt = {3: (major + 1, 0, 0), 2: (major, minor + 1, 0), 1: (major, minor, patch + 1)}[bump]
    version = "%d.%d.%d" % nxt
    with open(os.path.join(ROOT, "CHANGELOG.md"), encoding="utf-8") as f:
        if re.search(r"^## \[%s\]" % re.escape(version), f.read(), re.M):
            return []
    return ["CHANGELOG.md: releasing commits since %s need a '## [%s](compare link) (date)' section (Shared conventions > Changelog = release notes)" % (tag, version)]


def paths_ignore_patterns(workflow):
    pats = []
    inside = False
    indent = None
    with open(os.path.join(ROOT, workflow), encoding="utf-8") as f:
        for line in f:
            if re.match(r"\s*paths-ignore:\s*$", line):
                inside = True
                indent = None
                continue
            if inside:
                m = re.match(r"(\s*)-\s*['\"]?([^'\"]+?)['\"]?\s*$", line)
                if m and (indent is None or len(m.group(1)) == indent):
                    indent = len(m.group(1))
                    pats.append(m.group(2))
                else:
                    inside = False
    return set(pats)


def strip_paths_ignore(text):
    out = []
    inside = False
    for line in text.split("\n"):
        if re.match(r"\s*paths-ignore:\s*$", line):
            inside = True
            continue
        if inside and re.match(r"\s*-\s", line):
            continue
        inside = False
        out.append(line)
    return "\n".join(out)


def glob_match(path, pat):
    rx = ""
    i = 0
    while i < len(pat):
        if pat.startswith("**", i):
            rx += ".*"
            i += 2
        elif pat[i] == "*":
            rx += "[^/]*"
            i += 1
        elif pat[i] == "?":
            rx += "[^/]"
            i += 1
        else:
            rx += re.escape(pat[i])
            i += 1
    return re.fullmatch(rx, path) is not None


def make_targets_recipes():
    path = os.path.join(ROOT, "Makefile")
    recipes = {}
    deps = {}
    if not os.path.isfile(path):
        return recipes, deps
    current = []
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = re.match(r"^([A-Za-z0-9_.-]+(?:\s+[A-Za-z0-9_.-]+)*)\s*:(?!=)\s*(.*)$", line)
            if m and not line.startswith("\t"):
                current = m.group(1).split()
                for t in current:
                    recipes.setdefault(t, "")
                    deps.setdefault(t, []).extend(m.group(2).split())
                continue
            if line.startswith("\t"):
                for t in current:
                    recipes[t] += line
            elif line.strip() and not line.startswith(" "):
                current = []
    return recipes, deps


def check_paths_ignore():
    name = repo_name()
    workflow = PATHS_IGNORE_WORKFLOW.get(name)
    if not workflow or not os.path.isfile(os.path.join(ROOT, workflow)):
        return []
    pats = paths_ignore_patterns(workflow)
    files = tracked()
    candidates = [p for p in files if p.startswith(("scripts/", "tools/", "dev/"))]
    recipes, deps = make_targets_recipes()
    roots = [p for p in files if p.startswith(".github/workflows/") and p != ".github/workflows/conventions.yml"]
    roots += [p for p in (".releaserc.json", "CMakeLists.txt", "build.sh") if p in files]
    roots += [p for p in files if p.startswith("cmake/") or p.endswith((".vcxproj", ".pbxproj", ".xcconfig"))]
    used = set()
    direct = set()
    seen = set()
    queue = list(roots)
    targets = []
    while queue or targets:
        while queue:
            p = queue.pop()
            if p in seen:
                continue
            seen.add(p)
            try:
                with open(os.path.join(ROOT, p), encoding="utf-8", errors="replace") as f:
                    text = f.read()
            except OSError:
                continue
            if p.startswith(".github/workflows/"):
                text = strip_paths_ignore(text)
            if p in roots:
                targets += re.findall(r"\bmake\s+(?:-\S+\s+)*([a-z][A-Za-z0-9_.-]*)", text)
            for c in candidates:
                if c not in used and (c in text or re.search(r"(?<![\w.-])%s(?![\w.-])" % re.escape(os.path.basename(c)), text)):
                    used.add(c)
                    queue.append(c)
                    if p in roots:
                        direct.add(c)
        done = set()
        while targets:
            t = targets.pop()
            if t in done or t not in recipes:
                continue
            done.add(t)
            targets += deps.get(t, [])
            for c in candidates:
                if c not in used and (c in recipes[t] or re.search(r"(?<![\w.-])%s(?![\w.-])" % re.escape(os.path.basename(c)), recipes[t])):
                    used.add(c)
                    direct.add(c)
                    queue.append(c)
    errors = []
    for c in candidates:
        if c in used:
            continue
        if not any(glob_match(c, p) for p in pats):
            errors.append("%s: not used by CI, add it to paths-ignore in %s (Shared conventions > CI path filters)" % (c, workflow))
    for c in sorted(direct):
        hit = [p for p in pats if glob_match(c, p)]
        if hit:
            errors.append("%s: used by CI but ignored by '%s' in %s" % (c, hit[0], workflow))
    return errors


def shared_section(path):
    out = []
    inside = False
    with open(path, encoding="utf-8") as f:
        for line in f:
            if line.startswith("## Shared conventions"):
                inside = True
            elif line.startswith("## "):
                inside = False
            if inside:
                out.append(line)
    return "".join(out)


def read_bytes(path):
    with open(path, "rb") as f:
        return f.read()


def check_siblings():
    me = repo_name()
    roots = {me: ROOT}
    for s in SIBLINGS:
        if s != me:
            r = sibling_root(s)
            if r:
                roots[s] = r
    if len(roots) < 2:
        return []
    errors = []
    mine = os.path.join(ROOT, "AGENTS.md")
    for s, r in roots.items():
        if s == me:
            continue
        other = os.path.join(r, "AGENTS.md")
        if os.path.isfile(mine) and os.path.isfile(other) and shared_section(mine) != shared_section(other):
            errors.append("AGENTS.md: the Shared conventions section differs from ../%s/AGENTS.md" % s)
        for f in SHARED_FILES:
            a, b = os.path.join(ROOT, f), os.path.join(r, f)
            if os.path.isfile(a) != os.path.isfile(b):
                errors.append("%s: present in only one of %s and ../%s" % (f, me, s))
            elif os.path.isfile(a) and read_bytes(a) != read_bytes(b):
                errors.append("%s: differs from ../%s/%s" % (f, s, f))
        v = "scripts/version.sh"
        a, b = os.path.join(ROOT, v), os.path.join(r, v)
        if os.path.isfile(a) and os.path.isfile(b):
            na = VERSION_NAME.sub(b"X_VERSION", read_bytes(a))
            nb = VERSION_NAME.sub(b"X_VERSION", read_bytes(b))
            if na != nb:
                errors.append("%s: differs from ../%s/%s beyond the version variable prefix" % (v, s, v))
    for a_repo, b_repo, f in PAIRED_FILES:
        if me in (a_repo, b_repo) and a_repo in roots and b_repo in roots:
            pa, pb = os.path.join(roots[a_repo], f), os.path.join(roots[b_repo], f)
            if os.path.isfile(pa) and os.path.isfile(pb) and read_bytes(pa) != read_bytes(pb):
                errors.append("%s: differs between %s and %s (must stay byte-identical)" % (f, a_repo, b_repo))
    src_repo, dst_repo, prefix, files = VENDORED
    if me in (src_repo, dst_repo) and src_repo in roots and dst_repo in roots:
        for f in files:
            pa, pb = os.path.join(roots[src_repo], f), os.path.join(roots[dst_repo], prefix + f)
            if not os.path.isfile(pa) or not os.path.isfile(pb) or read_bytes(pa) != read_bytes(pb):
                errors.append("%s%s in %s: not a byte-identical copy of %s's %s" % (prefix, f, dst_repo, src_repo, f))
    return errors


def check_repo(siblings=True):
    errors = check_changelog() + check_paths_ignore()
    if siblings:
        errors += check_siblings()
    return errors


def report(errors, title):
    if errors:
        sys.stderr.write("%s: %d problem(s)\n" % (title, len(errors)))
        for e in errors:
            sys.stderr.write("  " + e + "\n")
        return 1
    return 0


def hook_input():
    try:
        return json.load(sys.stdin)
    except ValueError:
        return {}


def claude_post_edit():
    data = hook_input()
    path = (data.get("tool_input") or {}).get("file_path") or ""
    if not path:
        return 0
    path = os.path.realpath(path)
    root = os.path.realpath(ROOT)
    if not path.startswith(root + os.sep):
        return 0
    rel = os.path.relpath(path, root)
    if subprocess.run(["git", "check-ignore", "-q", rel], cwd=ROOT).returncode == 0:
        return 0
    errors = check_files([rel])
    if errors:
        sys.stderr.write("Fix these before going on (scripts/conventions-check.py):\n")
        for e in errors:
            sys.stderr.write("  " + e + "\n")
        return 2
    return 0


def claude_pre_bash():
    data = hook_input()
    cmd = (data.get("tool_input") or {}).get("command") or ""
    if not re.search(r"\bgit\b[^|;&]*\b(commit|push)\b", cmd):
        return 0
    problems = []
    for rx in ATTRIBUTION:
        m = rx.search(cmd)
        if m:
            problems.append("AI attribution in the command: %s" % m.group(0))
    if git("config", "--get", "core.hooksPath", check=False).strip() != ".githooks":
        problems.append("git hooks are not installed: run `make hooks` first")
    if problems:
        sys.stderr.write("Blocked (scripts/conventions-check.py):\n")
        for p in problems:
            sys.stderr.write("  " + p + "\n")
        return 2
    return 0


def merge_hooks(dst, src):
    for event, groups in src.get("hooks", {}).items():
        have = dst.setdefault("hooks", {}).setdefault(event, [])
        for g in groups:
            if g not in have:
                have.append(g)
    return dst


def install():
    git("config", "core.hooksPath", ".githooks")
    claude = os.path.join(ROOT, ".claude")
    os.makedirs(claude, exist_ok=True)
    template = os.path.join(ROOT, "docs", "agents", "claude-settings.json")
    settings = os.path.join(claude, "settings.json")
    if os.path.isfile(template):
        with open(template, encoding="utf-8") as f:
            src = json.load(f)
        dst = {}
        if os.path.isfile(settings):
            with open(settings, encoding="utf-8") as f:
                dst = json.load(f)
        with open(settings, "w", encoding="utf-8") as f:
            f.write(json.dumps(merge_hooks(dst, src), indent=2) + "\n")
    for sub in ("rules", "skills"):
        target = os.path.join("..", "docs", "agents", sub)
        link = os.path.join(claude, sub)
        if not os.path.isdir(os.path.join(ROOT, "docs", "agents", sub)):
            continue
        if os.path.islink(link):
            if os.readlink(link) == target:
                continue
            os.remove(link)
        elif os.path.exists(link):
            sys.stderr.write(".claude/%s exists and is not a link to docs/agents/%s: move its files there, then run make hooks again\n" % (sub, sub))
            continue
        os.symlink(target, link)
    print("hooks installed: core.hooksPath=.githooks, .claude/settings.json, .claude/rules and .claude/skills -> docs/agents")
    return 0


def main(argv):
    cmd = argv[0] if argv else "all"
    rest = argv[1:]
    if cmd == "files":
        return report(check_files(rest or tracked(untracked=True)), "files")
    if cmd == "staged":
        paths = [p for p in git("diff", "--cached", "--name-only", "--diff-filter=ACMR", "-z").split("\0") if p]
        return report(check_files(paths, staged=True), "staged files")
    if cmd == "msg":
        with open(rest[0], encoding="utf-8", errors="replace") as f:
            return report(check_message(f.read()), "commit message")
    if cmd == "commits":
        shas = commit_range(rest[0], rest[1] if len(rest) > 1 else "HEAD")
        return report(check_commits(shas), "commits")
    if cmd == "repo":
        return report(check_repo(), "repo")
    if cmd == "pre-push":
        errors = []
        for line in sys.stdin.read().splitlines():
            parts = line.split()
            if len(parts) != 4 or re.fullmatch(r"0+", parts[1]):
                continue
            shas = commit_range(parts[3], parts[1])
            errors += check_commits(shas) + check_files(changed_files(shas))
        return report(errors + check_repo(), "pre-push")
    if cmd == "ci":
        base = os.environ.get("BASE", "")
        head = os.environ.get("HEAD_SHA", "HEAD")
        shas = commit_range(base, head) if base and not re.fullmatch(r"0*", base) else [head]
        errors = check_files(tracked()) + check_commits(shas) + check_repo(siblings=False)
        return report(errors, "conventions")
    if cmd == "all":
        return report(check_files(tracked(untracked=True)) + check_repo(), "conventions")
    if cmd == "claude-post-edit":
        return claude_post_edit()
    if cmd == "claude-pre-bash":
        return claude_pre_bash()
    if cmd == "install":
        return install()
    sys.stderr.write("usage: conventions-check.py [all|files [PATH...]|staged|msg FILE|commits BASE [HEAD]|repo|pre-push|ci|install|claude-post-edit|claude-pre-bash]\n")
    return 64


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
