"""Edit hotkeys in the user's INI without redistributing shader lists."""
import configparser
import re

from scripts.profiles import GAMES


def parse(raw):
    try:
        text = raw.decode("utf-8-sig")
        parser = configparser.RawConfigParser()
        parser.read_string(text)
        return text, parser
    except (UnicodeError, configparser.Error) as error:
        raise ValueError(f"Expected a valid UTF-8 INI file: {error}") from error


def set_value(text, section, key, value):
    newline = "\r\n" if "\r\n" in text else "\n"
    pattern = re.compile(r"(^\[" + re.escape(section) + r"\][^\r\n]*\r?\n)(.*?)(?=^\[|\Z)", re.M | re.S | re.I)

    def edit(match):
        body, count = re.subn(r"^" + re.escape(key) + r"\s*=[^\r\n]*", key + "=" + str(value), match[2], flags=re.M | re.I)
        if count > 1:
            raise ValueError(f"Duplicate {key} in [{section}]")
        if not count:
            body = body.rstrip("\r\n") + newline + key + "=" + str(value) + newline
        return match[1] + body

    result, count = pattern.subn(edit, text)
    if count > 1:
        raise ValueError(f"Duplicate [{section}]")
    if not count:
        result = text.rstrip("\r\n") + newline + newline + "[" + section + "]" + newline + key + "=" + str(value) + newline
    return result


def shader_hotkeys(raw, game):
    text, before = parse(raw)
    wanted, found = GAMES[game]["keys"], {}
    for section in before.sections():
        if re.fullmatch(r"GTGroup\d+", section):
            name = before[section].get("name", "").strip().upper()
            if name in wanted:
                if name in found:
                    raise ValueError("Duplicate toggle group: " + name)
                found[name] = section
                text = set_value(text, section, "ToggleKey", wanted[name] << 24)
    if set(found) != set(wanted):
        raise ValueError("ShaderToggler group names differ from the tested profile. Use --keep-hotkeys and set your keys in ReShade.")
    _, after = parse(text.encode("utf-8"))
    expected = {s: dict(before[s]) for s in before.sections()}
    for name, section in found.items():
        expected[section]["togglekey"] = str(wanted[name] << 24)
    if expected != {s: dict(after[s]) for s in after.sections()}:
        raise ValueError("Hotkey edit changed an unrelated setting")
    keys = [after[s]["togglekey"] for s in after.sections() if "togglekey" in after[s]]
    if len(keys) != len(set(keys)):
        raise ValueError("Duplicate hotkey after remapping. Use --keep-hotkeys to preserve your configuration.")
    return text.encode("utf-8")


def reshade_hotkey(raw):
    text, _ = parse(raw)
    text = set_value(text, "INPUT", "KeyOverlay", "119,0,0,0")
    return set_value(text, "OVERLAY", "TutorialProgress", "4").encode("utf-8")
