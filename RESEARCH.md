# Research history

This chronology reconstructs selected experiments from dated reports. The dates describe the work, not the creation of Git commits.

## November 2026 · Can a smaller model keep the words?

The first mobile experiments paired multilingual Whisper Small with a frozen DSFSI Setswana teacher. Human transcripts supplied the target words. Teacher predictions provided an additional training signal. Moving from one hour and five speakers to five hours and 50 recorder IDs reduced native Q8 word error rate from 50.11% to 29.51% on the historical comparison. Both the amount and diversity of speech changed.

The Setswana e3 model used 50.15 hours over three epochs. A separate dual-teacher experiment started from stock Small, repeated 7.29 unique hours of English and completed 9,930 updates. No evaluated checkpoint passed both the Setswana improvement and English retention criteria.

The later [Joint experiment](cards/joint-50h.md) continued an existing Small model with full fine-tuning and low-rank adapters. It became the bilingual development comparison. The local meeting corpus had no independent sessions for a general accuracy claim.

## Late November · Can captions keep up?

Compact used HuBERT features and CTC decoding. A controlled depth trial compared one pass, shared repeated layers and distinct upper layers. Extra depth helped with greedy decoding. Under the deployed decoder and longer phrases, the existing Compact model retained the advantage. [See both comparisons](EVALUATION.md#compact-depth).

TswanaFlow explored a shared FastConformer encoder with CTC and RNN-T heads. At 80 ms right context, continuation reduced development WER from 35.73% to 32.58% at step 20,500. The final checkpoint reached 31.36% but introduced more unsupported numbers. We kept step 20,500 for research on names and numbers.

## 4–8 December · Which experiments justified more training?

The five-hour Zipformer pilot saved 293 edits across 744 Setswana recordings compared with FastConformer. Its 1.10 percentage point gain missed the planned two-point threshold. English transcription and caption quality also missed their minimums, so the larger run was deferred.

### Synthetic speech

An OmniVoice experiment accepted 272 of 312 synthetic clips. Two branches continued Joint for 359 updates each. One replaced about 5% of human audio by duration with synthetic speech. Its Setswana development WER was slightly lower than the human-only branch (10.84% versus 10.92%), while meeting English was slightly worse (25.57% versus 25.34%). Neither branch improved exact matches on the 31 clips containing numbers. There was no clear reason to replace Joint.

## 12–14 December · Where do words disappear?

The [Galaxy S26 Ultra work](cards/s26-npu.md) moved DSFSI’s existing Setswana Whisper Large v3 Turbo encoder and decoder onto Qualcomm’s neural processor. The deployed pair uses enc38 and dec38. Swift supplies speech detection, cached decoding, word alignment and caption boundaries. The [device results](EVALUATION.md#phone-replay) distinguish changes to the caption processor from changes to model weights.

Reviewing a single verified Botswana address exposed two different failures. Compact substituted more words. Joint inserted more words, sometimes through repetition. The [live replay](EVALUATION.md#phone-replay) shows why a single error rate hides the difference.

In a separate short-phrase investigation, the caption processor discarded correctly decoded opening words on 15 of 48 archived recordings. The 2.0.20 and 2.0.21 paced runs produced the same primary words and token boundaries across 31 windows. The app changed which words reached the screen. Version 2.0.22 retained the transcription changes and removed phrase-specific translation overrides.

The next comparison should freeze audio and phrase boundaries, capture raw recognition and visible captions separately, then measure correction time with bilingual reviewers on previously unseen meetings.
