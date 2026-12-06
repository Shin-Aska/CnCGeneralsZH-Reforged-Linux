"""Repair Hard China's alternating front and flank reactor orders in a skirmish script file.

The four Chinese sides start the USA timer and enable the USA flank script after a front order.
Vanilla China also counts USA power plants in both alternatives of the front order's condition.
Its flank order and the generals' front orders already count the shared Power object type list.

Run this as the last step when generating the Classic or enhanced scripts from the retail file.
Usage: reactor_cycle.py <in.scb> <out.scb>
"""
import sys

import scbtool

FRONT_RUNGS = {
    "SkirmishChina": 6,
    "SkirmishChinaTankGeneral": 7,
    "SkirmishChinaNukeGeneral": 8,
    "SkirmishChinaInfantryGeneral": 7,
}
SCRIPT, COUNTER, OBJECT_TYPE = 2, 4, 15


def retarget(calls, operation, kind, old, new, count=1):
    parameters = [p for call in calls if call.fields[1] == operation
                  for p in call.fields[2] if p[0] == kind]
    if [p[3] for p in parameters] != [old] * count:
        raise ValueError(f"expected {count} {operation} references to {old!r}")
    for parameter in parameters:
        parameter[3] = new


def main(source, target):
    table, chunks = scbtool.load(source)
    players = next(c.fields[1] for c in chunks if c.name == "ScriptsPlayers")
    lists = next(c.children for c in chunks if c.name == "PlayerScriptsList")
    by_player = {name: script_list for (name, _), script_list in zip(players, lists)}
    for player, rung in FRONT_RUNGS.items():
        name = f"China {rung}+ Power Plants Front - H"
        matches = [s for group, s in scbtool.walk_scripts(by_player[player].children)
                   if group == "China Base Building - Hard" and s.fields[0] == name]
        if len(matches) != 1:
            raise ValueError(f"expected one {name!r} in {player}, found {len(matches)}")
        script = matches[0]
        actions = [c for c in script.children if c.name == "ScriptAction"]
        retarget(actions, "SET_MILLISECOND_TIMER", COUNTER, "USA Build Power Plant", "China Build Power Plant")
        retarget(actions, "ENABLE_SCRIPT", SCRIPT, "USA Enable Additional Power Plant Construction Flank - H",
                 "China Enable Additional Power Plant Construction Flank - H")
        if player == "SkirmishChina":
            conditions = [c for group in script.children if group.name == "OrCondition" for c in group.children]
            retarget(conditions, "PLAYER_HAS_OBJECT_COMPARISON", OBJECT_TYPE, "AmericaPowerPlant", "Power", 2)
    scbtool.save(target, table, chunks)


if __name__ == "__main__":
    main(*sys.argv[1:])
