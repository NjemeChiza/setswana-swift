import unittest
from score_asr import aggregate, score


class ScoringTests(unittest.TestCase):
    def test_case_and_punctuation(self):
        self.assertEqual(score("Dumela, mma!", "dumela mma")["wer"], 0)

    def test_deletion(self):
        self.assertEqual(score("Dumela, mma!", "dumela")["wer"], 0.5)

    def test_corpus_weighting(self):
        rows = [score("a b c", "a b c"), score("d", "e")]
        self.assertEqual(aggregate(rows)["wer"], 0.25)

    def test_phone_rates(self):
        for counts, expected in [((258, 53, 84), 28.66),
                                 ((207, 51, 138), 28.74),
                                 ((162, 76, 48), 20.75)]:
            self.assertEqual(round(100 * sum(counts) / 1378, 2), expected)
