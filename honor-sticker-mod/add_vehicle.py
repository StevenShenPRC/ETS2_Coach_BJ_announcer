"""Generate vehicle-specific definitions AFTER confirming the accessory locator.

Example: python add_vehicle.py --vehicle maker.model --slot win_dec --out adapter
Only use a slot which actually exists in the target vehicle.
"""
from argparse import ArgumentParser
from pathlib import Path
import json
import re

ROOT = Path(__file__).resolve().parent
REL = "vehicle/truck/upgrade/bj_honor_sticker"


def main():
    p = ArgumentParser(description=__doc__)
    p.add_argument("--vehicle", required=True, help="Exact internal vehicle directory/token")
    p.add_argument("--slot", required=True, help="Existing accessory category/locator")
    p.add_argument("--out", type=Path, default=ROOT/"adapter")
    args = p.parse_args()
    if not re.fullmatch(r"[a-z0-9_]{1,12}(?:\.[a-z0-9_]{1,12})+",args.vehicle):
        p.error("Use the exact dotted internal vehicle name (each token <= 12 chars)")
    if not re.fullmatch(r"[a-z0-9_]{1,12}",args.slot):
        p.error("Invalid internal slot token")
    defs = args.out/"def"/"vehicle"/"truck"/args.vehicle/"accessory"/args.slot
    defs.mkdir(parents=True,exist_ok=True)
    ids = {"worker_pioneer":"bjworker","quality_service":"bjquality"}
    for asset in json.loads((ROOT/"assets.json").read_text(encoding="utf-8")):
        key = asset["key"]
        unit = f'{ids[key]}.{args.vehicle}.{args.slot}'
        content = f'''SiiNunit
{{
accessory_addon_data : {unit}
{{
    name: "{asset['name']}"
    price: 100
    unlock: 0
    exterior_model: "/{REL}/{key}.pmd"
    interior_model: "/{REL}/{key}.pmd"
    look: default
    variant: default
}}
}}
'''
        file = defs/(key+".sii")
        if file.exists():
            raise FileExistsError(f"Refusing to overwrite {file}")
        file.write_text(content,encoding="utf-8")
        print(file)


if __name__ == "__main__":
    main()
