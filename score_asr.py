"""Shared, explicit text normalization and corpus ASR error-rate scoring."""
import unicodedata

NORMALIZATION = "Unicode NFKC, casefold, replace Unicode punctuation categories P* with spaces, collapse whitespace; CER additionally removes whitespace. No spelling or lexical substitutions."


def normalize(text):
    text = unicodedata.normalize("NFKC", text).casefold()
    return " ".join("".join(" " if unicodedata.category(c).startswith("P") else c for c in text).split())


def edit_distance(reference, hypothesis):
    previous = list(range(len(hypothesis) + 1))
    for i, expected in enumerate(reference, 1):
        current = [i]
        for j, actual in enumerate(hypothesis, 1):
            current.append(min(current[-1] + 1, previous[j] + 1,
                               previous[j - 1] + (expected != actual)))
        previous = current
    return previous[-1]


def score(reference, hypothesis):
    ref, hyp = normalize(reference), normalize(hypothesis)
    word_errors = edit_distance(ref.split(), hyp.split())
    ref_chars, hyp_chars = ref.replace(" ", ""), hyp.replace(" ", "")
    char_errors = edit_distance(ref_chars, hyp_chars)
    return {"reference_normalized": ref, "hypothesis_normalized": hyp,
            "word_errors": word_errors, "reference_words": len(ref.split()),
            "character_errors": char_errors, "reference_characters": len(ref_chars),
            "wer": word_errors / len(ref.split()) if ref.split() else None,
            "cer": char_errors / len(ref_chars) if ref_chars else None}


def aggregate(rows):
    totals = {k: sum(r[k] for r in rows) for k in
              ("word_errors", "reference_words", "character_errors", "reference_characters")}
    totals["wer"] = totals["word_errors"] / totals["reference_words"]
    totals["cer"] = totals["character_errors"] / totals["reference_characters"]
    return totals
