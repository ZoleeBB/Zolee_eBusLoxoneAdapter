"""Generate the Hungarian Loxone device template and both register tables."""
import argparse
import html
from pathlib import Path
import re
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
TEMPLATE = "MB_Zolee_WOLF_FGB28.xml"


def catalog():
    source = (ROOT / "firmware/boiler.cpp").read_text()
    points = re.findall(r'\{\{"[^"]+","([^"]+)",\s*"([^"]*)",(true|false)\},\w+,(\d+),([\w:]+)\}', source)
    if len(points) != 30:
        raise ValueError("Review address allocation before changing the boiler catalog")
    rows = []
    for address, (name, unit, _, scale, kind) in enumerate(points):
        rows.append((address, name, unit, "S16" if kind == "S" else "U16",
                     1 if kind == "Kind::Bit" else int(scale), False))
    for address, name, unit, kind in [
        (30, "Adapter üzemideje", "perc", "U32"),
        (32, "eBUS-kapcsolat aktív", "", "U16"),
        (33, "Érvényes kazánadatok (0–15)", "", "U16"),
        (34, "Érvényes kazánadatok (16–29)", "", "U16"),
        (35, "Legutóbbi kazánparancs eredménye", "", "U16"),
    ]:
        rows.append((address, name, unit, kind, 1, False))
    for i, name in enumerate(["Előremenő célérték", "HMV-tároló célérték", "Kazánprogram",
                              "Kazán bekapcsolása téli üzemre", "Kijelző aktív"]):
        rows.append((1000+i, name, "°C" if i < 2 else "", "U16", 1, True))
    return rows


def files():
    root = ET.Element("Modbus", Title="Zolee eBUS – WOLF FGB-28", Comment="", Channel="1")
    ET.SubElement(root, "Info", templateType="7", minVersion="15000227")
    header = ["I/O-kezdőcím (0-alapú)", "Magyar név", "Funkció", "Típus", "Nyers osztó", "Egység"]
    table = [header]
    for addr, name, unit, kind, scale, rw in catalog():
        table.append([str(addr), name, "03 / 06" if rw else "04",
                      kind, str(scale), unit or "—"])
        for fc in ([3, 6] if rw else [4]):
            decimals = {1: "", 10: ".1", 100: ".2"}[scale]
            cmd = ET.SubElement(root, "ModbusCmd", Title=name + ({3: " – visszaolvasás", 6: " – vezérlés"}.get(fc, "")),
                                Comment="", ModbusAddress=str(addr), ModbusCmd=str(fc),
                                ModbusDataType={"S16": "33", "U16": "32", "U32": "98"}[kind],
                                Unit=(f"<v{decimals}> " + unit).rstrip(), Analog="true",
                                Sensor="false" if fc == 6 else "true",
                                SourceValHigh=str(scale if scale > 1 else 100),
                                DestValHigh=str(1 if scale > 1 else 100))
            if fc == 6:
                cmd.set("RepeatRate", "0")
            else:
                cmd.set("ModbusPollingCycle", "10")
    ET.indent(root, space="  ")
    notes = [
        "TCP-port 502, eszközcím (Unit ID) 1. FC04 olvassa a 0–35-ös bemeneti regisztereket. "
        "Az 1000–1004-es holding regisztereket FC03 olvassa, FC06 egyenként írja.",
        "A Loxone Config I/O-cím mezőjébe a táblázat kezdőcímét írd. Az Adapter üzemideje egyetlen érzékelő: "
        "kezdőcím 30, FC04, előjel nélküli 32 bites egész (U32), perc. A 30-as cím a magas, a 31-es az alacsony szó. "
        "A sablon mindkettőt egy értékként olvassa. Az üzemidő a Stick újraindításakor nulláról indul.",
        "U16 = előjel nélküli, S16 = előjeles 16 bites egész. A fizikai értéket a nyers érték és az osztó hányadosa adja. "
        "Az 5-ös címen például 425 jelentése 42,5 °C. A magyar sablon elvégzi az átváltást.",
        "A 0–29-es címeken a hiányzó vagy lejárt minta nyers értéke 0x8000. Az érvényességet a 33-as szó "
        "0–15. bitje (0–15. cím), illetve a 34-es szó 0–13. bitje (16–29. cím) jelzi. Az 1-es bitérték érvényes mintát jelent.",
        "A 35-ös regiszter a kazánparancs eredménye. 0 = még nincs parancs, 1 = folyamatban, "
        "2 = kazánról megerősítve, 3 = sikertelen vagy megszakadt. Az FC06 nyugtája a kérés átvételét jelzi.",
        "Az 1000 és 1001 egész °C-ot vár. Az 1002 programkódjai: 1 = készenlét, 3 = tél, 5 = nyár. "
        "Az 1003 ugyanazt a programot kapcsolja: 0 = készenlét, 1 = tél. Az 1004 írásához engedélyezd "
        "a kijelző távoli vezérlését a webfelületen (0 = alszik, 1 = aktív). Visszaolvasáskor a kért állapotot látod.",
    ]
    markdown = ["# Modbus TCP-regisztertábla", "", "[Beállítás és hibakeresés](../README.md#modbus-tcp-és-loxone-config) · "
                "[Magyar Loxone-sablon](../templates/MB_Zolee_WOLF_FGB28.xml)", ""]
    for note in notes:
        markdown.extend([note, ""])
    for i, row in enumerate(table):
        markdown.append("| " + " | ".join(row) + " |")
        if not i:
            markdown.append("|" + "---|" * len(header))
    markup = ['R"TABLE('] + [f"<p>{html.escape(note)}</p>" for note in notes]
    markup.append('<div style="overflow-x:auto"><table>')
    for i, row in enumerate(table):
        tag = "td" if i else "th"
        markup.append("<tr>" + "".join(f"<{tag}>{html.escape(v)}</{tag}>" for v in row) + "</tr>")
    markup.append('</table></div>)TABLE"')
    return {f"templates/{TEMPLATE}": '\ufeff<?xml version="1.0" encoding="utf-8"?>\n' + ET.tostring(root, encoding="unicode"),
            "docs/modbus.md": "\n".join(markdown), "firmware/modbus_table.inc": "\n".join(markup)}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    for path, content in files().items():
        target = ROOT / path
        if args.check:
            if target.read_text(encoding="utf-8") != content + "\n":
                raise SystemExit(f"Regenerate {path}")
        else:
            target.write_text(content + "\n", encoding="utf-8")
