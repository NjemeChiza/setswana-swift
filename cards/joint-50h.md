# Whisper Small Joint 50h

[Model catalogue](../MODELS.md) / [Research history](../RESEARCH.md)

**Draft model card · Setswana and English speech recognition · Q8_0**

The model produces a transcript in the spoken language. A separate translator creates English captions. The proposed first release targets offline experimentation and human-assisted review. We have not released weights with this card.

## Training

Joint continued the project's existing Whisper Small checkpoint. The joint arm trained the base weights and low-rank adapters together using human whole-clip transcripts. The schedule covered 52,787 clip visits and 6,599 optimizer updates. “50h” describes the additional training exposure **per language** (50.0014 hours of Setswana and 50.0053 hours of English). It excludes prior training of the parent.

The training plan used AdamW with a peak learning rate of 0.00001, 50 warmup updates and cosine decay. English sources included AMI, ICSI, VoxPopuli and LibriSpeech. The earlier dual-teacher run and the later synthetic continuation are separate experiments.

## Development results

At five hours per language, plain full fine-tuning made 396 edits on a 442-word English meeting panel. Joint made 149. On the larger Setswana panel, plain scored 13.24% WER and Joint scored 13.43%. Joint continued to 50 hours. There is no matched plain 50-hour result here, so the final scores cannot isolate the benefit of the rank-32 LoRA adapters.

| Host evaluation | Word edits | Reference words | WER |
| --- | ---: | ---: | ---: |
| South African Setswana, 744 clips | 2,949 | 26,580 | 11.09% |
| Clean read English | 270 | 4,107 | 6.57% |
| English meeting excerpts | 114 | 442 | 25.79% |

The model was selected using development results. These scores cannot predict performance on unseen Botswana meetings or establish Q8 performance on a phone. For a separate Android replay, see [phone results](../EVALUATION.md#phone-replay).

## Known failures

Joint can repeat words, delay the final caption and change numbers. A reviewer should compare important statements with the audio. Evidence for natural code-switching, overlapping speakers and regional variation remains limited.

## Artifact

The local Swift package has revision `joint-50h-6599-q8_0` and contains a GGML model and a Swift manifest. See [export fingerprints](../MODELS.md#export-fingerprints). Before distribution, confirm the exact parent revision, training source terms and adapter merge record, then test import and decoding from the distributed package.
