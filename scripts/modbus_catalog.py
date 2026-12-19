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
    header = ["Cím (0-alapú)", "Magyar név", "Funkció", "Típus", "Nyers osztó", "Egység"]
    table = [header]
    for addr, name, unit, kind, scale, rw in catalog():
        table.append([str(addr) if kind != "U32" else "30–31", name, "03 / 06" if rw else "04",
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
    markdown = ["# Modbus TCP-regisztertábla", "", "TCP 502 · Unit ID 1 · 0-alapú címek. A fizikai érték a nyers érték és az osztó hányadosa. U32 esetén a magas szó az első.", ""]
    for i, row in enumerate(table):
        markdown.append("| " + " | ".join(row) + " |")
        if not i:
            markdown.append("|" + "---|" * len(header))
    markup = ['R"TABLE(<div style="overflow-x:auto"><table>']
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
