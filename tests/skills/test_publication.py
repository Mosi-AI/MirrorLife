"""Check public skill names and common machine-specific details without logging matches."""
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[2]
SKILLS = ROOT / ".agents" / "skills"
GUIDE = ROOT / "AGENTS.md"

# Keep this a small offline check. Review the actual diff and any media separately.
PATTERNS = {
    "local path": (
        r"(?<![\w/])[a-z]:[\\/]|(?<![\w:/])/(?:home|Users|Volumes|mnt|srv|root|private|opt|var|tmp)/"
        r"|\\\\[\w.-]+\\"
    ),
    "network address": (
        r"(?<![\w.])(?:\d{1,3}\.){3}\d{1,3}(?![\w.])"
        r"|(?<!\w)(?:[a-z0-9.-]+\.(?:local|internal)|localhost)\b"
    ),
    "remote login": r"\b(?:ssh|sftp|scp|rsync)\s+[^.\s]|\b(?:ssh|sftp|file)://|https?://[^/\s]+@",
    "personal address": r"(?<![\w.-])[\w.+-]+@[\w.-]+\b",
    "credential": (
        r"-----BEGIN [A-Z0-9 ]*PRIVATE KEY-----|\b(?:gh[pousr]_|github_pat_|hf_)[a-z0-9_]{20,}"
        r"""|\b(?:api[_-]?key|password|access[_-]?token|client[_-]?secret)\s*[:=]\s*['"]?[^\s'"<>$]{8,}"""
    ),
}


class PublishedSkills(unittest.TestCase):
    def test_names_and_guide(self):
        guide = GUIDE.read_text(encoding="utf-8")
        entries = sorted(SKILLS.glob("*/SKILL.md"))
        self.assertTrue(SKILLS / "mirrorlife" / "SKILL.md" in entries, "Missing MirrorLife entry")
        listed = re.findall(r"\[\$(mirrorlife[\w-]*)\]", guide)
        self.assertTrue(sorted(listed) == sorted(p.parent.name for p in entries), "Check skill list in AGENTS.md")
        for entry in entries:
            name = entry.parent.name
            with self.subTest(skill=name):
                self.assertRegex(name, r"^mirrorlife(?:-[a-z0-9]+)*$")
                header = entry.read_text(encoding="utf-8").split("---", 2)
                self.assertTrue(len(header) == 3 and not header[0].strip(), "Missing front matter")
                self.assertTrue(f"name: {name}" in header[1].splitlines(), "Wrong skill name")
                self.assertTrue(f"[${name}]({entry.relative_to(ROOT).as_posix()})" in guide, "Check AGENTS.md")
                ui = (entry.parent / "agents/openai.yaml").read_text(encoding="utf-8")
                brand = r"""(?m)^\s*display_name:\s*["']?MirrorLife\b"""
                self.assertTrue(re.search(brand, ui), "Wrong display name")
                trigger = rf"(?m)^\s*default_prompt:.*\${re.escape(name)}(?![\w-])"
                self.assertTrue(re.search(trigger, ui), "Check skill in default prompt")

    def test_portable_examples(self):
        issues = []
        formats = {".md", ".yaml", ".yml", ".py", ".json", ".txt", ".ps1", ".sh"}
        for path in [GUIDE, *sorted(SKILLS.rglob("*"))]:
            if not path.is_file() or path.suffix.lower() not in formats:
                continue
            for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
                for kind, pattern in PATTERNS.items():
                    if re.search(pattern, line, re.IGNORECASE | re.ASCII):
                        issues.append((path.relative_to(ROOT).as_posix(), number, kind))
        self.assertFalse(issues, issues)


if __name__ == "__main__":
    unittest.main()
