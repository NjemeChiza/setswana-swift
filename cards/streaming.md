# Streaming Setswana ASR · Compact, TswanaFlow and Zipformer

[Model catalogue](../MODELS.md) / [Research history](../RESEARCH.md)

**Compact HuBERT/CTC** is the live phone baseline. HuBERT extracts speech features. Connectionist temporal classification (CTC) lets the recognizer predict text from successive audio frames without requiring word timestamps during training. Start with the [Android timing comparison](../EVALUATION.md#phone-replay) for latency or the [depth trial](../EVALUATION.md#compact-depth) for architecture choices.

**TswanaFlow FastConformer** explored one bilingual speech encoder with two output methods, CTC and a recurrent neural network transducer (RNN-T). The transducer can condition the next prediction on previously emitted tokens. The selected continuation used 80 milliseconds of future audio context. That context is only one part of the delay before a caption appears. See the [checkpoint decision](../RESEARCH.md).

**Zipformer** was tested as an alternative streaming encoder. The table compares five-hour pilots. The FastConformer control here is earlier than the 25-hour continuation described in the research history.

| Development panel | FastConformer WER | Zipformer WER |
| --- | ---: | ---: |
| Setswana, 744 clips, 26,538 words | 49.62% | 48.51% |
| Read English, 200 clips, 4,065 words | 3.27% | 5.09% |
| Meeting English, 48 clips, 429 words | 58.51% | 79.25% |

Zipformer improved Setswana but lost substantial ground on meeting English. The Setswana panel has the same clip count as the Joint evaluation and a different reference word count. Re-score both sets of predictions with identical references and normalization before comparing architectures across those studies.
