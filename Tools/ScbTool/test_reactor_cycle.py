"""Check the late-game reactor cycle in the shipped Hard skirmish scripts."""
import sys
import unittest
from pathlib import Path

import scbtool

PLAYERS = ("SkirmishChina", "SkirmishChinaTankGeneral", "SkirmishChinaNukeGeneral", "SkirmishChinaInfantryGeneral")
DATA = Path(__file__).resolve().parents[2] / "GeneralsMD/Code/Data/Scripts"


def references(script, operation, kind):
    calls = []
    for chunk in script.children:
        if chunk.name == "OrCondition":
            calls.extend(chunk.children)
        elif chunk.name == "ScriptAction":
            calls.append(chunk)
    return [p[3] for call in calls if call.fields[1] == operation
            for p in call.fields[2] if scbtool.PARAMETER_TYPE_NAMES[p[0]] == kind]


class ReactorCycleTest(unittest.TestCase):
    def test_orders_reach_the_opposite_side(self):
        for path in self.files:
            _, chunks = scbtool.load(path)
            players = next(c.fields[1] for c in chunks if c.name == "ScriptsPlayers")
            lists = next(c.children for c in chunks if c.name == "PlayerScriptsList")
            by_player = {name: sl for (name, _), sl in zip(players, lists)}
            for player in PLAYERS:
                scripts = {s.fields[0]: s for group, s in scbtool.walk_scripts(by_player[player].children)
                           if group == "China Base Building - Hard"}
                for side, other in (("Front", "Flank"), ("Flank", "Front")):
                    with self.subTest(file=path.name, player=player, side=side):
                        relay = scripts[f"China Enable Additional Power Plant Construction {side} - H"]
                        next_relay = scripts[f"China Enable Additional Power Plant Construction {other} - H"]
                        order_name, = references(relay, "ENABLE_SCRIPT", "SCRIPT")
                        order = scripts[order_name]
                        self.assertTrue(references(order, f"SKIRMISH_BUILD_STRUCTURE_{side.upper()}", "OBJECT_TYPE"))
                        counted = references(order, "PLAYER_HAS_OBJECT_COMPARISON", "OBJECT_TYPE")
                        self.assertEqual(counted, ["Power", "Power"])
                        self.assertEqual(references(order, "ENABLE_SCRIPT", "SCRIPT"), [next_relay.fields[0]])
                        self.assertEqual(references(order, "SET_MILLISECOND_TIMER", "COUNTER"), ["China Build Power Plant"])
                        self.assertEqual(references(next_relay, "TIMER_EXPIRED", "COUNTER"), ["China Build Power Plant"])

    files = [DATA / "SkirmishScripts.scb"]
    if (DATA / "SkirmishScriptsEnhanced.scb").is_file():
        files.append(DATA / "SkirmishScriptsEnhanced.scb")


if __name__ == "__main__":
    if sys.argv[1:]:
        ReactorCycleTest.files = list(map(Path, sys.argv[1:]))
    unittest.main(argv=sys.argv[:1])
