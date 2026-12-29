#!/usr/bin/env python3
"""Checks what ships beside the DLL: the manifest, settings page, actions and prompt, and that they fit the C++ that
reads them. SkyrimNet's own content-validate.exe is the final word; run it on the folder on Windows.

    python3 tools/check_content.py        exit code 1 when anything is wrong
"""
import json
import re
import sys
from pathlib import Path

import jinja2
import yaml

ROOT = Path(__file__).resolve().parent.parent
NAME, MAIN, DECORATOR = "ImmersiveNudity", "plugin/ImmersiveNudity.cpp", "immersivenudity"
TYPES = {"bool": bool, "int": int, "float": (int, float), "select": str, "string": str, "hotkey": int}
CATEGORIES = {"combat", "follower", "movement", "items", "economy", "magic", "expression", "relationships", "intimacy", "world"}
OPERATORS = {"==", "!=", ">", "<", ">=", "<="}
problems = []


def wrong(where, what):
    problems.append(f"{where}: {what}")


def read_by_code(source):
    """key -> (kind, default, lowest, highest) of every setting the C++ reads."""
    found = {}
    for key, value in re.findall(r'sn::Switch\(kPlugin, "(\w+)", (true|false)\)', source):
        found[key] = ("bool", value == "true", None, None)
    for key, *numbers in re.findall(r'sn::Number\(kPlugin, "(\w+)", (\d+), (\d+), (\d+)\)', source):
        found[key] = ("int", *map(int, numbers))
    for key, value in re.findall(r'sn::Setting\(kPlugin, "(\w+)", "([^"]*)"\)', source):
        found[key] = ("select", value, None, None)
    # Touching You's own settings: one table for the DLL, compared with the page line by line
    for section, key, kind, value, low, high, _ in own_settings():
        value = {"Switch": value == "true", "Text": value, "Choice": value}.get(kind) if kind in ("Switch", "Text", "Choice") else float(value)
        limits = (float(low), float(high)) if kind in ("Whole", "Number") else (None, None)
        kinds = {"Switch": "bool", "Whole": "int", "Number": "float", "Text": "string", "Key": "hotkey", "Choice": "select"}
        found[f"{section}_{key}"] = (kinds[kind], value, *limits)
    return found


def own_settings():
    table = ROOT / "core/IniSettings.cpp"
    if not table.exists():
        return []
    return re.findall(r'^    \{"(\w+)", "(\w+)", Kind::(\w+), "([^"]*)", ([-\d.]+), ([-\d.]+), "([^"]*)"\},$', table.read_text("utf-8"), re.M)


def check_settings(folder, name, source):
    files = list((folder / "settings").glob("*.yaml"))
    if [f.name for f in files] != [name + ".yaml"]:
        return wrong(folder, "settings/ must hold the one page " + name + ".yaml")
    page = yaml.safe_load(files[0].read_text("utf-8"))
    if page["plugin"]["name"] != name:
        wrong(files[0].name, "plugin.name isn't the name the DLL asks for")
    code, shown = read_by_code(source), {}
    shown_twice, labels = set(), set()
    choices = {f"{section}_{key}": [c.rpartition("=")[0] for c in listed.split("|")] for section, key, kind, *_, listed in own_settings() if kind == "Choice"}
    for field in page["schema"]["fields"]:
        key, kind, default = field["path"], field["type"], field["defaultValue"]
        shown[key] = field
        if not field.get("description") or not field.get("name"):
            wrong(key, "no name or description")
        if kind not in TYPES or not isinstance(default, TYPES[kind]) or (kind == "int" and isinstance(default, bool)):
            wrong(key, f"the default {default!r} is no {kind}")
        if key in shown_twice:
            wrong(key, "twice on the page")
        shown_twice.add(key)
        if (field["category"], field["name"]) in labels:
            wrong(key, "another field of its category has the same name")
        labels.add((field["category"], field["name"]))
        if kind in ("int", "float") and not field["min"] <= default <= field["max"]:
            wrong(key, "the default is out of its limits")
        if kind == "select" and default not in field["options"]:
            wrong(key, "the default isn't one of the options")
        if key not in code:
            wrong(key, "on the page, but the DLL never reads it")
        elif code[key] != (kind, default, field.get("min"), field.get("max")):
            wrong(key, f"the page says {(kind, default, field.get('min'), field.get('max'))}, the DLL {code[key]}")
        # an option the DLL compares with must be spelled the same on both sides
        if key in choices and choices[key] != field["options"]:
            wrong(key, "the options aren't the DLL's")
        for option in field.get("options", []) if key not in choices else []:
            if option != default and f'"{option}"' not in source and f'"{option}"' not in GAME:
                wrong(key, f"the DLL doesn't know the option {option!r}")
    for key in code.keys() - shown.keys():
        wrong(key, "read by the DLL, but not on the page")


def check_actions(folder, source, manifest):
    handlers = set(re.findall(r'\{"(\w+\.\w+)", "\w+", |constexpr const char\* \w+ = "(\w+\.[A-Z]\w+)"', source))
    handlers = {a or b for a, b in handlers}
    used = set()
    for path in sorted((folder / "actions").glob("*.yaml")):
        action = yaml.safe_load(path.read_text("utf-8"))
        name = path.name
        if action["name"] != path.stem or action["version"] != 2:
            wrong(name, "the name must be the file's, and the version 2")
        if not 1 <= len(action["label"].split()) <= 4 or action["label"] != action["label"].lower():
            wrong(name, "the label must be one to four lower-case words")
        if not 0 < len(action["summary"]) <= 160 or not action.get("description"):
            wrong(name, "the summary must have 1 to 160 characters, and a description must follow")
        if action["category"] not in CATEGORIES or action.get("risk", "normal") not in {"normal", "medium", "high"}:
            wrong(name, "unknown category or risk")
        if "questEditorId" in action or action.get("nativeHandler") not in handlers:
            wrong(name, "nativeHandler must be one the DLL registers, and the only target")
        used.add(action.get("nativeHandler"))
        for rule in action.get("eligibilityRules", []):
            for condition in rule["conditions"]:
                if condition["comparisonOperator"] not in OPERATORS or "decoratorName" not in condition:
                    wrong(name, "a condition lacks its decorator or operator")
    if handlers != used:
        wrong(folder.name, f"handlers without an action: {sorted(handlers - used)}")
    if used and manifest.get("action_contract_version") != 2:
        wrong(folder.name, "actions need action_contract_version 2")


def render(text, decorator, says, grown, context):
    """Close enough to Inja for these prompts, which use only what the two engines share and four functions."""
    engine = jinja2.Environment(undefined=jinja2.StrictUndefined, trim_blocks=True, lstrip_blocks=True)
    functions = {
        "isString": lambda v: isinstance(v, str), "length": len, "exists": lambda n: n in context,
        "existsIn": lambda o, k: k in o, decorator + "_now": lambda uuid: says.get(uuid, ""), decorator + "_grown": lambda uuid: "yes" if uuid in grown else "",
    }
    return engine.from_string(text).render(**functions, **context)


def check_prompts(folder, decorator, source):
    for name in ("_now", "_grown"):
        if f'sn::Decorator("{decorator}{name}"' not in source:
            wrong(folder.name, f"the DLL doesn't register {decorator}{name}")
    files = list((folder / "prompts").rglob("*.prompt"))
    if len(files) != 1:
        return wrong(folder.name, "one prompt expected")
    path, text = files[0], files[0].read_text("utf-8")
    code = re.sub(r'"[^"]*"', '""', re.sub(r"\{#.*?#\}", "", text, flags=re.S))
    if "'" in code or re.search(r"\[\d", code) or " is defined" in code:
        wrong(path.name, "syntax SkyrimNet's Inja doesn't take: single quotes, an index in brackets or 'is defined'")
    calls = set(re.findall(r"\b(\w+)\(", code)) - {"isString", "length", "exists", "existsIn", decorator + "_now", decorator + "_grown"}
    if calls:
        wrong(path.name, f"unknown calls {sorted(calls)}")
    says, line = {7: "a line", 20: "a line"}, "a line"
    npc = {"UUID": 7}
    for title, context, want in (
        ("full", {"render_mode": "full", "actorUUID": 7, "npc": npc, "responseTarget": {}}, 1),
        ("thoughts, no npc", {"render_mode": "thoughts", "actorUUID": 7, "responseTarget": {}}, 1),
        ("nothing going on", {"render_mode": "full", "actorUUID": 8, "npc": npc, "responseTarget": {}}, 0),
        ("another mode", {"render_mode": "short_inline", "actorUUID": 7, "npc": npc, "responseTarget": {}}, 0),
        ("described to a child", {"render_mode": "dialogue_target", "actorUUID": 20, "npc": {"UUID": 9}, "responseTarget": {"UUID": 20}}, 0),
        ("described to nobody known", {"render_mode": "dialogue_target", "actorUUID": 20, "responseTarget": {"UUID": 20}}, 0),
        ("a partner who shares the moment", {"render_mode": "dialogue_target", "actorUUID": 20, "npc": npc, "responseTarget": {"UUID": 20}}, 0),
        ("a partner of someone else", {"render_mode": "dialogue_target", "actorUUID": 20, "npc": {"UUID": 8}, "responseTarget": {"UUID": 20}}, 1),
        ("a warm-up render of oneself", {"render_mode": "dialogue_target", "actorUUID": 7, "npc": npc, "responseTarget": {}}, 0),
    ):
        try:
            got = render(text, decorator, says, {7, 8, 20}, context)
        except jinja2.TemplateError as error:
            wrong(path.name, f"{title}: {error}")
            continue
        if got.count(line) != want or (want == 0 and got.strip()):
            wrong(path.name, f"{title}: rendered {got!r}")


GAME = (ROOT / "plugin/Game.cpp").read_text("utf-8")
version = re.search(r"project\(\w+ VERSION ([\d.]+)", (ROOT / "CMakeLists.txt").read_text("utf-8")).group(1)
(folder,) = (ROOT / "data/SKSE/Plugins/SkyrimNet/external").iterdir()
source = (ROOT / MAIN).read_text("utf-8")
manifest = json.loads((folder / "manifest.json").read_text("utf-8"))
if manifest["id"] != folder.name or manifest["type"] != "bundle" or manifest["version"] != version:
    wrong(folder.name, "the manifest's id, type or version is off")
page = yaml.safe_load((folder / "settings" / (NAME + ".yaml")).read_text("utf-8"))
if page["plugin"]["version"] != version:
    wrong(folder.name, "the settings page's version is off")
check_settings(folder, NAME, source)
check_actions(folder, source, manifest)
check_prompts(folder, DECORATOR, source)

for problem in problems:
    print("::error::" + problem)
print("the content is wrong" if problems else "the content fits")
sys.exit(bool(problems))
