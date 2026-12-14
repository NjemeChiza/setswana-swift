# Whisper Small 5h · Low-resource Setswana speech recognition

[Model catalogue](../MODELS.md) / [Research history](../RESEARCH.md)

**Question.** How well can a small offline recognizer perform with five hours of labelled Setswana speech from a wider range of speakers?

## Training recipe

The student started from multilingual `openai/whisper-small`. Training used 1,220 clips covering 5.003 hours and 50 recorder IDs. The five-hour pool retained the 226 clips from the one-hour pilot. All student weights were trainable. A frozen DSFSI teacher supplied an additional prediction target alongside the human transcript.

The run used AdamW, a learning rate of 0.00001, an effective batch size of eight and seed 42. Epoch 9 had the lowest development word error rate (28.28% across 213 clips). Epoch 10 reached 28.38%.

## Historical comparison

| Training condition | BF16 GPU WER | Native Q8 Windows WER |
| --- | ---: | ---: |
| One hour, five speakers | 49.26% | 50.11% |
| Five hours, 50 recorder IDs | 29.41% | 29.51% |

Both rows use the same 200 previously examined clips. Use these results for regression testing. The runs differ in speaker coverage, training duration, update count and development selection. The table cannot isolate the effect of adding four hours alone.

The packaged revision is `five-hour-kd`. Its fixed English routing token still requests a Setswana transcript under this training recipe. See the [weight fingerprint](../MODELS.md#export-fingerprints). The [Joint five-hour milestone](joint-50h.md) belongs to a different experiment.
