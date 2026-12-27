"""Validated UE-only extensions to the battle tables. Sizes are in building cells."""
from pathlib import Path
import json
import re
from openpyxl import load_workbook

EXCEL = Path(__file__).resolve().parents[4] / "excel"


def skill_ranges(folder, target_radius):
    """Read the UE columns by name. Parameter references use this row, never tooltip text."""
    book = load_workbook(folder / "skill.xlsx", read_only=True, data_only=True)
    result = {}
    try:
        rows = book["skill"].values
        keys = next(rows)
        for key in ("skillid", "施法距离", "范围中心", "范围形状", "作用半径"):
            if keys.count(key) != 1:
                raise ValueError(f"skill.xlsx 缺少或重复列 {key}")
        for number, values in enumerate(rows, 2):
            row = dict(zip(keys, values))
            skill = row["skillid"]
            if skill is None:
                continue
            tag = f"skill.xlsx 第{number}行 {skill}"
            if skill in result:
                raise ValueError(f"{tag} 技能编号重复")
            cast, center, shape, size = (row[k] for k in ("施法距离", "范围中心", "范围形状", "作用半径"))

            def resolve(value, field, symbols):
                if value in symbols:
                    return value
                if isinstance(value, str) and re.fullmatch("参数[1-6]", value):
                    value = row[value]
                if type(value) not in (int, float) or not 0 <= value <= 64:
                    raise ValueError(f"{tag} {field}无效，请填写格数或有效参数引用")
                return value

            if cast == "被动":
                if any(v is not None for v in (center, shape, size)) or row["是否可主动释放"] == 1:
                    raise ValueError(f"{tag} 有主动释放或范围的技能不能填被动")
                result[skill] = None
                continue
            cast = resolve(cast, "施法距离", ("自身", "全场", "普攻", "塔射程", "整排"))
            if center not in ("自身", "目标") or shape not in (
                    "圆形", "脚点圆", "方形", "邻格", "单体", "自身", "直线", "射线", "全场"):
                raise ValueError(f"{tag} 范围中心或形状无效")
            if shape in ("圆形", "脚点圆", "方形", "邻格"):
                size = resolve(target_radius if size == "基础" else cast if size == "施法距离" else size,
                               "作用半径", ("塔射程",))
                if size != "塔射程" and ((shape in ("方形", "邻格") and int(size) != size) or
                                        (shape != "方形" and not size)):
                    raise ValueError(f"{tag} 方形按整格计算，圆形和邻格半径须大于零")
            elif size is not None:
                raise ValueError(f"{tag} {shape}不能填写作用半径")
            result[skill] = dict(cast=cast, center=center, shape=shape, radius=size)
    finally:
        book.close()
    return result


def ghost_ship_levels(folder):
    book = load_workbook(folder / "skill.xlsx", read_only=True, data_only=True)
    if "幽灵船" not in book.sheetnames:
        book.close()
        return []
    sheet = book["幽灵船"]
    rows = sheet.iter_rows(max_row=6, max_col=9, values_only=True)
    fields = ("等级", "升至下一级经验", "生命", "攻击", "防御", "攻速", "暴击率", "继承攻击百分比", "继承攻速百分比")
    if tuple(next(rows)) != fields:
        raise ValueError("skill.xlsx 幽灵船的属性表头应为 " + "、".join(fields))
    result = []
    for level, row in enumerate(rows, 1):
        if not all(type(x) in (float, int) and 0 <= x <= 100000 for x in row):
            raise ValueError(f"幽灵船 {level} 级必须填写非负数值")
        number, xp, hp, attack, armor, rate, crit, power_share, speed_share = row
        if (number != level or int(xp) != xp or (xp == 0) != (level == 5) or
                hp <= 0 or not 0 < rate <= 20 or crit > 100 or speed_share > 100 or power_share > 1000):
            raise ValueError(f"幽灵船 {level} 级的经验、生命、攻速、暴击或继承系数无效")
        result.append(dict(xp=xp, hp=hp, atk=attack, armor=armor, rate=rate, crit=crit,
                           powerShare=power_share, speedShare=speed_share))
    book.close()
    return result


def read_config(folder=EXCEL):
    sizes = {}
    book = load_workbook(folder / "faction.xlsx", read_only=True, data_only=True)
    rows = book["career"].values
    header = next(rows)
    columns = [header.index(key) for key in ("碰撞半径", "进阶碰撞半径")]
    for row in rows:
        if row[0] is None:
            continue
        key = str(row[0])
        radii = [row[i] for i in columns]
        if key in sizes or any(type(v) not in (float, int) or not 0.05 <= v <= 0.45 for v in radii):
            raise ValueError(f"faction.xlsx {key} 碰撞半径必须在 0.05 至 0.45 格之间，兵种 ID 不能重复")
        sizes[key] = radii
    book.close()
    book = load_workbook(folder / "playrule.xlsx", read_only=True, data_only=True)
    radius = dict((r[0],r[1]) for r in book["玩法说明"].values)["目标格基础半径"]
    book.close()
    if type(radius) not in (float, int) or not 0 < radius <= 5:
        raise ValueError("playrule.xlsx 目标格基础半径必须大于 0 且不超过 5 格")
    return {"radii": sizes, "targetRadius": radius, "shipLevels": ghost_ship_levels(folder),
            "skillRanges": skill_ranges(folder, radius)}


if __name__ == "__main__":
    print(json.dumps(read_config()))
