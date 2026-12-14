# Results and scoring

## Reading the results

| Term | Meaning |
| --- | --- |
| ASR | Automatic speech recognition turns speech into written words. |
| WER / CER | Word or character error rate counts the edits needed to match a reference. Lower is better. |
| Code-switching | A speaker changes language within a conversation or sentence. Separate monolingual scores cannot measure this ability. |
| LoRA | Low-rank adaptation adds small trainable matrices to existing weights. Joint also updates the original weights. |
| Distillation | A student model learns from a teacher model's predictions in addition to the training labels. |
| Q8_0 / BF16 | An 8-bit quantized weight format and a 16-bit floating-point format. Compare exports on the same examples. |
| chrF++ | A translation score based on overlapping character and word sequences. Higher scores indicate closer text matches. |

## Comparison checklist

1. Specify the checkpoint, quantization, decoding settings, language routing and software revision.
2. Match the audio IDs, reference version, word count and normalization. Keep speakers and meetings separate across training and evaluation. Disclose prior exposure.
3. Report Setswana, English and naturally mixed speech separately. Include edits around language changes and errors involving names, numbers and negation.
4. Separate whole-clip decoding, live captions and saved-recording passes. Report device, phrase boundaries, finalization delay and processing time.
5. Score English translation twice, first from verified transcripts and then from ASR. Ask bilingual reviewers to check meaning on both.

## Phone replay

### Large on the Galaxy S26 Ultra NPU

The [S26 model pack](cards/s26-npu.md) ran on SM-S948B with 16 kHz audio. The app replayed a verified Botswana address at its original pace with English translation enabled. Of 85 windows, 84 produced nonempty captions. Counts below score the Setswana transcript.

| Swift build and input | Reference words | Substitutions | Deletions | Insertions | WER |
| --- | ---: | ---: | ---: | ---: | ---: |
| 2.0.20, 525-second address | 1,378 | 105 | 76 | 33 | 15.53% |
| 2.0.21, same address | 1,378 | 104 | 76 | 34 | 15.53% |
| 2.0.20, 48 public recordings | 1,802 | 192 | 109 | 38 | 18.81% |
| 2.0.21, same 48 recordings | 1,802 | 191 | 86 | 43 | 17.76% |

The public recordings used saved-audio timing with translation off. The app changed how it retained words at phrase boundaries. The 303 windows stayed aligned and 17 recordings improved, 30 tied and one regressed. These recordings informed development.

Build 2.0.22 repeated a separate synthetic short-phrase check with 21 edits in 111 words. The full address and 48 recordings were last checked on 2.0.21. Neither the single address nor the synthetic examples establish accuracy in general meetings.

### Compact and Joint

One 525-second Botswana address, a human-verified 1,378-word reference and a Samsung SM-S948B. Both live runs used the same 85 windows. The saved recording used 29 groups, so segmentation also changed.

| Measure | Compact live | Joint live | Joint after recording |
| --- | ---: | ---: | ---: |
| Substitutions | 258 | 207 | 162 |
| Deletions | 53 | 51 | 76 |
| Insertions | 84 | 138 | 48 |
| Total edits | 395 | 396 | 286 |
| Word error rate | 28.66% | 28.74% | 20.75% |
| Recognition work, seconds | 35.65 | 203.61 | 134.22 |
| 95th percentile delay to final transcript | 0.59 s | 3.48 s | Offline |
| 95th percentile delay to English | 1.42 s | 4.11 s | Offline |

Delays start at phrase end. Recognition work sums processing time across the recording. The two measurements answer different questions about live usability. This single address cannot represent interactive meetings.

## Compact depth

First training seed, greedy host decoding and 50 hours of training per language. Lower word error rate is better.

| Panel | One pass | Shared second pass | Six distinct upper layers |
| --- | ---: | ---: | ---: |
| 43 scripted Setswana recordings, 999 words, short windows | 29.83% | 27.43% | 24.02% |
| 48 clean English recordings, 969 words, whole utterances | 38.29% | 33.33% | 26.01% |

With full Setswana phrases and the deployed width-8 decoder, Compact made 170 edits (17.02%) and the deeper model made 180 (18.02%). Windowing and decoding changed together. More seeds and sustained phone measurements are needed.

## Translation

Both systems returned substantive output for all 43 scripted clips under both input conditions. Higher chrF++ indicates closer textual overlap with the English reference.

| Translator | Published Setswana script | Frozen Swift e3 transcript |
| --- | ---: | ---: |
| NLLB-200 Distilled 600M | 40.31 | 35.22 |
| AfriSLM 0.8B Q4 | 34.17 | 31.71 |

Both scores fell when the input came from speech recognition. Bilingual reviewers still need to check meaning, including names, numbers, intent, negation and unsupported additions.

## Try the scorer

Run the following from the repository root with Python 3. No packages or recordings are required.

```sh
python -c "from score_asr import score; print(score('Dumela, mma!', 'dumela')['wer'])"
```

Expected output is `0.5`. One of two reference words is missing. The [scorer](score_asr.py) applies Unicode NFKC normalization, case folding, punctuation replacement and whitespace cleanup. Word error rate divides substitutions, deletions and insertions combined by reference words. For a corpus, sum edits and reference words separately before dividing. A zero denominator has no defined rate.

Run `python -m unittest` to check normalization, edit scoring and the phone table arithmetic. These checks do not rerun the original audio experiments.
