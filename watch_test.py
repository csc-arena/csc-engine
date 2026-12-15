import unittest

from watch import snapshot


class SnapshotTest(unittest.TestCase):
    def test_live_frame_and_search(self):
        frame = "1 82 Engine\n0 ABDEGKO\n26 DEITY\n" + ("." * 15 + "\n") * 15
        gcg = (
            "#note Quackle search turn=1 phase=midgame wall_ms=300 simulations=132\n"
            ">Quackle: AACDEIO 8D CODEIA +26 26\n"
            ">Engine: ABDEGKO 9D DOG +15 15\n"
        )
        state = snapshot(frame, gcg)
        self.assertEqual(state["bag"], 82)
        self.assertEqual(len(state["board"]), 15)
        self.assertEqual(state["players"][0]["rack"], "ABDEGKO")
        self.assertEqual(len(state["moves"]), 1)
        self.assertEqual(state["moves"][0]["play"], "8D CODEIA")
        self.assertEqual(state["moves"][0]["search"]["simulations"], "132")

    def test_empty_rack_and_endgame_adjustments(self):
        state = snapshot("1 0 Final\n436 T\n440 \n", ">Quackle: AB 8H AB +4 438\n>Quackle: (T) +2 440\n")
        self.assertEqual(state["active"], "Final")
        self.assertEqual(state["players"][1]["rack"], "")
        self.assertEqual(state["players"][1]["score"], 440)
        self.assertEqual(len(state["moves"]), 1)
